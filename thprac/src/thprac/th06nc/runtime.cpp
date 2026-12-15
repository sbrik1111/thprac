#include "common.h"
#include "MinHook.h"
#include "module.h"
#include "presentation.h"
#include "thprac_locale_def.h"
#include "../thprac_practice_store.h"
#include <cstring>
#include <atomic>
#include <cstdio>
#include <map>
#include <memory>
#include <string>

namespace THPrac::TH06NC { uintptr_t imageBase{}; }
using namespace THPrac::TH06NC;
namespace {
uintptr_t base{}; Shared* shared{}; HANDLE mutex{}, mapping{};
LaunchOptions launchOptions{};
using CalcCallback = int64_t(*)(uint32_t*);
CalcCallback originalCalc{};
Settings config{}, requested{}, initialConfig{}; Status status{};
std::atomic<int> language{1};
bool active=false, playback=false, armed=false;
uint32_t resourceLocks=0;
int lockedLives=0,lockedBombs=0,lockedPower=0;
bool retryPending=false, speedOwned=false;
double originalFps=60.0;
bool initializingPractice{}, practicePaused{};
int pausedBgm=-1;
int selectedDifficulty{};
using PlayBgm= int64_t(*)(void*,const char*); PlayBgm originalBgm{};
void* practiceMenu{};int practiceTransitionMode{};bool confirmNativePractice{};
using Transition=void(*)(void*,int,int); Transition originalTransition{};using MenuCallback=int64_t(*)(void*); MenuCallback originalMenu{};
uint32_t restartSeen=0;
uint32_t simulationTick=0;
uint32_t playbackEndTick=0;
int64_t rewindCalc(uint32_t* result);
struct Event { uint32_t tick, flags; int enabled; };
std::vector<Event> events; size_t nextEvent=0;
// Tracker (Tab), as in upstream TH06: misses are counted here so deathbombs are excluded.
bool trackerOpen=false;int trackerMisses=0,deathBombsUsed=-1;bool deathHandled=false;uint32_t hitTick=0;
// Pause-menu options, saved in %APPDATA%\thprac\th06nc-options.txt:
// retry as soon as a hit becomes a miss, and retry once the selected section ends.
// Also: save the practice replay automatically when a miss is confirmed, and
// start those miss replays shortly before the miss.
std::atomic<bool> autoRetry{false},retryOnClear{false},autoSaveReplay{false},replayRewind{true};
using THPrac::PracticeTools::BoolOption;
const BoolOption<std::atomic<bool>> Options[]={
    {"retry_on_hit",&autoRetry},{"retry_on_clear",&retryOnClear},
    {"save_replay_on_miss",&autoSaveReplay},{"replay_rewind",&replayRewind},
};
const wchar_t* optionsFile() { return IsClassic()?L"th06c-options.txt":L"th06nc-options.txt"; }
void loadOptions() { THPrac::PracticeTools::LoadOptions(optionsFile(),Options); }
void saveOptions() { THPrac::PracticeTools::SaveOptions(optionsFile(),Options); }
bool diagnostics=false;HANDLE trace=INVALID_HANDLE_VALUE;uint32_t tracedTick=UINT32_MAX;
struct ReplayHeader { uint32_t magic=0x4e435250, version=ReplayProtocol; Settings settings; uint64_t digest=0; uint32_t count=0,endTick=0; };
using Callback=int64_t(*)(void*);
Callback originalInit{}, originalUpdate{}, originalPlayer{}, originalEnemy{}, originalSupervisor{}, originalResultInit{};
using EclCallback=int64_t(*)(void*,void*);
EclCallback originalEcl{};
using VoidEcl=void(*)(void*,void*); VoidEcl originalFinal{};
using FileWriter=void(*)(const char*,void*,size_t);FileWriter originalWrite{};
template<class T> T& mem(uintptr_t rva) { return *reinterpret_cast<T*>(base+rva); }
template<class T> T& field(void* p,size_t offset) { return *reinterpret_cast<T*>(static_cast<char*>(p)+offset); }
// NC: a field of the launch parameters (LaunchParam:: offsets).
template<class T> T& param(size_t offset) { return mem<T>(Rva::LaunchParams+offset); }
// Variant helpers: Classic has 32-bit scores, no Spell Practice and a title demo.
uint64_t readScore(uintptr_t rva) { return Rva::Score32?mem<uint32_t>(rva):mem<uint64_t>(rva); }
void writeScore(uintptr_t rva,uint64_t value) {
    if(Rva::Score32)mem<uint32_t>(rva)=uint32_t(std::min<uint64_t>(value,4294967290ULL));else mem<uint64_t>(rva)=value;
}
bool spellPractice() { return Rva::SpellPractice&&mem<uint8_t>(Rva::SpellPractice); }
bool demoPlay() { return Rva::Demo&&mem<uint8_t>(Rva::Demo); }
// Classic has no native retry state. A retry re-registers the game through
// the next-stage transition (3) and GameInit runs its full initialization.
bool classicRestart=false,classicKeepBgm=false,classicSkipBgm=false;
void pausePracticeBgm() {
    pausedBgm=-1;
    int handle=mem<int>(Rva::BgmHandle);
    // Match native GameUpdate: StopSound(handle, 0) preserves the cursor.
    if(!spellPractice() && handle!=-1 &&
       reinterpret_cast<int(*)(int,int)>(base+Rva::StopSound)(handle,0)==0)pausedBgm=handle;
}
void resumePracticeBgm() {
    // Native pause resume uses the current loop mode and does not rewind.
    // Never restart a handle replaced by a native scene/music transition.
    if(pausedBgm!=-1 && pausedBgm==mem<int>(Rva::BgmHandle))
        reinterpret_cast<int(*)(int,int,int)>(base+Rva::PlaySound)(pausedBgm,mem<uint8_t>(Rva::BgmLoop)?3:1,0);
    pausedBgm=-1;
}
void sync() {
    if(!shared) return;
    DWORD lock=WaitForSingleObject(mutex,0);
    if(lock!=WAIT_OBJECT_0 && lock!=WAIT_ABANDONED)return;
    if(shared->magic==Magic&&shared->version==Protocol) {
        if(valid(shared->settings))requested=shared->settings;
        if(shared->language>=0&&shared->language<=2)language.store(shared->language,std::memory_order_relaxed);
    }

    shared->status=status;
    shared->practiceEnabled=launchOptions.practice;
    shared->lowLatencyState=static_cast<int>(LowLatencyState());
    shared->lowLatencyError=LowLatencyError();
    ReleaseMutex(mutex);
}
int64_t calc(uint32_t* result) {
    LowLatencyBeforeFrame();
    if(!launchOptions.practice)sync(); // Practice's supervisor already synchronizes this frame.
    return launchOptions.practice?rewindCalc(result):originalCalc(result);
}
void message(const wchar_t* text) { wcsncpy_s(status.message,text,_TRUNCATE); }
bool bossBgm(const Settings& settings) {
    if(settings.stage==7 && IsExtraAppendedSpell(settings.section))return true;
    return settings.section>0 && settings.section<int(std::size(THPrac::TH06::th_sections_bgm)) &&
        THPrac::TH06::th_sections_bgm[settings.section];
}
uint64_t digest(const void* data,size_t size) {
    uint64_t value=14695981039346656037ULL;
    for(size_t i=0;i<size;++i)value=(value^static_cast<const uint8_t*>(data)[i])*1099511628211ULL;
    return value;
}
bool readFile(const std::string& name,std::vector<uint8_t>& out,size_t limit) {
    HANDLE f=CreateFileA(name.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(f==INVALID_HANDLE_VALUE)return false;
    LARGE_INTEGER size{};bool ok=GetFileSizeEx(f,&size)&&size.QuadPart>=0&&size.QuadPart<=int64_t(limit);
    DWORD got=0;if(ok){out.resize(size_t(size.QuadPart));ok=ReadFile(f,out.data(),DWORD(out.size()),&got,nullptr)&&got==out.size();}
    CloseHandle(f);return ok;
}
bool loadReplay() {
    const char* name=reinterpret_cast<const char*>(base+Rva::ReplayPath);
    if(strnlen_s(name,260)==260)return false;
    std::vector<uint8_t> sidecar,raw;
    if(!readFile(std::string(name)+".thprac-nc",sidecar,16*1024*1024)||sidecar.size()<sizeof(ReplayHeader))return false;
    ReplayHeader header{};memcpy(&header,sidecar.data(),sizeof(header));
    if(header.magic!=0x4e435250||header.version!=ReplayProtocol||!valid(header.settings)||
       header.count>(16*1024*1024)/sizeof(Event)||sidecar.size()!=sizeof(header)+size_t(header.count)*sizeof(Event))return false;
    if(!readFile(name,raw,64*1024*1024)||digest(raw.data(),raw.size())!=header.digest)return false;
    events.resize(header.count);memcpy(events.data(),sidecar.data()+sizeof(header),events.size()*sizeof(Event));
    uint32_t tick=0;for(auto& e:events){if(e.tick<tick||(e.flags&~255u)||(e.enabled!=0&&e.enabled!=1))return false;tick=e.tick;}
    config=header.settings;nextEvent=0;playbackEndTick=header.endTick;
    return true;
}
// Set while an AutoMiss save is in progress; the native writer may finish the
// file later, so success means the game issued the write for this path.
const char* autoSavePath=nullptr;bool autoSaveWritten=false;
void writeFile(const char* name,void* data,size_t size) {
    if(autoSavePath&&!strcmp(name,autoSavePath))autoSaveWritten=true;
    auto n=strlen(name);
    if(n>=4&&_stricmp(name+n-4,".rpy")==0&&active&&!playback) {
        ReplayHeader header;header.settings=initialConfig;header.digest=digest(data,size);header.count=uint32_t(events.size());header.endTick=simulationTick;
        std::string target=std::string(name)+".thprac-nc",tmp=target+".tmp";
        HANDLE f=CreateFileA(tmp.c_str(),GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,0,nullptr);DWORD wrote=0;
        bool ok=f!=INVALID_HANDLE_VALUE;
        if(ok){ok=WriteFile(f,&header,sizeof(header),&wrote,nullptr)&&wrote==sizeof(header);
          if(ok&&!events.empty())ok=WriteFile(f,events.data(),DWORD(events.size()*sizeof(Event)),&wrote,nullptr)&&wrote==events.size()*sizeof(Event);
          FlushFileBuffers(f);CloseHandle(f);}
        if(ok)ok=MoveFileExA(tmp.c_str(),target.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
        if(!ok)message(L"录像参数文件保存失败");else {++status.exports;message(L"练习录像及参数已保存");}
    }
    originalWrite(name,data,size);
}
// TH06 routes practice exits to the native result screen's save question.
// NC and Classic both skip it in Practice mode. Initialize its assets in
// state 9 (without adding a high score), then enter the native save flow.
int64_t resultInit(void* p) {
    bool practiceResult=active && !playback && mem<int>(Rva::NextState)==7;
    if(practiceResult)field<int>(p,Off::ResultState)=9;
    auto result=originalResultInit(p);
    if(practiceResult && result==0) {
        field<int>(p,Off::ResultState)=10;
        field<int>(p,Off::ResultTimer)=0;
        memset(static_cast<char*>(p)+Off::ResultName,' ',8);
        field<char>(p,Off::ResultName+8)=0;
    }
    return result;
}
void hotkeys() {
    DWORD owner=0;GetWindowThreadProcessId(GetForegroundWindow(),&owner);
    static bool last[256]{};bool pressed[256]{};
    for(int key=0;key<256;++key){bool down=(GetAsyncKeyState(key)&0x8000)!=0;pressed[key]=down&&!last[key]&&owner==GetCurrentProcessId();last[key]=down;}
    uint32_t toggle=0;for(int i=0;i<6;++i)if(pressed[VK_F1+i])toggle|=1u<<i;
    if(pressed[VK_F7])toggle|=KeepBgm;
    bool restart=pressed['R']&&(GetAsyncKeyState(VK_ESCAPE)&0x8000);
    if(pressed[VK_BACK])ToggleQuickMenu();
    if(pressed[VK_F11])ToggleAdvancedMenu();
    if((toggle||restart)&&!playback){auto lock=WaitForSingleObject(mutex,0);if(lock==WAIT_OBJECT_0||lock==WAIT_ABANDONED){
      shared->settings.flags^=toggle;if(restart)++shared->settings.restart;requested=shared->settings;ReleaseMutex(mutex);}}

}
void speed(double fps) {
    if(mem<double>(Rva::Fps)==double(fps))return;
    auto frequency=mem<int64_t>(Rva::CounterFrequency);if(frequency<=0)return;
    auto period=std::max<int64_t>(1,int64_t(double(frequency)/fps+0.5));
    mem<double>(Rva::Fps)=double(fps);mem<int64_t>(Rva::FramePeriod)=period;
    mem<int64_t>(Rva::HalfWait)=std::min<int64_t>(period/2,int64_t(frequency*mem<double>(Rva::WaitFactor)));
    mem<uint8_t>(Rva::ResetFrameTimer)=0;
}
// Replay takeover: from the pause menu, stop feeding recorded input so the
// player continues live from that frame. Retrying restarts the stage replay and
// fast-forwards to the same frame, then hands control back there.
// The native replay retry returns to the stage the replay was started from,
// so the fast-forward may pass through earlier stages first.
bool takenOver=false,rewindPending=false,rewinding=false,pauseRequested=false,rewindRequested=false;
uint32_t takeoverTick=0;int takeoverStage=-1;
// The same restart and fast-forward also seeks a replay: to the takeover point
// (then take over), or 5 seconds back / before an AutoMiss miss (keep watching).
uint32_t seekTick=0;int seekStage=-1;bool seekTakeover=false;
constexpr uint32_t SeekLead=300;
void requestSeek(int stage,uint32_t tick,bool takeover){seekStage=stage;seekTick=tick;seekTakeover=takeover;rewindRequested=true;}
constexpr double FastForwardFps=1000.0;
Callback originalReplayInput{};
// While rewinding, turn the native skip loop's "jl" into "jmp" so it keeps
// running replay frames without rendering. The loop still exits when the stage
// ends, the game pauses, or bit 0x8000 drops at the takeover frame.
// Short form: jl rel8 <-> jmp rel8. Long form: jl rel32 (0f 8c) <-> nop; jmp
// rel32 (90 e9), which ends at the same address and so keeps the target.
void setReplaySkipUnbounded(bool unbounded) {
    auto code=reinterpret_cast<uint8_t*>(base+Rva::ReplaySkipLimit);
    if(code[-2]!=0x83||code[-1]!=Rva::ReplaySkipRegister||code[0]!=7)return;
    const bool wide=Rva::ReplaySkipLong;
    const uint8_t bounded[2]={uint8_t(wide?0x0f:0x7c),uint8_t(wide?0x8c:Rva::ReplaySkipBack)};
    const uint8_t open[2]={uint8_t(wide?0x90:0xeb),uint8_t(wide?0xe9:Rva::ReplaySkipBack)};
    if(code[wide?3:2]!=Rva::ReplaySkipBack)return;
    const uint8_t* want=unbounded?open:bounded;
    const uint8_t* other=unbounded?bounded:open;
    if(code[1]==want[0]&&code[2]==want[1])return;
    if(code[1]!=other[0]||code[2]!=other[1])return;
    DWORD protect;
    if(!VirtualProtect(code+1,2,PAGE_EXECUTE_READWRITE,&protect))return;
    code[1]=want[0];code[2]=want[1];
    VirtualProtect(code+1,2,protect,&protect);
    FlushInstructionCache(GetCurrentProcess(),code+1,2);
}
int64_t replayInput(void* p) {
    // Input bit 0x8000 makes the calc loop run extra replay frames per
    // rendered frame. Block it while playing live; force it while rewinding.
    setReplaySkipUnbounded(rewinding);
    if(takenOver){mem<uint32_t>(Rva::Input)&=~0x8000u;return 1;} // Keep the live input.
    auto result=originalReplayInput(p);
    if(rewinding)mem<uint32_t>(Rva::Input)|=0x8000u;
    return result;
}
int64_t supervisor(void* p){
    sync();
    {DWORD owner=0;GetWindowThreadProcessId(GetForegroundWindow(),&owner);
     static bool lastTab=false;bool tab=(GetAsyncKeyState(VK_TAB)&0x8000)!=0;
     if(tab&&!lastTab&&owner==GetCurrentProcessId())trackerOpen=!trackerOpen;lastTab=tab;}
    // Retry temporarily sets nextState to zero before registering GameInit.
    // Remember ownership before the native teardown consumes that transition.
    if(!IsClassic() && active && field<int>(p,Off::SupervisorState)==2 && field<int>(p,Off::SupervisorNext)==12)retryPending=true;
    bool inGame=field<int>(p,Off::SupervisorState)==2 && field<int>(p,Off::SupervisorNext)==2;
    bool inPractice=active && inGame;
    if(inPractice)hotkeys();
    if(inPractice || (rewinding && inGame)){
        if(!speedOwned){originalFps=mem<double>(Rva::Fps);speedOwned=true;}
        speed(rewinding?FastForwardFps:requested.enabled?requested.fps:originalFps);
    } else if(speedOwned){speed(originalFps);speedOwned=false;}
    return originalSupervisor(p);
}
void resources() {
    mem<int8_t>(Rva::Lives)=int8_t(config.lives);mem<int8_t>(Rva::Bombs)=int8_t(config.bombs);
    mem<int16_t>(Rva::Power)=int16_t(config.power);
    writeScore(Rva::DisplayScore,config.score);writeScore(Rva::Score,config.score);
    mem<int32_t>(Rva::Graze)=mem<int32_t>(Rva::StageGraze)=config.graze;
    mem<uint16_t>(Rva::Point)=mem<uint16_t>(Rva::StagePoint)=uint16_t(config.point);
    if(config.flags&CustomRank) {
        mem<int>(Rva::Rank)=config.rank;
        // Classic's rank moves between per-difficulty limits; a custom rank stays fixed.
        if(Rva::MaxRank)mem<int>(Rva::MaxRank)=mem<int>(Rva::MinRank)=config.rank;
    }
    int extensions=0; while(extensions<5 && config.score>=mem<uint32_t>(Rva::ExtendScores+4*extensions))++extensions;
    mem<uint8_t>(Rva::Extends)=uint8_t(extensions);
}
void restoreResourceLocks() {
    if(resourceLocks&InfiniteLives)mem<int8_t>(Rva::Lives)=int8_t(lockedLives);
    if(resourceLocks&InfiniteBombs)mem<int8_t>(Rva::Bombs)=int8_t(lockedBombs);
    if(resourceLocks&InfinitePower)mem<int16_t>(Rva::Power)=int16_t(lockedPower);
}
void updateResourceLocks() {
    uint32_t next=active&&config.enabled?config.flags&(InfiniteLives|InfiniteBombs|InfinitePower):0;
    uint32_t rising=next&~resourceLocks;
    if(rising&InfiniteLives)lockedLives=mem<int8_t>(Rva::Lives);
    if(rising&InfiniteBombs)lockedBombs=mem<int8_t>(Rva::Bombs);
    if(rising&InfinitePower)lockedPower=mem<int16_t>(Rva::Power);
    resourceLocks=next;restoreResourceLocks();
}
void skipStageIntroduction() {
    if(config.section==0 && config.frame==0)return;
    auto gui=mem<void*>(Rva::Gui);
    if(gui){
        // The native Spell Practice initializer hides this same stage-name VM.
        auto title=static_cast<char*>(gui)+Off::GuiTitle;
        field<uint32_t>(title,0xc4)&=~1u;
        field<uintptr_t>(title,0xf0)=field<uintptr_t>(title,0xf8)=0;
    }
    auto playerObject=reinterpret_cast<void*>(base+Rva::Player);
    // At GameInit the player is still in state 1 (birth). Its first update
    // would enter state 3 with 240 invulnerability frames. Skip that transition.
    field<uint8_t>(playerObject,Off::PlayerState)=0;
    field<int>(playerObject,Off::PlayerTimer)=-999;
    field<int>(playerObject,Off::PlayerInvulnerable)=0;
    field<uint32_t>(playerObject,Off::PlayerFlags)&=~12u;
    field<uint32_t>(playerObject,Off::PlayerColor)=0xffffffff;
    field<float>(playerObject,Off::PlayerScaleX)=field<float>(playerObject,Off::PlayerScaleY)=1.0f;
}
// Per-section no-miss/no-bomb clear rate, in %APPDATA%\thprac\th06nc-clears.txt
// (th06c-clears.txt in Classic).
THPrac::PracticeTools::ClearRates clearRates;
enum class RateState { Off, Waiting, Running, Done };
RateState rateState=RateState::Off;
bool rateBoss=false,rateFailed=false;int rateEndFrame=-1,rateBombs=0,rateMisses=0;
// A boss attack is identified by its armed life/timer callbacks.
struct Armed { int life=-1,timer=-1,lifeSub=-1,timerSub=-1; bool operator==(const Armed&) const=default; };
Armed rateArmed{},rateLocked{};int rateArmedAge=0,clearRetryFrames=0;
#include "rewind.inl"
int64_t rewindCalc(uint32_t* result){return rewind::calcFrame(result);}
void resetClearAttempt() {
    rateBombs=mem<int>(Rva::BombsUsed);rateMisses=trackerMisses;rateFailed=false;
}
void startClearRate() {
    if(playback||!active||config.section==0)return;
    clearRates.file=IsClassic()?L"th06c-clears.txt":L"th06nc-clears.txt";
    char key[128];
    sprintf_s(key,"st%d-sec%d-ph%d-d%d-shot%d-fake%d",config.stage,config.section,config.phase,
        config.stage==7?4:std::min(config.difficulty,3),config.shot,config.fakeShot);
    rateArmed={};rateArmedAge=0;resetClearAttempt();
    int portion=config.section>=10000?config.section%100:0;
    // Stage portions and the books end on the timeline; other sections are one boss attack.
    rateBoss=!portion && config.section!=THPrac::TH06::TH06_ST4_BOOKS;
    rateEndFrame=portion&&portion<PortionCounts[config.stage-1]?
        NativeTimelineFrame(config.stage,PortionStarts[config.stage-1][portion]):-1;
    clearRates.Begin(key);
    if(rateBoss)rateState=RateState::Waiting;
    else{rateState=RateState::Running;clearRates.Count(false);}
}
void clearRateFrame(void* manager) {
    // Retry-on-clear waits a moment so the end of the section stays visible.
    if(clearRetryFrames>0&&--clearRetryFrames==0&&!rewind::muted)RequestPracticeRestart();
    if(rateState!=RateState::Waiting&&rateState!=RateState::Running)return;
    if(mem<int>(Rva::BombsUsed)!=rateBombs||trackerMisses!=rateMisses||(config.enabled&&(config.flags&Invincible)))rateFailed=true;
    auto enemyAt=[&](int i){return static_cast<char*>(manager)+8+i*Off::EnemyStride;};
    auto isBoss=[&](char* e){return (field<uint8_t>(e,Off::EnemyFlags)&0x80)&&(field<uint8_t>(e,Off::EnemyFlags2)&8);};
    bool ended=false;
    if(!rateBoss) {
        // Ends at the next portion, or when a midboss/boss arrives.
        if(rateEndFrame>=0&&mem<int>(Rva::TimelineFrame)>=rateEndFrame)ended=true;
        for(int i=0;i<256&&!ended;++i)ended=isBoss(enemyAt(i));
    } else {
        char* boss=nullptr;
        for(int i=0;i<256&&!boss;++i){auto e=enemyAt(i);if(isBoss(e)&&(field<int>(e,Off::EnemyLifeCallback)>=0||field<int>(e,Off::EnemyTimerCallback)>=0))boss=e;}
        Armed now{};
        if(boss)now={field<int>(boss,Off::EnemyLifeCallback),field<int>(boss,Off::EnemyTimerCallback),
            field<int16_t>(boss,Off::EnemyLifeSub),field<int>(boss,Off::EnemyTimerSub)};
        if(rateState==RateState::Waiting) {
            // Skip lead-in attacks that practice recipes end immediately.
            if(boss&&now==rateArmed){
                if(++rateArmedAge>=60){rateLocked=now;rateState=RateState::Running;resetClearAttempt();clearRates.Count(false);}
            } else {rateArmed=now;rateArmedAge=0;}
        } else ended=!(now==rateLocked); // A fired callback or a defeated boss ends the attack.
    }
    if(ended&&rateState==RateState::Running){
        rateState=RateState::Done;if(!rateFailed)clearRates.Count(true);
        if(retryOnClear)clearRetryFrames=30;
    }
}
int64_t init(void* p) {
    rewind::clear();
    sync();trackerMisses=0;deathBombsUsed=-1;deathHandled=false;rateState=RateState::Off;clearRates.shown=false;clearRetryFrames=0;resourceLocks=0;
    // Classic's title demo is a native replay without thprac features.
    playback=mem<uint8_t>(Rva::Replay)!=0&&!demoPlay();
    // A takeover lasts for one stage; a rewind restart fast-forwards back to it.
    takenOver=false;pauseRequested=false;rewindRequested=false;rewinding=(rewinding||rewindPending)&&playback;rewindPending=false;
    bool vanillaRetry=!playback && retryPending && !requested.enabled;
    if(playback)active=loadReplay();
    else {
        bool owned=retryPending || (armed && mem<uint8_t>(Rva::Practice) && !spellPractice());
        if(owned)config=requested;
        active=owned && requested.enabled;
        events.clear();nextEvent=0;
    }
    armed=false;retryPending=false;practicePaused=false;pausedBgm=-1;ClosePause();
    initialConfig=config;simulationTick=0;restartSeen=requested.restart;
    if(!playback)rewind::scanning=false;
    if(active || vanillaRetry) {
        mem<int>(Rva::Stage)=config.stage-1;
        mem<int>(Rva::Difficulty)=config.stage==7?4:std::min(config.difficulty,3);
        mem<uint8_t>(Rva::Character)=uint8_t(config.shot/2);mem<uint8_t>(Rva::Shot)=uint8_t(config.shot%2);
        mem<uint8_t>(Rva::Practice)=1;
        if(Rva::SpellPractice)mem<uint8_t>(Rva::SpellPractice)=0;

    }
    initializingPractice=active;
    bool restarted=classicRestart;classicRestart=false;
    classicSkipBgm=restarted&&classicKeepBgm;classicKeepBgm=false;
    if(restarted) {
        // A recorded attempt starts a fresh replay, as it would from the menu.
        if(!mem<uint8_t>(Rva::Replay)&&mem<void*>(Rva::ReplayManager))
            reinterpret_cast<void(*)(void*,const char*,char*,uint8_t)>(base+Rva::SaveReplay)(nullptr,nullptr,nullptr,0);
        // Not 3: GameInit then runs the full first-stage initialization.
        mem<int>(Rva::NextState)=2;
    }
    auto result=originalInit(p);
    initializingPractice=false;classicSkipBgm=false;
    if(active && result==0) {
        if(!(config.flags&CustomRank))config.rank=mem<int>(Rva::Rank);
        initialConfig=config;
        resources();
        thPracParam.stage=config.stage-1;thPracParam.section=config.section;thPracParam.frame=config.frame;
        thPracParam.dlg=config.dialogue;thPracParam.fakeType=config.fakeShot+1;thPracParam.phase=config.phase;
        thPracParam.bowBgm=config.bowBgm;
        if(!ApplyEcl()){active=false;status.error=7;message(L"脚本映射校验失败，未应用练习选段。");}
        if(!active){mem<int>(Rva::NextState)=8;sync();return result;}
        status.error=0;
        skipStageIntroduction();
        updateResourceLocks();
        startClearRate();
        if(active && EclNeedsBossAssets()) {
            using LoadAnm=int64_t(*)(void*,int,const char*,int);
            auto load=reinterpret_cast<LoadAnm>(base+Rva::LoadAnm);
            const int effect=IsClassic()?0x2b3:0x2d3,face=IsClassic()?0x4a8:0x4c6;
            if(config.stage==6)load(nullptr,11,"data/eff06.anm",effect);
            if(config.stage==7){load(nullptr,11,"data/eff07.anm",effect);load(nullptr,18,"data/face12c.anm",face);}
        }
        ++status.starts;message(playback?L"已恢复练习录像参数":L"练习参数已应用");restartSeen=requested.restart;
        if(trace!=INVALID_HANDLE_VALUE){CloseHandle(trace);trace=INVALID_HANDLE_VALUE;}
        tracedTick=UINT32_MAX;
        if(diagnostics){auto name=L"practice-trace-"+std::to_wstring(status.starts)+(playback?L"-replay.csv":L"-record.csv");
          trace=CreateFileW(name.c_str(),GENERIC_WRITE,FILE_SHARE_READ,nullptr,CREATE_ALWAYS,0,nullptr);}
    } else active=false;
    sync();return result;
}
int64_t ecl(void* manager,void* enemyObject) {
    if(!(active&&config.enabled&&config.fakeShot>=0))return originalEcl(manager,enemyObject);
    auto character=mem<uint8_t>(Rva::Character),shot=mem<uint8_t>(Rva::Shot);
    mem<uint8_t>(Rva::Character)=uint8_t(config.fakeShot/2);mem<uint8_t>(Rva::Shot)=uint8_t(config.fakeShot%2);
    auto result=originalEcl(manager,enemyObject);
    mem<uint8_t>(Rva::Character)=character;mem<uint8_t>(Rva::Shot)=shot;return result;
}
void selectParameters() {
    Settings selected{};selected.enabled=thPracParam.mode;selected.stage=thPracParam.stage+1;
    selected.difficulty=selectedDifficulty;selected.shot=MenuShot();
    selected.section=thPracParam.section;selected.frame=thPracParam.frame;
    selected.lives=int(thPracParam.life);selected.bombs=int(thPracParam.bomb);selected.power=int(thPracParam.power);
    selected.score=thPracParam.score;selected.graze=thPracParam.graze;selected.point=thPracParam.point;
    selected.rank=thPracParam.rank;selected.flags=(requested.flags&~CustomRank)|(thPracParam.customRank?CustomRank:0);
    selected.fakeShot=thPracParam.fakeType-1;selected.dialogue=thPracParam.dlg;selected.phase=thPracParam.phase;
    selected.bowBgm=thPracParam.section==GenzanmiBow?thPracParam.bowBgm:0;
    selected.restart=requested.restart;selected.fps=requested.fps;
    requested=selected;
    auto lock=WaitForSingleObject(mutex,100);if(lock==WAIT_OBJECT_0||lock==WAIT_ABANDONED){shared->settings=requested;ReleaseMutex(mutex);}
}
int64_t update(void* p) {
    sync();
    rewind::heldInput=mem<uint32_t>(Rva::Input); // Before a replay overwrites it.
    if(rewindRequested) {
        rewindRequested=false;
        if(playback) {
            pausedBgm=-1;rewindPending=true;
            if(IsClassic()) {
                // Re-register the target stage; the replay manager restarts at its data.
                mem<int>(Rva::Stage)=seekStage-1;classicRestart=true;classicKeepBgm=false;
                mem<int>(Rva::NextState)=3;return 3;
            }
            // The native retry re-registers the replay from where playback started.
            mem<uint8_t>(Rva::KeepBgm)=0;
            mem<int>(Rva::NextState)=12;return 3;
        }
    }
    if(active && playback && !takenOver && playbackEndTick && simulationTick>=playbackEndTick){mem<int>(Rva::NextState)=8;return 3;}
    if(active) {
        uint32_t tick=simulationTick;
        if(playback){if(!takenOver)while(nextEvent<events.size()&&events[nextEvent].tick<=tick){auto e=events[nextEvent++];config.flags=e.flags;config.enabled=e.enabled;}}
        else {
            // Rank belongs to the starting parameters; pause edits apply on retry.
            auto flags=(requested.flags&~CustomRank)|(config.flags&CustomRank);
            if(config.flags!=flags||config.enabled!=requested.enabled){
                config.flags=flags;config.enabled=requested.enabled;
                events.push_back({tick,config.flags,config.enabled});
            }
        }
    }
    if(active&&!playback) {
        if(requested.restart!=restartSeen) {
            resumePracticeBgm();
            restartSeen=requested.restart;
            retryPending=true;
            bool keep=(config.flags&KeepBgm)&&requested.stage==config.stage&&bossBgm(config)==bossBgm(requested)&&config.bowBgm==requested.bowBgm;
            if(IsClassic()) {
                classicRestart=true;classicKeepBgm=keep;
                mem<int>(Rva::NextState)=3;
                return 3;
            }
            mem<uint8_t>(Rva::KeepBgm)=uint8_t(keep);
            // The native state machine handles teardown/recreation, including all callbacks.
            mem<int>(Rva::NextState)=12; // Native retry path; 3 is next-stage and reuses unloaded ANMs.
            return 3;
        }
    }
    updateResourceLocks();
    // Practice and replays (vanilla or practice) both use this pause menu.
    if((playback || active) && mem<int>(Rva::NextState)==2) {
        bool open=pauseRequested || ((mem<uint16_t>(Rva::Input)&0x400) && !(mem<uint16_t>(Rva::PreviousInput)&0x400));
        if(!practicePaused && !mem<uint8_t>(Rva::Paused) && !mem<uint8_t>(Rva::GameOver) && open) {
            pauseRequested=false;
            practicePaused=true;pausePracticeBgm();OpenPause(playback,takenOver);
        }
        if(practicePaused) {
            int action=TakePauseAction();
            if(action){
                practicePaused=false;ClosePause();
                mem<uint16_t>(Rva::PreviousInput)|=0x400;
                if(action==2){pausedBgm=-1;mem<int>(Rva::NextState)=playback?8:7;return 3;}
                resumePracticeBgm();
                if(action==4&&playback){takenOver=true;takeoverTick=simulationTick;takeoverStage=mem<int>(Rva::Stage);rewind::beginTakeover();}
                if(action==3&&playback&&takenOver){rewind::request(takeoverStage,takeoverTick,true);return 3;}
                if(action==5&&playback&&!takenOver){rewind::request(mem<int>(Rva::Stage),simulationTick>SeekLead?simulationTick-SeekLead:0,false);return 3;}
                if(action==6&&playback&&!takenOver){rewind::requestNextMiss();return 3;}
                if(action==3&&!playback){selectParameters();RequestPracticeRestart();return 3;}
            } else {
                // Keep native render preparation, and stop the update chain just
                // as the game's pause path does. Its menu state stays untouched.
                auto paused=mem<uint8_t>(Rva::Paused);
                mem<uint8_t>(Rva::Paused)=1;
                auto result=originalUpdate(p);
                mem<uint8_t>(Rva::Paused)=paused;
                // Controller A also sets the replay skip bit; in a replay the calc
                // loop would re-read input and hide the press from the menu.
                mem<uint32_t>(Rva::Input)&=~0x8000u;
                return result;
            }
        }
    }
    auto result=originalUpdate(p);
    status.stage=mem<int>(Rva::Stage);status.difficulty=mem<int>(Rva::Difficulty);status.frame=mem<int>(Rva::TimelineFrame);
    status.lives=mem<int8_t>(Rva::Lives);status.bombs=mem<int8_t>(Rva::Bombs);status.power=mem<int16_t>(Rva::Power);
    status.rank=mem<int>(Rva::Rank);status.score=readScore(Rva::Score);
    status.flags=active?config.flags:0;
    status.misses=mem<int>(Rva::Misses);status.bombsUsed=mem<int>(Rva::BombsUsed);
    return result;
}
// AutoMiss: practice replays saved at each confirmed miss, kept outside the
// native slots in replay/thprac_automiss and listed from the replay menu.
constexpr char AutoMissDir[]="replay/thprac_automiss";
constexpr size_t AutoMissKeep=100;
std::atomic<uint64_t> saveNoticeUntil{0};std::atomic<int> saveNoticeResult{0};
struct AutoMissFile { std::string path; AutoMissInfo info; uint16_t simulation=0; };
// NC: the simulation a replay file plays on, as the game picks it: format
// 0x200 stores it at 0x3c (bytes from 0x13 on are obfuscated with a key at
// 0x12); older files are converted for the legacy simulation (0x10f).
// 0 when the file is not a replay.
uint16_t replaySimulation(const std::string& path) {
    HANDLE f=CreateFileA(path.c_str(),GENERIC_READ,FILE_SHARE_READ,nullptr,OPEN_EXISTING,0,nullptr);
    if(f==INVALID_HANDLE_VALUE)return 0;
    uint8_t head[0x40]{};DWORD got=0;
    bool ok=ReadFile(f,head,sizeof(head),&got,nullptr)&&got==sizeof(head);
    CloseHandle(f);
    if(!ok||memcmp(head,"T6RP",4))return 0;
    uint16_t format=uint16_t(head[4]|head[5]<<8);
    if(format<0x200)return 0x10f;
    if(format!=0x200)return 0;
    auto plain=[&](size_t i){return uint8_t(head[i]-uint8_t(head[0x12]+7*(i-0x13)));};
    return uint16_t(plain(0x3c)|plain(0x3d)<<8);
}
std::vector<AutoMissFile> autoMissFiles;std::vector<AutoMissInfo> autoMissInfo;
bool autoMissOpen=false,autoMissHint=false,autoMissConfirm=false;int autoMissSelected=0,autoMissColumn=0;
// Newest first. Entries need a valid practice sidecar to be playable.
std::vector<AutoMissFile> scanAutoMiss() {
    std::vector<std::pair<uint64_t,AutoMissFile>> found;
    WIN32_FIND_DATAA data{};
    HANDLE find=FindFirstFileA((std::string(AutoMissDir)+"/*.rpy").c_str(),&data);
    if(find!=INVALID_HANDLE_VALUE) {
        do {
            AutoMissFile file;file.path=std::string(AutoMissDir)+"/"+data.cFileName;
            std::vector<uint8_t> sidecar;ReplayHeader header{};
            if(!readFile(file.path+".thprac-nc",sidecar,16*1024*1024)||sidecar.size()<sizeof(header))continue;
            memcpy(&header,sidecar.data(),sizeof(header));
            if(header.magic!=0x4e435250||header.version!=ReplayProtocol||!valid(header.settings))continue;
            // Only replays of the simulation thprac hooks can restore the practice.
            if(Rva::LaunchParams&&(file.simulation=replaySimulation(file.path))!=Rva::ReplaySimulation)continue;
            auto& s=header.settings;
            file.info={s.stage,s.section,s.difficulty,s.shot,s.frame,{}};
            SYSTEMTIME utc,local;FileTimeToSystemTime(&data.ftLastWriteTime,&utc);SystemTimeToTzSpecificLocalTime(nullptr,&utc,&local);
            sprintf_s(file.info.date,"%04d-%02d-%02d %02d:%02d:%02d",local.wYear,local.wMonth,local.wDay,local.wHour,local.wMinute,local.wSecond);
            found.push_back({uint64_t(data.ftLastWriteTime.dwHighDateTime)<<32|data.ftLastWriteTime.dwLowDateTime,file});
        } while(FindNextFileA(find,&data));
        FindClose(find);
    }
    std::sort(found.begin(),found.end(),[](auto& a,auto& b){return a.first>b.first;});
    std::vector<AutoMissFile> files;for(auto& f:found)files.push_back(f.second);
    return files;
}
void pruneAutoMiss() {
    auto files=scanAutoMiss();
    for(size_t i=AutoMissKeep;i<files.size();++i){DeleteFileA(files[i].path.c_str());DeleteFileA((files[i].path+".thprac-nc").c_str());}
}
// Classic's SaveReplay always finalizes and frees the manager it saves. Save a
// deep copy instead: the copy's stage blocks come from the game's allocator,
// which SaveReplay frees, and its chain element is one no chain contains.
bool saveClassicReplayCopy(const char* path) {
    constexpr size_t ManagerSize=0x78,HeaderSize=0x70,StageBlock=0x9e338;
    auto rm=mem<uint8_t*>(Rva::ReplayManager);
    int stage=mem<int>(Rva::Stage);
    if(!rm||rm[8]||stage<1||stage>7)return false;
    auto header=*reinterpret_cast<uint8_t**>(rm+0x70);
    if(!header||!*reinterpret_cast<uint8_t**>(header+0x38+(stage-1)*8))return false;
    auto alloc=reinterpret_cast<void*(*)(size_t)>(base+Rva::Malloc);
    auto release=reinterpret_cast<void(*)(void*)>(base+Rva::Free);
    alignas(16) uint8_t copy[ManagerSize];memcpy(copy,rm,ManagerSize);
    auto headerCopy=static_cast<uint8_t*>(alloc(HeaderSize));
    if(!headerCopy)return false;
    memcpy(headerCopy,header,HeaderSize);
    auto remap=[&](uint8_t* from,uint8_t* to,size_t offset){
        auto& p=*reinterpret_cast<uint8_t**>(copy+offset);
        if(p>=from&&p<=from+StageBlock)p=to+(p-from);
    };
    bool ok=true;
    for(int i=0;i<7;++i) {
        auto& block=*reinterpret_cast<uint8_t**>(headerCopy+0x38+i*8);
        if(!block)continue;
        auto source=block;
        block=static_cast<uint8_t*>(alloc(StageBlock));
        if(!block){ok=false;continue;}
        memcpy(block,source,StageBlock);
        remap(source,block,0);
        for(int k=0;k<7;++k)remap(source,block,0x38+k*8);
    }
    static uint8_t detachedElement[0x40]{};
    *reinterpret_cast<uint8_t**>(copy+0x70)=headerCopy;
    *reinterpret_cast<void**>(copy+0x10)=detachedElement;
    if(ok) {
        char name[]="AutoMiss";
        mem<uint8_t*>(Rva::ReplayManager)=copy;
        reinterpret_cast<void(*)(void*,const char*,char*,uint8_t)>(base+Rva::SaveReplay)(nullptr,path,name,0);
        mem<uint8_t*>(Rva::ReplayManager)=rm;
    } else for(int i=0;i<7;++i)if(auto block=*reinterpret_cast<uint8_t**>(headerCopy+0x38+i*8))release(block);
    release(headerCopy);
    return ok;
}
void autoSaveReplayOnMiss() {
    if(IsClassic()) {
        int stage=mem<int>(Rva::Stage);
        if(stage<1||stage>7)return;
        CreateDirectoryA("replay",nullptr);CreateDirectoryA(AutoMissDir,nullptr);
        SYSTEMTIME now;GetLocalTime(&now);
        char path[MAX_PATH];
        sprintf_s(path,"%s/AM_%04d%02d%02d_%02d%02d%02d_%03d.rpy",AutoMissDir,now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,now.wMilliseconds);
        auto seed=mem<uint16_t>(Rva::RandomSeed);auto count=mem<uint32_t>(Rva::RandomCount);
        autoSavePath=path;autoSaveWritten=false;
        bool called=saveClassicReplayCopy(path);
        autoSavePath=nullptr;
        mem<uint16_t>(Rva::RandomSeed)=seed;mem<uint32_t>(Rva::RandomCount)=count;
        bool saved=called&&autoSaveWritten&&GetFileAttributesA((std::string(path)+".thprac-nc").c_str())!=INVALID_FILE_ATTRIBUTES;
        if(saved)pruneAutoMiss();
        saveNoticeResult=saved?1:2;saveNoticeUntil=GetTickCount64()+3000;
        return;
    }
    auto rm=mem<char*>(Rva::ReplayManager);
    int stage=mem<int>(Rva::Stage);
    if(!rm||rm[8]||rm[9]||stage<1||stage>7)return; // Must be recording, not yet finalized.
    auto header=*reinterpret_cast<char**>(rm+Off::ReplayHeader);
    auto stageData=header?*reinterpret_cast<char**>(header+Off::ReplayHeaderStages+(stage-1)*8):nullptr;
    if(!stageData)return;
    CreateDirectoryA("replay",nullptr);CreateDirectoryA(AutoMissDir,nullptr);
    SYSTEMTIME now;GetLocalTime(&now);
    char path[MAX_PATH];
    sprintf_s(path,"%s/AM_%04d%02d%02d_%02d%02d%02d_%03d.rpy",AutoMissDir,now.wYear,now.wMonth,now.wDay,now.wHour,now.wMinute,now.wSecond,now.wMilliseconds);
    // SaveReplay finalizes the recording, writes the stage score and draws the
    // file key from the game RNG. Restore all of it so play and recording continue.
    auto& cursor=*reinterpret_cast<uint64_t*>(rm);
    auto& stageEnd=*reinterpret_cast<uint64_t*>(rm+Off::ReplayStageEnds+(stage-1)*8);
    auto& stageScore=*reinterpret_cast<uint64_t*>(stageData);
    auto savedCursor=cursor,savedEnd=stageEnd,savedScore=stageScore;
    auto seed=mem<uint16_t>(Rva::RandomSeed);auto count=mem<uint32_t>(Rva::RandomCount);
    char name[]="AutoMiss";
    autoSavePath=path;autoSaveWritten=false;
    reinterpret_cast<void(*)(void*,const char*,char*,uint8_t)>(base+Rva::SaveReplay)(nullptr,path,name,1);
    autoSavePath=nullptr;
    cursor=savedCursor;rm[9]=0;stageEnd=savedEnd;stageScore=savedScore;
    mem<uint16_t>(Rva::RandomSeed)=seed;mem<uint32_t>(Rva::RandomCount)=count;
    bool saved=autoSaveWritten&&GetFileAttributesA((std::string(path)+".thprac-nc").c_str())!=INVALID_FILE_ATTRIBUTES;
    if(saved)pruneAutoMiss();
    saveNoticeResult=saved?1:2;saveNoticeUntil=GetTickCount64()+3000;
}
// Same transition as the native replay menu (0x320f0): launch parameters
// (replay flag, path, simulation, start stage), menu fade-out, then menu
// state MenuEnterGame enters the game, which copies the parameters in.
// Classic: as its replay menu does, set the replay globals and next state 2;
// the menu callback then returns 0 so the chain drops the menu.
bool launchAutoMiss(void* menu,const AutoMissFile& file) {
    if(IsClassic()) {
        auto path=reinterpret_cast<char*>(base+Rva::ReplayPath);
        if(strcpy_s(path,260,file.path.c_str()))return false;
        mem<uint8_t>(Rva::Replay)=1;mem<uint8_t>(Rva::Demo)=0;
        mem<int>(Rva::Stage)=file.info.stage-1;
        mem<int>(Rva::Difficulty)=file.info.stage==7?4:std::min(file.info.difficulty,3);
        mem<uint8_t>(Rva::Character)=uint8_t(file.info.shot/2);mem<uint8_t>(Rva::Shot)=uint8_t(file.info.shot%2);
        mem<int>(Rva::NextState)=2;
        return true;
    }
    namespace P=LaunchParam;
    auto path=&param<char>(P::Path);
    if(strcpy_s(path,P::PathSize,file.path.c_str()))return false;
    param<int>(P::SpellPractice)=0;param<int>(P::Replay)=1;param<int>(P::UnlimitedLives)=0;
    param<int>(P::Stage)=param<int>(P::ReplayStartStage)=file.info.stage-1;
    param<int>(P::Difficulty)=file.info.stage==7?4:std::min(file.info.difficulty,3);
    param<int>(P::Character)=file.info.shot/2;param<int>(P::Shot)=file.info.shot%2;
    // The stage's start lives/bombs come from the replay itself.
    param<int>(P::Lives)=0;param<int>(P::Bombs)=0;
    param<uint16_t>(P::Simulation)=file.simulation;
    if(auto fader=mem<char*>(Rva::Fader)) {
        int level=field<int>(fader,Rva::FaderLevel);
        field<int>(fader,0x20)=0;field<int>(fader,0)=0x1e;field<int>(fader,4)=-999;
        field<int>(fader,8)=level>0?(level*0x1e+0xfe)/255:0;
        field<int>(fader,Rva::FaderState)=1;
    }
    field<int>(menu,Off::MenuState)=Off::MenuEnterGame;field<int>(menu,Off::MenuTimer)=0;
    return false;
}
void loadAutoMissList() {
    autoMissFiles=scanAutoMiss();autoMissInfo.clear();
    for(auto& f:autoMissFiles)autoMissInfo.push_back(f.info);
    autoMissSelected=std::clamp(autoMissSelected,0,std::max(0,int(autoMissFiles.size())-1));
}
// Keep the sidecar if the replay itself could not be deleted, so it stays listed.
void deleteAutoMiss(const AutoMissFile& file) {
    if(DeleteFileA(file.path.c_str())||GetLastError()==ERROR_FILE_NOT_FOUND)DeleteFileA((file.path+".thprac-nc").c_str());
}
// Replay list (NC menu states 0x12/0x13, Classic 15): the focus button opens the
// AutoMiss list. Returns 1 when the native menu input must be masked this frame,
// 2 when a Classic replay start replaces the native menu callback.
int autoMissMenu(void* menu) {
    int state=field<int>(menu,Off::MenuState);
    if(state!=Off::MenuReplayList&&state!=Off::MenuReplayStages){autoMissOpen=autoMissHint=false;return 0;}
    auto input=mem<uint16_t>(Rva::Input),previous=mem<uint16_t>(Rva::PreviousInput);
    bool repeat=mem<uint16_t>(Rva::InputRepeat)!=0;
    auto pressed=[&](uint16_t mask){return (input&mask)&&(!(previous&mask)||repeat);};
    auto edge=[&](uint16_t mask){return (input&mask)&&!(previous&mask);};
    autoMissHint=!autoMissOpen;
    if(!autoMissOpen) {
        if(!edge(0x4))return 0;
        autoMissSelected=0;loadAutoMissList();
        autoMissOpen=true;autoMissHint=false;autoMissConfirm=false;autoMissColumn=0;
        return 1;
    }
    // Each row has a delete button to its right. Z on it asks once more, then deletes.
    int count=int(autoMissFiles.size());
    if(count&&pressed(0x10)){autoMissSelected=(autoMissSelected+count-1)%count;autoMissConfirm=false;}
    if(count&&pressed(0x20)){autoMissSelected=(autoMissSelected+1)%count;autoMissConfirm=false;}
    if(count&&edge(0x80))autoMissColumn=1;
    if(edge(0x40)){autoMissColumn=0;autoMissConfirm=false;}
    if(!count){autoMissColumn=0;autoMissConfirm=false;}
    if(edge(0x202)||edge(0x4)){ // Cancel the confirmation, or close (focus again also closes).
        if(autoMissConfirm)autoMissConfirm=false;
        else autoMissOpen=false;
        return 1;
    }
    if(count&&edge(0x101)) {
        if(!autoMissColumn){autoMissOpen=autoMissHint=false;if(launchAutoMiss(menu,autoMissFiles[autoMissSelected]))return 2;}
        else if(!autoMissConfirm)autoMissConfirm=true;
        else{deleteAutoMiss(autoMissFiles[autoMissSelected]);loadAutoMissList();autoMissConfirm=false;}
    }
    return 1;
}
int64_t player(void* p) {
    bool enabled=active&&config.enabled;
    auto& state=field<uint8_t>(p,Off::PlayerState);
    if(enabled&&(config.flags&Invincible) && (state==0||state==3)) {
        state=3;field<int>(p,Off::PlayerInvulnerable)=2;
    }
    if(enabled&&(config.flags&AutoBomb)&&state==2&&mem<int8_t>(Rva::Bombs)>0) {
        mem<uint16_t>(Rva::Input)|=2;mem<uint16_t>(Rva::PreviousInput)&=~2;
    }
    // Let a locked last life take the normal miss/respawn path, without letting
    // the native zero-life branch end the practice. Restore before HUD draw.
    if((resourceLocks&InfiniteLives)&&lockedLives==0)mem<int8_t>(Rva::Lives)=1;
    // Playing live from a replay: the respawn after a last-life miss would set
    // game over and end the replay. Hold one life through it; the pause menu
    // opens instead, offering a retry from the takeover point.
    bool lastLife=playback&&takenOver&&mem<int8_t>(Rva::Lives)<=0&&state==2;
    if(lastLife)mem<int8_t>(Rva::Lives)=1;
    // Collision sets state 2 (hit) outside this update; the deathbomb window
    // then runs here, and the native miss counter ticks when it expires.
    if(state==2&&deathBombsUsed<0){deathBombsUsed=mem<int>(Rva::BombsUsed);deathHandled=false;hitTick=simulationTick;}
    int missesBefore=mem<int>(Rva::Misses);
    // Classic counts misses at the hit itself; its deathbomb window ends when
    // this timer runs out while the player is still hit.
    auto& deathTimer=field<int>(p,Off::PlayerDeathTimer);
    bool windowOpen=state==2&&deathTimer>0;
    auto result=originalPlayer(p);
    if(lastLife&&mem<int8_t>(Rva::Lives)==1)mem<int8_t>(Rva::Lives)=0;
    bool missed=IsClassic()?windowOpen&&state==2&&deathTimer==0:mem<int>(Rva::Misses)!=missesBefore;
    if(deathBombsUsed>=0) {
        if(!deathHandled&&missed) {
            deathHandled=true;
            if(mem<int>(Rva::BombsUsed)==deathBombsUsed) {
                ++trackerMisses;rewind::noteMiss(hitTick);
                if(autoSaveReplay&&active&&!playback&&!rewind::muted)autoSaveReplayOnMiss();
                if(autoRetry&&active&&!playback&&!rewind::muted)RequestPracticeRestart();
                if(lastLife&&!rewind::muted)pauseRequested=true;
            }
        }
        if(state!=2)deathBombsUsed=-1;
    }
    restoreResourceLocks();
    return result;
}
int64_t enemy(void* p) {
    // Timer locking is applied around the actual enemy callback, on the game thread.
    int timers[256]{};int timelineBefore=mem<int>(Rva::TimelineFrame);bool locked=active&&config.enabled&&(config.flags&TimeLock);
    const size_t stride=Off::EnemyStride;
    if(locked)for(int i=0;i<256;i++)timers[i]=field<int>(p,8+i*stride+4);
    auto result=originalEnemy(p);
    UpdateGenzanmiBow(p);
    if(locked)for(int i=0;i<256;i++) {
        auto off=8+i*stride;
        if(field<uint8_t>(p,off+Off::EnemyFlags)&0x80)field<int>(p,off+4)=timers[i];
    }
    if(locked && config.stage<=5 && config.stage!=3) {
        // Match TH06's midboss-only workaround. Boss introductions must keep
        // advancing so timeline interrupts can enter the actual attack.
        constexpr int starts[]={2008,2588,0,4132,3374};
        constexpr int lengths[]={48*60,32*60,0,40*60,70*60};
        constexpr int waits[]={4*60,15*60,0,12*60,5*60};
        int st=config.stage-1,start=NativeTimelineFrame(config.stage,starts[st]);
        if(timelineBefore>=start && timelineBefore<start+lengths[st])
            for(int i=0;i<256;++i)if((field<uint8_t>(p,8+i*stride+Off::EnemyFlags)&0x80)&&(field<uint8_t>(p,8+i*stride+Off::EnemyFlags2)&8)){
                mem<int>(Rva::TimelineFrame)=std::max(timelineBefore,start+waits[st]);break;
            }
    }
    if(trace!=INVALID_HANDLE_VALUE){auto tick=simulationTick;
      if(tick%60==0&&tick!=tracedTick){tracedTick=tick;uint64_t hash=0;
        for(int i=0;i<256;++i){auto off=8+i*stride;if(field<uint8_t>(p,off+Off::EnemyFlags)&0x80){
          hash=hash*1099511628211ULL^digest(static_cast<char*>(p)+off+Off::EnemyPosition,12);
          hash=hash*1099511628211ULL^uint64_t(field<int>(p,off+Off::EnemyLife));
          hash=hash*1099511628211ULL^uint64_t(field<int>(p,off+4));
          hash=hash*1099511628211ULL^uint64_t(field<int16_t>(p,off+Off::EnemyAnm));}}
        char line[256];auto length=sprintf_s(line,"%u,%llu,%u,%u,%d,%d,%d,%llu\n",tick,hash,mem<uint16_t>(Rva::RandomSeed),mem<uint32_t>(Rva::RandomCount),mem<int8_t>(Rva::Lives),mem<int8_t>(Rva::Bombs),mem<int32_t>(Rva::StageGraze),readScore(Rva::Score));
        DWORD written;WriteFile(trace,line,DWORD(length),&written,nullptr);
      }}
    if(!playback)clearRateFrame(p);
    ++simulationTick;
    // Stop at the seek target without pausing; hand control back for a takeover.
    if(rewinding&&mem<int>(Rva::Stage)==seekStage&&simulationTick>=seekTick){rewinding=false;takenOver=seekTakeover;}
    return result;
}
void finalPhase(void* enemyObject,void* instr) {
    auto age=field<int>(enemyObject,4);
    if(active&&config.enabled&&config.stage==7&&config.section==THPrac::TH06::TH06_ST7_END_S10&&config.phase==1)field<int>(enemyObject,4)=7200;
    originalFinal(enemyObject,instr);field<int>(enemyObject,4)=age;
}
// Classic: GameManager's deleted callback. On a retry it stops the BGM unless
// the title demo flag is set, and appends the end-of-stage marker at the
// replay cursor; a replay being restarted must keep its recorded input there.
Callback originalDeleted{};
struct ReplayTail { uint8_t* manager{}; uint8_t* cursor{}; uint8_t bytes[0x18]{}; uint8_t* stageEnd{}; int stage{}; bool saved{}; };
bool copyBytes(void* to,const void* from,size_t size) {
    __try{memcpy(to,from,size);return true;}
    __except(EXCEPTION_EXECUTE_HANDLER){return false;}
}
int64_t deleted(void* p) {
    ReplayTail tail;
    auto rm=mem<uint8_t*>(Rva::ReplayManager);
    if(classicRestart&&rm&&rm[8]) {
        tail.manager=rm;tail.cursor=*reinterpret_cast<uint8_t**>(rm);tail.stage=mem<int>(Rva::Stage);
        if(tail.cursor&&tail.stage>=1&&tail.stage<=7) {
            tail.stageEnd=*reinterpret_cast<uint8_t**>(rm+0x38+(tail.stage-1)*8);
            tail.saved=copyBytes(tail.bytes,tail.cursor+0xc,sizeof(tail.bytes));
        }
    }
    bool keep=classicRestart&&classicKeepBgm;
    uint8_t demo=mem<uint8_t>(Rva::Demo);
    if(keep)mem<uint8_t>(Rva::Demo)=1;
    auto result=originalDeleted(p);
    if(keep)mem<uint8_t>(Rva::Demo)=demo;
    if(tail.saved&&mem<uint8_t*>(Rva::ReplayManager)==tail.manager) {
        copyBytes(tail.cursor+0xc,tail.bytes,sizeof(tail.bytes));
        *reinterpret_cast<uint8_t**>(tail.manager)=tail.cursor;
        *reinterpret_cast<uint8_t**>(tail.manager+0x38+(tail.stage-1)*8)=tail.stageEnd;
    }
    return result;
}
void transition(void* menuObject,int origin,int mode) {
    if(origin==0x16 && field<uint8_t>(menuObject,Off::MenuPracticeFlag) && !field<uint8_t>(menuObject,Off::MenuSpellFlag)) {
        selectedDifficulty=std::clamp(MenuDifficulty(),0,3);
        practiceMenu=menuObject;practiceTransitionMode=mode;OpenPractice();return;
    }
    originalTransition(menuObject,origin,mode);
}
int64_t playBgm(void* supervisor,const char* path) {
    if(initializingPractice && bossBgm(config)) {
        auto stageData=mem<uintptr_t>(Rva::StageData);
        if(stageData)path=reinterpret_cast<const char*>(stageData+0x310);
    }
    // Genzanmi Bow with the alternative track: the Extra boss theme (track 15)
    // becomes NC's track 16, The Scarlet Devil Appears Late (the one track with
    // a single version in bgm and bgm2; track 18 is Eastern Dream), in whatever
    // form the path names it.
    static std::string bowPath;
    if(active && config.section==GenzanmiBow && config.bowBgm==1 && path) {
        bowPath=path;
        auto at=bowPath.find("th06_15");
        if(at!=std::string::npos){bowPath.replace(at,7,"th06_16");path=bowPath.c_str();}
    }
    if(!rewind::noteBgm(supervisor,path))return 0;
    // Classic retry with "keep BGM": the track from before the retry keeps playing.
    if(classicSkipBgm){classicSkipBgm=false;return 0;}
    return originalBgm(supervisor,path);
}
// Runs the native menu callback with its input replaced for this frame.
int64_t menuWithInput(void* p,uint16_t input,uint16_t previous,uint16_t repeat) {
    auto savedInput=mem<uint16_t>(Rva::Input),savedPrevious=mem<uint16_t>(Rva::PreviousInput),savedRepeat=mem<uint16_t>(Rva::InputRepeat);
    mem<uint16_t>(Rva::Input)=input;mem<uint16_t>(Rva::PreviousInput)=previous;mem<uint16_t>(Rva::InputRepeat)=repeat;
    auto result=originalMenu(p);
    mem<uint16_t>(Rva::Input)=savedInput;mem<uint16_t>(Rva::PreviousInput)=savedPrevious;mem<uint16_t>(Rva::InputRepeat)=savedRepeat;
    return result;
}
int64_t menu(void* p) {
    if(launchOptions.practice) {
        int handled=autoMissMenu(p);
        if(handled==2)return 0;
        if(handled)return menuWithInput(p,0,0,0);
    }
    if(practiceMenu==p) {
        int action=TakePracticeAction();
        if(!action) {
            // The native callback returns 1 to remain in the chain. Keep its
            // animation/render work running, while masking stage-menu input.
            return menuWithInput(p,0,0,0);
        }
        practiceMenu=nullptr;
        if(action==1) {
            selectParameters();
            armed=requested.enabled!=0;
            if(IsClassic()) {
                // Classic's own stage select starts the game: give it the chosen
                // stage and one decide press.
                field<int>(p,Off::MenuCursor)=requested.stage-1;
                return menuWithInput(p,0x100,0,0);
            }
            confirmNativePractice=true;
            param<int>(LaunchParam::Stage)=requested.stage-1;
            originalTransition(p,0x16,practiceTransitionMode);
        } else if(!IsClassic())field<int>(p,Off::MenuTimer)=0;
        return 1;
    }
    // Classic: the decide press on its practice stage select opens the practice settings.
    if(IsClassic() && launchOptions.practice && field<int>(p,Off::MenuState)==Off::MenuPracticeStages &&
       field<int>(p,Off::MenuTimer)>=Off::MenuPracticeReady) {
        auto input=mem<uint16_t>(Rva::Input),previous=mem<uint16_t>(Rva::PreviousInput);
        if((input&0x101)&&!(previous&0x101)) {
            selectedDifficulty=std::clamp(MenuDifficulty(),0,3);
            practiceMenu=p;OpenPractice();
            return menuWithInput(p,0,0,0);
        }
    }
    if(!IsClassic() && confirmNativePractice && field<int>(p,Off::MenuState)==Off::MenuPracticeConfirm && field<int>(p,Off::MenuTimer)>14) {
        confirmNativePractice=false;
        auto input=mem<uint16_t>(Rva::Input),previous=mem<uint16_t>(Rva::PreviousInput);
        mem<uint16_t>(Rva::Input)=0x100;mem<uint16_t>(Rva::PreviousInput)=0;
        auto result=originalMenu(p);
        mem<uint16_t>(Rva::Input)=input;mem<uint16_t>(Rva::PreviousInput)=previous;
        return result;
    }
    if(field<int>(p,Off::MenuState)==Off::MenuMain) {
        rewind::clear();rewind::scanning=false;
        armed=false;confirmNativePractice=false;
        active=false;retryPending=false;
        if(speedOwned){speed(originalFps);speedOwned=false;}
    }
    return originalMenu(p);
}
DWORD WINAPI start(void*) {
    wchar_t diagnostic[8];diagnostics=GetEnvironmentVariableW(L"TH06NC_PRACTICE_TRACE",diagnostic,8)>0;
    imageBase=base=reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    if(HANDLE options=OpenFileMappingW(FILE_MAP_READ,FALSE,launchName(GetCurrentProcessId()).c_str())) {
        if(auto view=static_cast<const LaunchOptions*>(MapViewOfFile(options,FILE_MAP_READ,0,0,sizeof(LaunchOptions)))) {
            if(view->magic==Magic && view->version==Protocol &&
                (view->practice==0||view->practice==1) && (view->lowLatency==0||view->lowLatency==1) &&
                view->language>=0 && view->language<=2)launchOptions=*view;
            UnmapViewOfFile(view);
        }
        CloseHandle(options);
    }
    language.store(launchOptions.language);
    mapping=CreateFileMappingW(INVALID_HANDLE_VALUE,nullptr,PAGE_READWRITE,0,sizeof(Shared),mapName(GetCurrentProcessId()).c_str());
    if(!mapping)return 1;
    shared=static_cast<Shared*>(MapViewOfFile(mapping,FILE_MAP_ALL_ACCESS,0,0,sizeof(Shared)));
    mutex=CreateMutexW(nullptr,FALSE,mutexName(GetCurrentProcessId()).c_str());
    if(!shared||!mutex)return 2;
    new(shared) Shared();
    shared->language=launchOptions.language;
    shared->practiceEnabled=launchOptions.practice;
    int variant=fileVariant(executablePath());
    if(variant<0) {status.error=1;message(L"游戏版本不匹配：仅支持已核对的新典 1.03 或 Classic EXE");sync();return 3;}
    if(variant==int(Variant::Classic))UseClassic();
    loadOptions();
    if(MH_Initialize()!=MH_OK) {status.error=2;message(L"初始化钩子失败");sync();return 4;}
    struct Hook {uintptr_t rva;void* target;void** original;};
    Hook hooks[]={{Rva::GameInit,(void*)init,(void**)&originalInit},{Rva::GameUpdate,(void*)update,(void**)&originalUpdate},
      {Rva::PlayerUpdate,(void*)player,(void**)&originalPlayer},{Rva::EnemyUpdate,(void*)enemy,(void**)&originalEnemy},
      {Rva::EclUpdate,(void*)ecl,(void**)&originalEcl},{Rva::FinalSpellRage,(void*)finalPhase,(void**)&originalFinal},
      {Rva::MenuUpdate,(void*)menu,(void**)&originalMenu},{Rva::MenuTransition,(void*)transition,(void**)&originalTransition},
      {Rva::PlayBgm,(void*)playBgm,(void**)&originalBgm},
      {Rva::ResultInit,(void*)resultInit,(void**)&originalResultInit},
      {Rva::ReplayInput,(void*)replayInput,(void**)&originalReplayInput},
      {Rva::WriteFile,(void*)writeFile,(void**)&originalWrite},{Rva::SupervisorUpdate,(void*)supervisor,(void**)&originalSupervisor},
      {Rva::GameDeleted,(void*)deleted,(void**)&originalDeleted},
      {Rva::PlaySounds,(void*)rewind::playSounds,(void**)&rewind::originalPlaySounds},
      {Rva::PlaySoundMem,(void*)rewind::playSoundMem,(void**)&rewind::originalPlaySoundMem}};
    // An RVA of 0 is a hook the running build does not need.
    if(launchOptions.practice)for(auto& h:hooks)if(h.rva&&MH_CreateHook((void*)(base+h.rva),h.target,h.original)!=MH_OK){
        MH_Uninitialize();status.error=3;message(L"创建钩子失败，未应用补丁");sync();return 5;}
    if((launchOptions.lowLatency||launchOptions.practice) && MH_CreateHook((void*)(base+Rva::CalcChain),(void*)calc,(void**)&originalCalc)!=MH_OK){
        MH_Uninitialize();status.error=3;message(L"创建显示钩子失败，未应用补丁");sync();return 5;}
    if(!InstallOverlay(launchOptions.lowLatency!=0)){MH_Uninitialize();status.error=6;message(L"Direct3D 11 界面挂钩初始化失败。");sync();return 7;}
    if(MH_EnableHook(MH_ALL_HOOKS)!=MH_OK){MH_Uninitialize();status.error=4;message(L"启用钩子失败");sync();return 6;}
    status.ready=1;
    message(launchOptions.practice?L"已连接。从 Practice Start 选择单面后设置练习参数。":L"已连接，仅应用低延迟显示。");
    sync();return 0;
}
}
BOOL WINAPI DllMain(HINSTANCE instance,DWORD reason,LPVOID) {
    if(reason==DLL_PROCESS_ATTACH){DisableThreadLibraryCalls(instance);HANDLE t=CreateThread(nullptr,0,start,nullptr,0,nullptr);if(t)CloseHandle(t);}
    return TRUE;
}

namespace THPrac::TH06NC {
// NC menus select into the launch parameters; from the game start on (next
// state 2, which includes GameInit) the GameManager holds the values in use.
bool menuSelection(){return Rva::LaunchParams&&mem<int>(Rva::NextState)!=2;}
// Classic picks the stage on its own stage select; the settings follow its cursor.
int MenuStage(){
    if(IsClassic()&&practiceMenu)return std::clamp(field<int>(practiceMenu,Off::MenuCursor),0,6);
    if(menuSelection())return param<int>(LaunchParam::Stage);
    return mem<int>(Rva::Stage);
}
int MenuDifficulty(){return menuSelection()?param<int>(LaunchParam::Difficulty):mem<int>(Rva::Difficulty);}
int NativeRank(int difficulty){return mem<int>(Rva::NativeRanks+Rva::NativeRankStride*std::clamp(difficulty,0,4));}
int MenuShot(){
    if(menuSelection())return std::clamp(param<int>(LaunchParam::Character),0,1)*2+std::clamp(param<int>(LaunchParam::Shot),0,1);
    return mem<uint8_t>(Rva::Character)*2+mem<uint8_t>(Rva::Shot);
}
bool PracticeActive(){return active && mem<int>(Rva::CurrentState)==2 && mem<int>(Rva::NextState)==2;}
bool PauseAvailable(){return (active||playback) && mem<int>(Rva::CurrentState)==2 && mem<int>(Rva::NextState)==2;}
// 0 = normal, 1 = fast-forwarding to the takeover frame, 2 = playing live from
// a replay.
int ReplayTakeoverState(){return !playback?0:rewinding||rewind::scanning?1:takenOver?2:0;}
bool NoMoreMissNotice(){return GetTickCount64()<rewind::noMissUntil;}
uint32_t PracticeFlags(){return playback?config.flags:requested.flags;}
int PracticeLanguage(){return language.load(std::memory_order_relaxed);}
void ChangeRequested(void(*change)(Settings&)) {
    if(!active||playback)return;
    auto lock=WaitForSingleObject(mutex,100);
    if(lock==WAIT_OBJECT_0||lock==WAIT_ABANDONED){change(shared->settings);requested=shared->settings;ReleaseMutex(mutex);}
}
void RequestPracticeRestart(){ChangeRequested([](Settings& s){++s.restart;});}
int PracticeFps(){return requested.fps;}
bool TrackerShown(){return trackerOpen && mem<int>(Rva::CurrentState)==2;}
int TrackerMisses(){return trackerMisses;}
int TrackerBombs(){return mem<int>(Rva::BombsUsed);}
bool AutoRetry(){return autoRetry;}
void SetAutoRetry(bool enabled){autoRetry=enabled;saveOptions();}
bool RetryOnClear(){return retryOnClear;}
void SetRetryOnClear(bool enabled){retryOnClear=enabled;saveOptions();}
bool ReplayRewind(){return replayRewind;}
void SetReplayRewind(bool enabled){replayRewind=enabled;saveOptions();}
// 0 = playing, 1 = rewinding a replay, 2 = rewound to the earliest snapshot of this stage.
int ReplayRewindState(){return !rewind::reversing?0:rewind::atOldest?2:1;}
// 0 = playing, 1 = rewinding, 2 = rewound to the earliest snapshot of this stage.
bool AutoSaveReplay(){return autoSaveReplay;}
void SetAutoSaveReplay(bool enabled){autoSaveReplay=enabled;saveOptions();}
int ReplaySaveNotice(){return GetTickCount64()<saveNoticeUntil?saveNoticeResult.load():0;}
bool AutoMissHint(){return autoMissHint;}
bool AutoMissOpen(){return autoMissOpen;}
int AutoMissDeleteState(){return !autoMissOpen||!autoMissColumn?0:autoMissConfirm?2:1;}
const std::vector<AutoMissInfo>& AutoMissEntries(int& selected){selected=autoMissSelected;return autoMissInfo;}
bool TrackerClearRate(uint32_t rate[4]){return clearRates.Get(rate);}
void SetPracticeFps(int fps) {
    if(!active||playback)return;
    auto lock=WaitForSingleObject(mutex,100);
    if(lock==WAIT_OBJECT_0||lock==WAIT_ABANDONED){shared->settings.fps=std::clamp(fps,30,240);requested=shared->settings;ReleaseMutex(mutex);}
}
}
