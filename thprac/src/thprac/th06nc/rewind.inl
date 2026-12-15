// Replay snapshots. While a replay stage runs, snapshots of the game's own
// state are taken every Interval frames: its two .data blocks (managers,
// bullets, enemies, items, player, RNG, input) and the heap objects the calc
// chain works on. DXLib (graphics, sound mixer), the sound player and the
// chain links stay live. Restoring a snapshot and running the frames after it
// again without rendering, with the replay's input, reaches any earlier frame
// of the stage: for seeking, and for rewinding while shot + skip is held.
//
// Rewinding only works while watching a replay, never in live play or while
// playing live from a replay: no input of live play is ever recorded, so
// there is nothing to run again. A taken-over game can only go back by
// leaving live play (Back 5 seconds, Retry from takeover), and is never
// recorded in scores, spell records or replays.
namespace rewind {
// Blocks, sound range, chain heads, SE queue and held-input counter come from
// the running build's profile (Rva::RewindBlocks and the entries after it).
constexpr uintptr_t ChainElemSize=0x40;
// Input bits: skip (Ctrl) together with the shot/replay fast-forward bit
// rewinds; skip alone stays skip. 4x once held for HoldFast frames.
constexpr uint32_t SkipBit=0x8,FastBit=0x8000;
constexpr uint32_t HoldFast=120;
constexpr size_t ChunkSize=256,SlabChunks=4096;
constexpr uint32_t Interval=30;
constexpr size_t MaxSnapshots=1200;

struct Chunk { uintptr_t rva; uint32_t size; };
struct Root { uintptr_t ptr; size_t size; uintptr_t callback; std::vector<uint8_t> data; };
struct Module {
    uint32_t tick; size_t nextEvent; Settings config;
    int deathBombsUsed; bool deathHandled; int trackerMisses; uint32_t hitTick;
    uint32_t resourceLocks; int lockedLives,lockedBombs,lockedPower;
    RateState rateState; bool rateFailed; int rateBombs,rateMisses,rateArmedAge,clearRetryFrames; Armed rateArmed,rateLocked;
};
struct Snapshot { uint32_t tick; std::vector<uint32_t> chunks; std::vector<Root> roots; Module module; };

std::vector<Chunk> layout;
std::vector<std::unique_ptr<uint8_t[]>> slabs;size_t used=0;
std::vector<Snapshot> snapshots;
bool snapshotNext=false;          // take a snapshot at the next calc (takeover start)
bool muted=false;                 // drop queued SE and BGM changes (frames run again)
bool reversing=false;             // the last rendered frame came from a rewind
bool atOldest=false;
uint32_t heldInput=0;             // polled input, before the replay overwrites it
uint32_t holdFrames=0;            // frames shot + skip has been held
using VoidFn=void(*)();VoidFn originalPlaySounds{};
// Classic: DXLib PlaySoundMem(handle, type, fromStart), called for the queued SE.
using PlaySoundFn=int(*)(int,int,int);PlaySoundFn originalPlaySoundMem{};

// BGM started during this stage, in tick order. Seeking to before one of
// them switches the music back to the one playing at that point.
struct Bgm { uint32_t tick; void* supervisor; std::string path; };
std::vector<Bgm> bgms;size_t bgmPlaying=SIZE_MAX;
size_t bgmAt(uint32_t tick){size_t i=SIZE_MAX;for(size_t k=0;k<bgms.size();++k)if(bgms[k].tick<=tick)i=k;return i;}
// From the PlayBgm hook. Returns false when the call must be dropped.
// Frames run again still note the BGM they would start, so a jump forward
// (to the next miss) knows what plays there.
bool noteBgm(void* supervisor,const char* path) {
    if(bgms.empty()||simulationTick>bgms.back().tick)bgms.push_back({simulationTick,supervisor,path?path:""});
    if(muted)return false;
    bgmPlaying=bgmAt(simulationTick);
    return true;
}
// After a seek: resume the stopped BGM, or start the one that
// belongs to the reached frame.
void fixBgm() {
    auto i=bgmAt(simulationTick);
    if(i==bgmPlaying||i==SIZE_MAX){resumePracticeBgm();return;}
    pausedBgm=-1;bgmPlaying=i;
    originalBgm(bgms[i].supervisor,bgms[i].path.c_str());
}
void playSounds() {
    if(muted){for(int i=0;i<3;++i)mem<int>(Rva::SeQueue+4*i)=-1;return;}
    originalPlaySounds();
}
int playSoundMem(int handle,int type,int fromStart) {
    if(muted)return 0;
    return originalPlaySoundMem(handle,type,fromStart);
}
void buildLayout() {
    if(!layout.empty())return;
    for(auto& b:Rva::RewindBlocks)for(uintptr_t a=b[0];a<b[1];a+=ChunkSize)layout.push_back({a,uint32_t(std::min<uintptr_t>(ChunkSize,b[1]-a))});
}
uint8_t* chunkData(uint32_t id){return slabs[id/SlabChunks].get()+size_t(id%SlabChunks)*ChunkSize;}
uint32_t addChunk(const void* p,size_t n) {
    if(used/SlabChunks>=slabs.size())slabs.push_back(std::make_unique<uint8_t[]>(SlabChunks*ChunkSize));
    auto id=uint32_t(used++);memcpy(chunkData(id),p,n);return id;
}
// Dropped snapshots leave their chunks behind; copy the live ones into fresh
// slabs once more than half of the pool is unused.
void compact() {
    std::vector<uint32_t> remap(used,UINT32_MAX);size_t referenced=0;
    for(auto& s:snapshots)for(auto c:s.chunks)if(remap[c]==UINT32_MAX){remap[c]=0;++referenced;}
    if(used<SlabChunks||referenced*2>used)return;
    auto old=std::move(slabs);slabs.clear();used=0;
    std::fill(remap.begin(),remap.end(),UINT32_MAX);
    for(auto& s:snapshots)for(auto& c:s.chunks) {
        if(remap[c]==UINT32_MAX)remap[c]=addChunk(old[c/SlabChunks].get()+size_t(c%SlabChunks)*ChunkSize,ChunkSize);
        c=remap[c];
    }
}
void clear() {
    snapshots.clear();slabs.clear();used=0;snapshotNext=false;reversing=atOldest=false;
    bgms.clear();bgmPlaying=SIZE_MAX;
}
// Live play continues from tick: everything recorded after it is a future
// that no longer happens.
void dropAfter(uint32_t tick) {
    while(!snapshots.empty()&&snapshots.back().tick>tick)snapshots.pop_back();
    while(!bgms.empty()&&bgms.back().tick>tick)bgms.pop_back();
    if(bgmPlaying!=SIZE_MAX&&bgmPlaying>=bgms.size())bgmPlaying=bgms.empty()?SIZE_MAX:bgms.size()-1;
    events.erase(std::remove_if(events.begin(),events.end(),[&](const Event& e){return e.tick>=tick;}),events.end());
    compact();
}
size_t heapSize(uintptr_t p) {
    __try{auto n=HeapSize(GetProcessHeap(),0,reinterpret_cast<void*>(p));return n==SIZE_T(-1)?0:n;}
    __except(EXCEPTION_EXECUTE_HANDLER){return 0;}
}
size_t imageSize() {
    static size_t size=[]{
        auto dos=reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
        return size_t(reinterpret_cast<const IMAGE_NT_HEADERS*>(base+dos->e_lfanew)->OptionalHeader.SizeOfImage);
    }();
    return size;
}
bool inImage(uintptr_t p){return p>=base&&p<base+imageSize();}
template<class F> void forChain(uintptr_t head,F f) {
    auto elem=base+head;
    for(int i=0;elem&&i<1000;++i){f(elem);elem=*reinterpret_cast<uintptr_t*>(elem+0x28);}
}
// Heap objects: the replay manager (playback/recording cursor), the GUI, the
// stage data, and heap arguments of calc chain callbacks.
void captureRoots(std::vector<Root>& roots) {
    auto add=[&](uintptr_t p,uintptr_t callback) {
        if(!p||inImage(p))return;
        for(auto& r:roots)if(r.ptr==p)return;
        auto n=heapSize(p);if(!n||n>1<<20)return;
        Root r{p,n,callback,{}};r.data.assign(reinterpret_cast<uint8_t*>(p),reinterpret_cast<uint8_t*>(p)+n);
        roots.push_back(std::move(r));
    };
    add(mem<uintptr_t>(Rva::ReplayManager),0);add(mem<uintptr_t>(Rva::Gui),0);add(mem<uintptr_t>(Rva::StageData),0);
    forChain(Rva::CalcChainHead,[&](uintptr_t e){add(*reinterpret_cast<uintptr_t*>(e+0x38),*reinterpret_cast<uintptr_t*>(e+8));});
}
bool rootAlive(const Root& r) {
    if(!r.callback)return (mem<uintptr_t>(Rva::ReplayManager)==r.ptr||mem<uintptr_t>(Rva::Gui)==r.ptr||mem<uintptr_t>(Rva::StageData)==r.ptr)&&heapSize(r.ptr)==r.size;
    bool found=false;
    forChain(Rva::CalcChainHead,[&](uintptr_t e){if(*reinterpret_cast<uintptr_t*>(e+0x38)==r.ptr&&*reinterpret_cast<uintptr_t*>(e+8)==r.callback)found=true;});
    return found&&heapSize(r.ptr)==r.size;
}
void take() {
    if(snapshots.size()>=MaxSnapshots)return;
    buildLayout();
    Snapshot s;s.tick=simulationTick;s.chunks.resize(layout.size());
    const Snapshot* previous=snapshots.empty()?nullptr:&snapshots.back();
    for(size_t i=0;i<layout.size();++i) {
        auto p=reinterpret_cast<const uint8_t*>(base+layout[i].rva);
        if(previous&&!memcmp(chunkData(previous->chunks[i]),p,layout[i].size))s.chunks[i]=previous->chunks[i];
        else s.chunks[i]=addChunk(p,layout[i].size);
    }
    captureRoots(s.roots);
    s.module={simulationTick,nextEvent,config,deathBombsUsed,deathHandled,trackerMisses,hitTick,resourceLocks,lockedLives,lockedBombs,lockedPower,
        rateState,rateFailed,rateBombs,rateMisses,rateArmedAge,clearRetryFrames,rateArmed,rateLocked};
    snapshots.push_back(std::move(s));
}
void restore(const Snapshot& s) {
    // Keep what must stay live: the sound player and every static chain element's links.
    struct Saved { uintptr_t rva; std::vector<uint8_t> bytes; };
    std::vector<Saved> keep;
    auto save=[&](uintptr_t lo,uintptr_t hi){keep.push_back({lo,std::vector<uint8_t>(reinterpret_cast<uint8_t*>(base+lo),reinterpret_cast<uint8_t*>(base+hi))});};
    save(Rva::SoundLo,Rva::SoundHi);
    for(auto head:{Rva::CalcChainHead,Rva::DrawChainHead})forChain(head,[&](uintptr_t e){if(inImage(e))save(e-base,e-base+ChainElemSize);});
    // Check the heap objects against the live globals before overwriting them.
    std::vector<const Root*> alive;for(auto& r:s.roots)if(rootAlive(r))alive.push_back(&r);
    for(size_t i=0;i<layout.size();++i)memcpy(reinterpret_cast<void*>(base+layout[i].rva),chunkData(s.chunks[i]),layout[i].size);
    for(auto& k:keep)memcpy(reinterpret_cast<void*>(base+k.rva),k.bytes.data(),k.bytes.size());
    for(auto r:alive)memcpy(reinterpret_cast<void*>(r->ptr),r->data.data(),r->size);
    auto& m=s.module;
    simulationTick=m.tick;nextEvent=m.nextEvent;config=m.config;
    deathBombsUsed=m.deathBombsUsed;deathHandled=m.deathHandled;trackerMisses=m.trackerMisses;hitTick=m.hitTick;
    resourceLocks=m.resourceLocks;lockedLives=m.lockedLives;lockedBombs=m.lockedBombs;lockedPower=m.lockedPower;
    rateState=m.rateState;rateFailed=m.rateFailed;rateBombs=m.rateBombs;rateMisses=m.rateMisses;
    rateArmedAge=m.rateArmedAge;clearRetryFrames=m.clearRetryFrames;rateArmed=m.rateArmed;rateLocked=m.rateLocked;
}
const Snapshot* latestAtOrBefore(uint32_t tick) {
    auto it=std::upper_bound(snapshots.begin(),snapshots.end(),tick,[](uint32_t t,const Snapshot& s){return t<s.tick;});
    return it==snapshots.begin()?nullptr:&*(it-1);
}
// Snapshots are kept in replays, for seeking.
bool recordable() {
    return playback&&!demoPlay()&&mem<int>(Rva::CurrentState)==2&&mem<int>(Rva::NextState)==2&&
        !practicePaused&&!mem<uint8_t>(Rva::Paused)&&!mem<uint8_t>(Rva::GameOver);
}
// Restore the latest snapshot at or before tick and run the replay up to it
// again without rendering or sound. Returns false when no snapshot covers it.
bool seek(uint32_t tick,uint32_t* result) {
    auto s=latestAtOrBefore(tick);
    if(!s)return false;
    bool taken=takenOver;takenOver=false;
    restore(*s);
    muted=true;
    while(simulationTick<tick&&mem<int>(Rva::NextState)==2)originalCalc(result);
    muted=false;takenOver=taken;
    return simulationTick==tick;
}
// A jump requested from the pause menu ("Back 5 seconds", "Retry from
// takeover"), done at the start of the next calc.
bool pending=false,pendingTakeover=false;uint32_t pendingTick=0;int pendingStage=0;
void request(int stage,uint32_t tick,bool takeover){pending=true;pendingStage=stage;pendingTick=tick;pendingTakeover=takeover;}
// "5 s before the next miss": run the replay ahead without rendering until a
// hit becomes a miss, then seek to 5 seconds before that hit. Misses less than
// 5 seconds ahead are skipped, so the jump always moves forward.
bool scanning=false,missFound=false;uint32_t missTick=0,scanFrom=0;int scanStage=0;
ULONGLONG noMissUntil=0;   // "No more misses" notice
void requestNextMiss(){scanning=true;missFound=false;scanFrom=simulationTick;scanStage=mem<int>(Rva::Stage);}
// From the player hook when a hit turns into a miss.
void noteMiss(uint32_t hit) {
    if(scanning&&!missFound&&(mem<int>(Rva::Stage)!=scanStage||hit>scanFrom+SeekLead)){missFound=true;missTick=hit;}
}
// Returns true with value set when this calc was used up by the search.
bool scan(uint32_t* result,int64_t& value) {
    if(!playback||takenOver){scanning=false;return false;}
    // Between stages the next stage has to load first.
    if(mem<int>(Rva::CurrentState)!=2||mem<int>(Rva::NextState)!=2){value=originalCalc(result);return true;}
    bool noMore=false,ran=false;
    muted=true;
    while(!missFound) {
        // A practice replay ends at its last miss, inside the deathbomb window.
        if(active&&playbackEndTick&&simulationTick+1>=playbackEndTick){if(deathBombsUsed>=0)noteMiss(hitTick);if(!missFound)noMore=true;break;}
        if(mem<int>(Rva::NextState)!=2)break;
        if(simulationTick%Interval==0&&(snapshots.empty()||simulationTick>snapshots.back().tick))take();
        value=originalCalc(result);ran=true;
    }
    muted=false;
    if(missFound) {
        scanning=false;
        uint32_t target=missTick>SeekLead?missTick-SeekLead:0;
        if(seek(target,result))fixBgm();else requestSeek(mem<int>(Rva::Stage),target,false);
        return false;
    }
    if(noMore) {
        scanning=false;noMissUntil=GetTickCount64()+2500;
        if(mem<int>(Rva::Stage)==scanStage&&seek(scanFrom,result))fixBgm();
        return false;
    }
    return ran; // The stage ended: keep looking in the next one.
}
// Taking over a replay: live input starts here.
void beginTakeover(){dropAfter(simulationTick);snapshotNext=true;}
// Called at the start of each calc (one frame of the game's logic).
int64_t calcFrame(uint32_t* result) {
    if(pending) {
        pending=false;
        // Without a snapshot, restart the replay and fast-forward instead.
        if(seek(pendingTick,result)) {
            if(pendingTakeover){takenOver=true;pauseRequested=false;beginTakeover();}
            fixBgm();
        } else requestSeek(pendingStage,pendingTick,pendingTakeover);
    }
    if(scanning){int64_t value=0;if(scan(result,value))return value;}
    if(snapshotNext&&recordable()){snapshotNext=false;take();}
    bool held=replayRewind&&playback&&!takenOver&&(heldInput&SkipBit)&&(heldInput&FastBit);
    holdFrames=held?holdFrames+1:0;
    int step=!holdFrames?0:holdFrames>HoldFast?4:1;
    auto oldest=snapshots.empty()?nullptr:&snapshots.front();
    if(!step||!recordable()||rewinding||!oldest) {
        if(reversing) {
            reversing=atOldest=false;
            // The pause menu keeps the BGM stopped and resumes it itself.
            if(!practicePaused)fixBgm();
        }
        // Snapshots are also taken while fast-forwarding to a seek target.
        if(recordable()&&simulationTick%Interval==0&&(snapshots.empty()||simulationTick>snapshots.back().tick))take();
        return originalCalc(result);
    }
    if(!reversing){reversing=true;pausePracticeBgm();}
    // Reach the frame before the one to show, then run this calc normally (muted)
    // so the shown frame is exactly the one the replay had.
    uint32_t shown=simulationTick>oldest->tick+step?simulationTick-step:oldest->tick+1;
    atOldest=shown==oldest->tick+1;
    seek(shown-1,result);
    muted=true;
    auto value=originalCalc(result);
    muted=false;
    mem<uint32_t>(Rva::Input)&=~FastBit; // The native skip loop must not run the replay forward again.
    return value;
}
}
