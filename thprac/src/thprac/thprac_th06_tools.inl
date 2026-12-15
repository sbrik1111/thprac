// Practice tools for the original game (EoSD 1.02h), ported from the
// New Classic / Classic module (th06nc/runtime.cpp, th06nc/rewind.inl):
// retry on miss / on section clear, per-section clear rates, replay takeover,
// replay seeking ("Back 5 seconds", "5 s before next miss", rewinding a
// replay), AutoMiss replay saving and the AutoMiss list on the replay screen.
// Included by thprac_th06.cpp inside namespace THPrac::TH06, after the GUI classes.
namespace Tools {
using namespace ::THPrac::PracticeTools; // thprac_practice_tools.h

// ---- Game addresses (1.02h) ----
// Field offsets checked against the 1.02h code that uses them.
static_assert(offsetof(Player, respawnTimer) == 0x9d8 && offsetof(Player, playerState) == 0x9e0);
static_assert(offsetof(GameManager, isInReplay) == 0x1c && offsetof(GameManager, livesRemaining) == 0x181a);
static_assert(offsetof(GameManager, isInGameMenu) == 0x181f && offsetof(GameManager, isInRetryMenu) == 0x1820);
static_assert(offsetof(GameManager, demoMode) == 0x1824 && offsetof(GameManager, gameFrames) == 0x1a30);
static_assert(offsetof(Supervisor, curState) == 0x18c && offsetof(ZunGui, impl) == 4);
static Player* const PLAYER = (Player* const)0x6ca628;
constexpr uintptr_t REPLAY_MANAGER_PTR = 0x6d3f18;  // ReplayManager* (heap, 0x74 bytes)
constexpr uintptr_t STAGE_ADDR = 0x487b10;          // g_Stage: quadVms @0, quadCount @8
constexpr uintptr_t SE_QUEUE_ADDR = 0x6d3f50 + 0x620; // SoundPlayer::soundBuffersToPlay[3]
constexpr uintptr_t INPUT_EIGHTH_ADDR = 0x69d90c;
constexpr uintptr_t INPUT_HELD_ADDR = 0x69d910;
constexpr uintptr_t RUN_CALC_CHAIN_ADDR = 0x41ca10;
constexpr uintptr_t PLAY_AUDIO_ADDR = 0x424b5d;
// ScreenEffect calc callbacks; their heap ScreenEffect (0x30 bytes) is game state.
constexpr uintptr_t SCREEN_EFFECT_CALCS[] = { 0x42f800, 0x42fc80, 0x42ffc0 };
constexpr size_t REPLAY_MANAGER_SIZE = 0x74, GUI_IMPL_SIZE = 0x2c44, ANM_VM_SIZE = 0x110, SCREEN_EFFECT_SIZE = 0x30;
// Game state kept in snapshots: everything from the ASCII manager to the RNG and
// input (bullets, enemies, effects, ECL, stage, GUI, game manager), the item
// manager and the player. The chain, D3D/sound/menu objects and the CRT stay live.
constexpr uintptr_t SNAPSHOT_BLOCKS[][2] = { { 0x47b8e0, 0x69d918 }, { 0x69e268, 0x6c6bd4 }, { 0x6ca628, 0x6d3f1c } };

constexpr uint16_t BTN_SHOOT = 1, BTN_BOMB = 2, BTN_FOCUS = 4, BTN_MENU = 8, BTN_UP = 0x10, BTN_DOWN = 0x20,
                   BTN_LEFT = 0x40, BTN_RIGHT = 0x80, BTN_SKIP = 0x100, BTN_ENTER = 0x1000;
constexpr int SUPERVISOR_STATE_GAME = 2, SUPERVISOR_STATE_TITLE = 1, SUPERVISOR_STATE_REPLAY_MENU = 8;
constexpr uint32_t SEEK_LEAD = 300; // 5 seconds

// Original timeline frame at which each stage portion starts (same as THStageWarp).
constexpr int PORTION_COUNTS[7] = { 6, 4, 7, 9, 5, 2, 7 };
constexpr int PORTION_STARTS[7][9] = {
    { 68, 580, 1160, 1540, 2348, 4438 }, { 270, 924, 3528, 4563 }, { 340, 1050, 1670, 2762, 3807, 4118, 5274 },
    { 380, 1454, 2328, 0x0d40, 4872, 5712, 7434, 8354, 9784 }, { 350, 1352, 2292, 3814, 6774 }, { 380, 1484 },
    { 380, 1300, 2600, 3680, 4803, 5933, 7733 }
};

template <class T> T& Mem(uintptr_t addr) { return *(T*)addr; }
uint16_t& Input() { return Mem<uint16_t>(INPUT_ADDR); }
uint16_t& PrevInput() { return Mem<uint16_t>(INPUT_PREV_ADDR); }

// ---- Common state ----
uint32_t stageBase = 0;            // gameFrames at the start of the current stage
uint32_t Tick() { return GAME_MANAGER->gameFrames - stageBase; }
bool Playback() { return GAME_MANAGER->isInReplay && !GAME_MANAGER->demoMode; }
bool InGame() { return SUPERVISOR->curState == SUPERVISOR_STATE_GAME && SUPERVISOR->wantedState == SUPERVISOR_STATE_GAME && !GAME_MANAGER->demoMode; }
bool Paused() { return GAME_MANAGER->isInGameMenu || GAME_MANAGER->isInRetryMenu; }
bool PracticeActive() { return thPracParam.mode == 1 && !GAME_MANAGER->isInReplay && !GAME_MANAGER->demoMode; }

bool detourOk = false;             // calc chain detour installed
bool nested = false;               // extra calc runs inside one rendered frame
bool muted = false;                // frames run again: no SE, no BGM changes, no side effects
uint16_t heldInput = 0;            // polled input of the last pass, before a replay overwrites it
bool takenOver = false;            // playing live from a replay
uint32_t takeoverTick = 0;
bool pauseRequested = false, retryPending = false;
bool expectStageBgm = false;

// ---- Pause-menu options, saved in %APPDATA%\thprac\th06-options.txt ----
bool autoRetry = false, retryOnClear = false, autoSaveReplay = false, replayRewind = true;
const BoolOption<> OPTIONS[] = {
    { "retry_on_hit", &autoRetry },
    { "retry_on_clear", &retryOnClear },
    { "save_replay_on_miss", &autoSaveReplay },
    { "replay_rewind", &replayRewind },
};
void LoadOptions() { PracticeTools::LoadOptions(L"th06-options.txt", OPTIONS); }
void SaveOptions() { PracticeTools::SaveOptions(L"th06-options.txt", OPTIONS); }

// ---- Per-section no-miss/no-bomb clear rate ----
ClearRates clearRates { L"th06-clears.txt" };
enum class RateState { Off, Waiting, Running, Done };
// A boss attack is identified by its armed life/timer callbacks.
struct Armed {
    int life = -1, timer = -1, lifeSub = -1, timerSub = -1;
    bool operator==(const Armed&) const = default;
};
RateState rateState = RateState::Off;
bool rateBoss = false, rateFailed = false;
int rateEndFrame = -1, rateBombs = 0, rateArmedAge = 0, clearRetryFrames = 0;
uint32_t rateMisses = 0;
Armed rateArmed {}, rateLocked {};

// ---- Miss detection (deathbombs excluded) ----
bool wasDead = false, deathHandled = false;
int deathBombs = 0;
uint32_t hitTick = 0;

void ResetClearAttempt()
{
    rateBombs = GAME_MANAGER->bombsUsed;
    rateMisses = tracker_info.th06.misses;
    rateFailed = false;
}
void StartClearRate()
{
    rateState = RateState::Off;
    clearRates.shown = false;
    clearRetryFrames = 0;
    if (!PracticeActive() || thPracParam.section == 0)
        return;
    char key[128];
    sprintf_s(key, "st%d-sec%d-ph%d-d%d-shot%d-fake%d", thPracParam.stage + 1, thPracParam.section, thPracParam.phase,
        thPracParam.stage == 6 ? 4 : std::min<int>(GAME_MANAGER->difficulty, 3),
        GAME_MANAGER->character * 2 + GAME_MANAGER->shotType, thPracParam.fakeType - 1);
    rateArmed = {};
    rateArmedAge = 0;
    ResetClearAttempt();
    int section = thPracParam.section;
    int portion = section >= 10000 && section < 20000 ? section % 100 : 0;
    int portionStage = portion ? (section - 10000) / 100 : 0;
    // Stage portions and the books end on the timeline; other sections are one boss attack.
    rateBoss = !portion && section != TH06_ST4_BOOKS;
    rateEndFrame = -1;
    if (portion && portionStage >= 1 && portionStage <= 7 && portion < PORTION_COUNTS[portionStage - 1])
        rateEndFrame = PORTION_STARTS[portionStage - 1][portion];
    clearRates.Begin(key);
    if (rateBoss)
        rateState = RateState::Waiting;
    else {
        rateState = RateState::Running;
        clearRates.Count(false);
    }
}
bool Invincible();
void RequestRetry() { retryPending = true; }
// Once per game frame, before it runs.
void ClearRateFrame()
{
    // Retry-on-clear waits a moment so the end of the section stays visible.
    if (clearRetryFrames > 0 && --clearRetryFrames == 0 && !muted)
        RequestRetry();
    if (rateState != RateState::Waiting && rateState != RateState::Running)
        return;
    // A hit fails the attempt: it becomes a miss or costs a bomb.
    if (GAME_MANAGER->bombsUsed != rateBombs || tracker_info.th06.misses != rateMisses || PLAYER->playerState == 2 || Invincible())
        rateFailed = true;
    auto isBoss = [](const Enemy& e) { return e.flags.isSlotOccupied && e.flags.isBoss; };
    bool ended = false;
    if (!rateBoss) {
        // Ends at the next portion, or when a midboss/boss arrives.
        if (rateEndFrame >= 0 && ENEMY_MANAGER->timelineTime.current >= rateEndFrame)
            ended = true;
        for (int i = 0; i < 256 && !ended; ++i)
            ended = isBoss(ENEMY_MANAGER->enemies[i]);
    } else {
        const Enemy* boss = nullptr;
        for (int i = 0; i < 256 && !boss; ++i) {
            const auto& e = ENEMY_MANAGER->enemies[i];
            if (isBoss(e) && (e.lifeCallbackThreshold >= 0 || e.timerCallbackThreshold >= 0))
                boss = &e;
        }
        Armed now {};
        if (boss)
            now = { boss->lifeCallbackThreshold, boss->timerCallbackThreshold, boss->lifeCallbackSub, boss->timerCallbackSub };
        if (rateState == RateState::Waiting) {
            // Skip lead-in attacks that practice recipes end immediately.
            if (boss && now == rateArmed) {
                if (++rateArmedAge >= 60) {
                    rateLocked = now;
                    rateState = RateState::Running;
                    ResetClearAttempt();
                    clearRates.Count(false);
                }
            } else {
                rateArmed = now;
                rateArmedAge = 0;
            }
        } else
            ended = !(now == rateLocked); // A fired callback or a defeated boss ends the attack.
    }
    if (ended && rateState == RateState::Running) {
        rateState = RateState::Done;
        if (!rateFailed)
            clearRates.Count(true);
        if (retryOnClear)
            clearRetryFrames = 30;
    }
}

// ---- Replay snapshots ----
// While a replay stage runs, snapshots of the game's own state are taken every
// INTERVAL frames: the static game objects (SNAPSHOT_BLOCKS) and the heap
// objects the calc chain works on (replay manager, GUI implementation, stage
// quad VMs, screen effects). D3D, sound, menus and chain links stay live.
// Restoring a snapshot and running the frames after it again without
// rendering, with the replay's input, reaches any earlier frame of the stage:
// for seeking, and for rewinding while Shot + Skip is held.
//
// Rewinding (hold Shot + Skip) only works while watching a replay, never in live play
// or while playing live from a replay: no input of live play is ever recorded,
// so there is nothing to run again. A taken-over game can only go back by
// leaving live play (Back 5 seconds, Retry from takeover).
namespace Rewind {
    constexpr uint32_t INTERVAL = 30;
    constexpr size_t CHUNK_SIZE = 256, SLAB_CHUNKS = 4096;
    constexpr size_t MAX_SLABS = 256; // 256 MiB of chunk data in this 32-bit process
    struct Chunk {
        uintptr_t addr;
        uint32_t size;
    };
    enum class RootKind { ReplayManager, GuiImpl, StageQuads, ScreenEffect };
    struct Root {
        RootKind kind;
        uintptr_t ptr;
        size_t size;
        uintptr_t callback;
        std::vector<uint8_t> data;
    };
    struct Module {
        uint32_t trackerMisses;
        bool wasDead, deathHandled;
        int deathBombs;
        uint32_t hitTick;
        RateState rateState;
        bool rateFailed;
        int rateBombs;
        uint32_t rateMisses;
        int rateArmedAge, clearRetryFrames;
        Armed rateArmed, rateLocked;
        bool elBgmChanged;
    };
    struct Snapshot {
        uint32_t tick;
        std::vector<uint32_t> chunks;
        std::vector<Root> roots;
        Module module;
    };

    std::vector<Chunk> layout;
    std::vector<std::unique_ptr<uint8_t[]>> slabs;
    size_t used = 0;
    std::vector<Snapshot> snapshots;
    bool snapshotNext = false;      // take a snapshot at the next calc (takeover start)
    bool reversing = false;         // the last rendered frame came from a rewind
    constexpr uint32_t HOLD_FAST = 120;
    uint32_t holdFrames = 0;        // frames Shot + Skip has been held
    bool atOldest = false;

    // BGM started during this stage, in tick order. Seeking to before one of
    // them switches the music back to the one playing at that point.
    struct Bgm {
        uint32_t tick;
        std::string path;
    };
    std::vector<Bgm> bgms;
    size_t bgmPlaying = SIZE_MAX;
    size_t BgmAt(uint32_t tick)
    {
        size_t i = SIZE_MAX;
        for (size_t k = 0; k < bgms.size(); ++k)
            if (bgms[k].tick <= tick)
                i = k;
        return i;
    }
    void FixBgm()
    {
        auto i = BgmAt(Tick());
        if (i == bgmPlaying || i == SIZE_MAX)
            return;
        bgmPlaying = i;
        asm_call<PLAY_AUDIO_ADDR, Thiscall>(SUPERVISOR, bgms[i].path.c_str());
    }
    void ClearSe()
    {
        for (int i = 0; i < 3; ++i)
            Mem<int32_t>(SE_QUEUE_ADDR + 4 * i) = -1;
    }

    void BuildLayout()
    {
        if (!layout.empty())
            return;
        for (auto& b : SNAPSHOT_BLOCKS)
            for (uintptr_t a = b[0]; a < b[1]; a += CHUNK_SIZE)
                layout.push_back({ a, uint32_t(std::min<uintptr_t>(CHUNK_SIZE, b[1] - a)) });
    }
    bool InBlocks(uintptr_t p)
    {
        for (auto& b : SNAPSHOT_BLOCKS)
            if (p >= b[0] && p < b[1])
                return true;
        return false;
    }
    uint8_t* ChunkData(uint32_t id) { return slabs[id / SLAB_CHUNKS].get() + size_t(id % SLAB_CHUNKS) * CHUNK_SIZE; }
    uint32_t AddChunk(const void* p, size_t n)
    {
        if (used / SLAB_CHUNKS >= slabs.size())
            slabs.push_back(std::make_unique<uint8_t[]>(SLAB_CHUNKS * CHUNK_SIZE));
        auto id = uint32_t(used++);
        memcpy(ChunkData(id), p, n);
        return id;
    }
    // Dropped snapshots leave their chunks behind; copy the live ones into fresh
    // slabs once more than half of the pool is unused (or when forced).
    void Compact(bool force = false)
    {
        std::vector<uint32_t> remap(used, UINT32_MAX);
        size_t referenced = 0;
        for (auto& s : snapshots)
            for (auto c : s.chunks)
                if (remap[c] == UINT32_MAX) {
                    remap[c] = 0;
                    ++referenced;
                }
        if (!force && (used < SLAB_CHUNKS || referenced * 2 > used))
            return;
        auto old = std::move(slabs);
        slabs.clear();
        used = 0;
        std::fill(remap.begin(), remap.end(), UINT32_MAX);
        for (auto& s : snapshots)
            for (auto& c : s.chunks) {
                if (remap[c] == UINT32_MAX)
                    remap[c] = AddChunk(old[c / SLAB_CHUNKS].get() + size_t(c % SLAB_CHUNKS) * CHUNK_SIZE, CHUNK_SIZE);
                c = remap[c];
            }
    }
    // Over the memory budget: keep the newest snapshots dense and thin out the older ones.
    void Thin()
    {
        if (snapshots.size() < 8)
            return;
        std::vector<Snapshot> kept;
        size_t dense = snapshots.size() - std::min<size_t>(snapshots.size(), 40);
        for (size_t i = 0; i < snapshots.size(); ++i)
            if (i == 0 || i >= dense || i % 2 == 0)
                kept.push_back(std::move(snapshots[i]));
        snapshots = std::move(kept);
        Compact(true);
    }
    void Clear()
    {
        snapshots.clear();
        slabs.clear();
        used = 0;
        snapshotNext = false;
        reversing = atOldest = false;
        bgms.clear();
        bgmPlaying = SIZE_MAX;
    }
    // Live play continues from tick: everything recorded after it is a future
    // that no longer happens.
    void DropAfter(uint32_t tick)
    {
        while (!snapshots.empty() && snapshots.back().tick > tick)
            snapshots.pop_back();
        while (!bgms.empty() && bgms.back().tick > tick)
            bgms.pop_back();
        if (bgmPlaying != SIZE_MAX && bgmPlaying >= bgms.size())
            bgmPlaying = bgms.empty() ? SIZE_MAX : bgms.size() - 1;
        Compact();
    }

    bool SafeCopy(void* dst, const void* src, size_t n)
    {
        __try {
            memcpy(dst, src, n);
            return true;
        } __except (EXCEPTION_EXECUTE_HANDLER) {
            return false;
        }
    }
    bool IsScreenEffect(uintptr_t callback)
    {
        for (auto c : SCREEN_EFFECT_CALCS)
            if (c == callback)
                return true;
        return false;
    }
    bool InImage(uintptr_t p) { return p >= 0x400000 && p < 0x6e9000; }
    void CaptureRoots(std::vector<Root>& roots)
    {
        auto add = [&](RootKind kind, uintptr_t p, size_t size, uintptr_t callback) {
            if (!p || InImage(p) || !size || size > (8u << 20))
                return;
            Root r { kind, p, size, callback, {} };
            r.data.resize(size);
            if (SafeCopy(r.data.data(), (void*)p, size))
                roots.push_back(std::move(r));
        };
        add(RootKind::ReplayManager, Mem<uintptr_t>(REPLAY_MANAGER_PTR), REPLAY_MANAGER_SIZE, 0);
        add(RootKind::GuiImpl, (uintptr_t)ZUN_GUI->impl, GUI_IMPL_SIZE, 0);
        int quads = Mem<int32_t>(STAGE_ADDR + 8);
        if (quads > 0 && quads < 4096)
            add(RootKind::StageQuads, Mem<uintptr_t>(STAGE_ADDR), size_t(quads) * ANM_VM_SIZE, 0);
        for (ChainElem* e = &CHAIN->calcChain; e; e = e->next)
            if (IsScreenEffect((uintptr_t)e->callback))
                add(RootKind::ScreenEffect, (uintptr_t)e->arg, SCREEN_EFFECT_SIZE, (uintptr_t)e->callback);
    }
    bool RootAlive(const Root& r)
    {
        switch (r.kind) {
        case RootKind::ReplayManager:
            return Mem<uintptr_t>(REPLAY_MANAGER_PTR) == r.ptr;
        case RootKind::GuiImpl:
            return (uintptr_t)ZUN_GUI->impl == r.ptr;
        case RootKind::StageQuads:
            return Mem<uintptr_t>(STAGE_ADDR) == r.ptr && size_t(Mem<int32_t>(STAGE_ADDR + 8)) * ANM_VM_SIZE == r.size;
        case RootKind::ScreenEffect:
            for (ChainElem* e = &CHAIN->calcChain; e; e = e->next)
                if ((uintptr_t)e->arg == r.ptr && (uintptr_t)e->callback == r.callback)
                    return true;
            return false;
        }
        return false;
    }
    void Take()
    {
        if (snapshots.size() >= 2 && slabs.size() >= MAX_SLABS)
            Thin();
        if (slabs.size() >= MAX_SLABS)
            return;
        BuildLayout();
        Snapshot s;
        s.tick = Tick();
        s.chunks.resize(layout.size());
        const Snapshot* previous = snapshots.empty() ? nullptr : &snapshots.back();
        for (size_t i = 0; i < layout.size(); ++i) {
            auto p = (const uint8_t*)layout[i].addr;
            if (previous && !memcmp(ChunkData(previous->chunks[i]), p, layout[i].size))
                s.chunks[i] = previous->chunks[i];
            else
                s.chunks[i] = AddChunk(p, layout[i].size);
        }
        CaptureRoots(s.roots);
        s.module = { tracker_info.th06.misses, wasDead, deathHandled, deathBombs, hitTick,
            rateState, rateFailed, rateBombs, rateMisses, rateArmedAge, clearRetryFrames, rateArmed, rateLocked,
            THPauseMenu::singleton().el_bgm_changed };
        snapshots.push_back(std::move(s));
    }
    void Restore(const Snapshot& s)
    {
        // Keep the links of every static chain element: the chain itself stays live.
        struct Saved {
            uintptr_t addr;
            uint8_t bytes[sizeof(ChainElem)];
        };
        std::vector<Saved> keep;
        for (ChainElem* head : { &CHAIN->calcChain, &CHAIN->drawChain })
            for (ChainElem* e = head; e; e = e->next)
                if (InBlocks((uintptr_t)e)) {
                    Saved k {};
                    k.addr = (uintptr_t)e;
                    memcpy(k.bytes, e, sizeof(ChainElem));
                    keep.push_back(k);
                }
        // Check the heap objects against the live globals before overwriting them.
        std::vector<const Root*> alive;
        for (auto& r : s.roots)
            if (RootAlive(r))
                alive.push_back(&r);
        for (size_t i = 0; i < layout.size(); ++i)
            memcpy((void*)layout[i].addr, ChunkData(s.chunks[i]), layout[i].size);
        for (auto& k : keep)
            memcpy((void*)k.addr, k.bytes, sizeof(ChainElem));
        for (auto r : alive)
            SafeCopy((void*)r->ptr, r->data.data(), r->size);
        auto& m = s.module;
        tracker_info.th06.misses = m.trackerMisses;
        wasDead = m.wasDead;
        deathHandled = m.deathHandled;
        deathBombs = m.deathBombs;
        hitTick = m.hitTick;
        rateState = m.rateState;
        rateFailed = m.rateFailed;
        rateBombs = m.rateBombs;
        rateMisses = m.rateMisses;
        rateArmedAge = m.rateArmedAge;
        clearRetryFrames = m.clearRetryFrames;
        rateArmed = m.rateArmed;
        rateLocked = m.rateLocked;
        THPauseMenu::singleton().el_bgm_changed = m.elBgmChanged;
        // The HUD only redraws what it was told changed.
        SUPERVISOR->screenBorderForceRedrawFrames = 3;
        *(uint32_t*)&ZUN_GUI->flags = (*(uint32_t*)&ZUN_GUI->flags & ~0x3ffu) | 0x2aau;
    }
    const Snapshot* LatestAtOrBefore(uint32_t tick)
    {
        auto it = std::upper_bound(snapshots.begin(), snapshots.end(), tick, [](uint32_t t, const Snapshot& s) { return t < s.tick; });
        return it == snapshots.begin() ? nullptr : &*(it - 1);
    }
    uint32_t LastSnapshotTick() { return snapshots.empty() ? UINT32_MAX : snapshots.back().tick; }
    bool DueSnapshot()
    {
        auto last = LastSnapshotTick();
        return last == UINT32_MAX || (Tick() > last && Tick() - last >= INTERVAL);
    }
    // Snapshots are kept in replays, for seeking.
    bool Recordable()
    {
        return detourOk && Playback() && InGame() && !Paused();
    }

    using CalcFn = int(__fastcall*)(void*, void*);
    CalcFn originalCalc = nullptr;
    int RunCalc(void* chain)
    {
        return originalCalc(chain, nullptr);
    }
    // Run one more calc inside the current rendered frame: no GUI, no sound.
    int RunHidden(void* chain)
    {
        bool wasNested = nested;
        nested = true;
        int value = RunCalc(chain);
        nested = wasNested;
        ClearSe();
        return value;
    }
    // Restore the latest snapshot at or before tick and run the replay up to it
    // again without rendering or sound. Returns false when no snapshot covers it.
    bool Seek(void* chain, uint32_t tick)
    {
        auto s = LatestAtOrBefore(tick);
        // A seek before the first snapshot of the stage goes to that snapshot.
        if (!s && !snapshots.empty()) {
            s = &snapshots.front();
            tick = s->tick;
        }
        if (!s)
            return false;
        bool taken = takenOver;
        takenOver = false;
        Restore(*s);
        muted = true;
        for (int guard = 0; guard < 216000 && Tick() < tick && InGame() && !Paused(); ++guard)
            RunHidden(chain);
        muted = false;
        takenOver = taken;
        return Tick() == tick;
    }

    // A jump requested from the pause menu ("Back 5 seconds", "Retry from
    // takeover"), done at the start of the next calc.
    bool pending = false, pendingTakeover = false;
    uint32_t pendingTick = 0;
    void Request(uint32_t tick, bool takeover)
    {
        pending = true;
        pendingTick = tick;
        pendingTakeover = takeover;
    }
    // "5 s before the next miss": run the replay ahead without rendering until a
    // hit becomes a miss, then seek to 5 seconds before that hit. Misses less than
    // 5 seconds ahead are skipped, so the jump always moves forward.
    bool scanning = false, missFound = false;
    uint32_t missTick = 0, scanFrom = 0;
    int scanStage = 0;
    ULONGLONG noMissUntil = 0;
    void RequestNextMiss()
    {
        scanning = true;
        missFound = false;
        scanFrom = Tick();
        scanStage = GAME_MANAGER->currentStage;
    }
    void NoteMiss(uint32_t hit)
    {
        if (scanning && !missFound && (GAME_MANAGER->currentStage != scanStage || hit > scanFrom + SEEK_LEAD)) {
            missFound = true;
            missTick = hit;
        }
    }
    // The replay has no more recorded input for this stage.
    bool ReplayEnded()
    {
        auto rm = Mem<uint8_t*>(REPLAY_MANAGER_PTR);
        if (!rm || !*(int32_t*)(rm + 8))
            return false;
        auto cur = *(ReplayDataInput**)(rm + 0x48);
        int32_t frameId = *(int32_t*)rm;
        ReplayDataInput next {};
        if (!cur || !SafeCopy(&next, cur + 1, sizeof(next)))
            return false;
        return next.frameNum == 9999999 && frameId >= cur->frameNum;
    }
    void BeginTakeover()
    {
        DropAfter(Tick());
        snapshotNext = true;
    }
    void Scan(void* chain)
    {
        if (!Playback() || takenOver) {
            scanning = false;
            return;
        }
        // Between stages the next stage has to load first.
        if (!InGame() || Paused())
            return;
        bool noMore = false;
        muted = true;
        for (int guard = 0; !missFound; ++guard) {
            // Nothing left to find within an hour of frames.
            if (guard >= 216000) {
                noMore = true;
                break;
            }
            // A miss replay ends inside the deathbomb window of its last hit.
            if (ReplayEnded()) {
                if (wasDead && !deathHandled)
                    NoteMiss(hitTick);
                if (!missFound)
                    noMore = true;
                break;
            }
            if (!InGame() || Paused())
                break;
            if (DueSnapshot())
                Take();
            RunHidden(chain);
        }
        muted = false;
        if (missFound) {
            scanning = false;
            uint32_t target = missTick > SEEK_LEAD ? missTick - SEEK_LEAD : 0;
            Seek(chain, target);
            FixBgm();
        } else if (noMore) {
            scanning = false;
            noMissUntil = GetTickCount64() + 2500;
            if (GAME_MANAGER->currentStage == scanStage)
                Seek(chain, scanFrom);
            FixBgm();
        }
        // Otherwise the stage ended: keep looking in the next one.
    }
}

// ---- AutoMiss (thprac_practice_tools.h) ----
AutoMissList autoMiss;

// Decodes a T6RP file in place (the game's ValidateReplayData, without the checksum).
bool DecodeReplay(std::vector<uint8_t>& data)
{
    if (data.size() < sizeof(ReplayData) || memcmp(data.data(), "T6RP", 4))
        return false;
    uint8_t key = data[0xe];
    for (size_t i = 0xf; i < data.size(); ++i, key += 7)
        data[i] -= key;
    return true;
}
struct ReplaySummary {
    int difficulty, shot, firstStage;
    int8_t lives, bombs;
};
bool SummarizeReplay(const char* path, ReplaySummary& out)
{
    std::vector<uint8_t> data;
    if (!ReadWholeFile(path, data, 16u << 20) || !DecodeReplay(data))
        return false;
    out.difficulty = data[7];
    out.shot = data[6];
    for (int i = 0; i < 7; ++i) {
        uint32_t offset = *(uint32_t*)(data.data() + 0x34 + 4 * i);
        if (offset && offset + 0x10 <= data.size()) {
            out.firstStage = i;
            out.lives = int8_t(data[offset + 9]);
            out.bombs = int8_t(data[offset + 10]);
            return true;
        }
    }
    return false;
}
bool ReadAutoMiss(const char* path, AutoMissInfo& info)
{
    ReplaySummary summary {};
    if (!SummarizeReplay(path, summary))
        return false;
    THPracParam param {};
    std::string json;
    if (ReplayLoadParam(mb_to_utf16(path, 932).c_str(), json))
        param.ReadJson(json);
    info = { summary.firstStage + 1, param.mode ? param.section : 0, summary.difficulty, summary.shot, param.frame, {} };
    return true;
}
// Writes the replay being recorded the way SaveReplay does, from copies: the
// recording, the game RNG and the replay manager are left untouched, so the
// attempt continues unchanged.
bool WriteRecordingCopy(const char* path)
{
    auto rm = Mem<uint8_t*>(REPLAY_MANAGER_PTR);
    if (!rm || *(int32_t*)(rm + 8)) // must be recording
        return false;
    auto header = *(ReplayData**)(rm + 4);
    int stage = GAME_MANAGER->currentStage - 1;
    if (!header || stage < 0 || stage > 6 || !header->stageReplayData[stage])
        return false;
    auto cursor = *(ReplayDataInput**)(rm + 0x48);
    auto bookmarks = (ReplayDataInput**)(rm + 0x4c);
    int32_t frameId = *(int32_t*)rm;
    ReplayData copy;
    memcpy(&copy, header, sizeof(copy));
    std::vector<uint8_t> blocks[7];
    for (int i = 0; i < 7; ++i) {
        auto data = (uint8_t*)header->stageReplayData[i];
        if (!data)
            continue;
        if (i == stage) {
            // StopRecordingReplay: the last input ends at frameId, then the terminator.
            size_t size = (uint8_t*)(cursor + 1) - data;
            if (size < 0x10 || size > 0x69780)
                return false;
            blocks[i].assign(data, data + size);
            ReplayDataInput tail[2] = { { frameId, 0, 0 }, { 9999999, 0, 0 } };
            blocks[i].insert(blocks[i].end(), (uint8_t*)tail, (uint8_t*)tail + sizeof(tail));
            *(int32_t*)blocks[i].data() = (int32_t)GAME_MANAGER->score;
        } else {
            size_t size = (uint8_t*)bookmarks[i] - data;
            if (size > 0x69780)
                return false;
            blocks[i].assign(data, data + size);
        }
    }
    uint32_t offset = sizeof(ReplayData);
    for (int i = 0; i < 7; ++i) {
        copy.stageReplayData[i] = blocks[i].empty() ? nullptr : (StageReplayData*)(uintptr_t)offset;
        offset += uint32_t(blocks[i].size());
    }
    copy.score = (int32_t)GAME_MANAGER->guiScore;
    float slowDown = SUPERVISOR->unk1b8 != 0.0f ? (SUPERVISOR->unk1b4 / SUPERVISOR->unk1b8 - 0.5f) * 2.0f : 0.0f;
    slowDown = std::clamp(slowDown, 0.0f, 1.0f);
    copy.slowdownRate = (1.0f - slowDown) * 100.0f;
    copy.slowdownRate2 = copy.slowdownRate + 1.12f;
    copy.slowdownRate3 = copy.slowdownRate + 2.34f;
    memcpy(copy.name, "AutoMiss", 8);
    SYSTEMTIME now;
    GetLocalTime(&now);
    char date[16];
    sprintf_s(date, "%02d/%02d/%02d", now.wMonth, now.wDay, now.wYear % 100);
    memcpy(copy.date, date, sizeof(copy.date));
    // The file key comes from our own generator, not the game RNG.
    uint32_t seed = GetTickCount() * 2654435761u ^ uint32_t(frameId);
    auto next = [&]() { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; };
    copy.key = int8_t(next() % 128 + 64);
    copy.rngValue3 = int8_t(next() % 256);
    copy.rngValue1 = uint8_t(next() % 256);
    copy.rngValue2 = uint8_t(next() % 256);
    std::vector<uint8_t> out((uint8_t*)&copy, (uint8_t*)&copy + sizeof(copy));
    for (auto& b : blocks)
        out.insert(out.end(), b.begin(), b.end());
    uint32_t checksum = 0x3f000318;
    for (size_t i = 0xe; i < out.size(); ++i)
        checksum += out[i];
    *(uint32_t*)(out.data() + 8) = checksum;
    uint8_t key = out[0xe];
    for (size_t i = 0xf; i < out.size(); ++i, key += 7)
        out[i] += key;
    HANDLE f = CreateFileA(path, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE)
        return false;
    DWORD wrote = 0;
    bool ok = WriteFile(f, out.data(), DWORD(out.size()), &wrote, nullptr) && wrote == out.size();
    CloseHandle(f);
    if (!ok)
        DeleteFileA(path);
    return ok;
}
void AutoSaveReplayOnMiss() { SaveAutoMiss(WriteRecordingCopy, thPracParam.GetJson(), ReadAutoMiss); }
// Same steps as the native replay menu's stage confirm: replay flags and path,
// shot and difficulty, starting stage and resources, then the game starts.
bool LaunchAutoMiss(const AutoMissFile& file)
{
    ReplaySummary summary {};
    if (!SummarizeReplay(file.path.c_str(), summary) || file.path.size() >= sizeof(GAME_MANAGER->replayFile))
        return false;
    GAME_MANAGER->isInReplay = 1;
    SUPERVISOR->framerateMultiplier = 1.0f;
    strcpy_s((char*)GAME_MANAGER->replayFile, sizeof(GAME_MANAGER->replayFile), file.path.c_str());
    GAME_MANAGER->difficulty = summary.difficulty;
    GAME_MANAGER->character = uint8_t(summary.shot / 2);
    GAME_MANAGER->shotType = uint8_t(summary.shot % 2);
    GAME_MANAGER->livesRemaining = summary.lives;
    GAME_MANAGER->bombsRemaining = summary.bombs;
    GAME_MANAGER->currentStage = summary.firstStage;
    THGuiRep::singleton().LoadFile(file.path.c_str());
    SUPERVISOR->curState = SUPERVISOR_STATE_GAME;
    return true;
}

// ---- Hook entry points ----
bool Invincible() { return THOverlay::singleton().Invincible(); }

namespace ReplaySpeed {
    void Update();
}

// Stage start (GameManager added callback), before the stage BGM starts.
void OnStageInit()
{
    Rewind::Clear();
    stageBase = GAME_MANAGER->gameFrames;
    takenOver = false;
    pauseRequested = false;
    retryPending = false;
    Rewind::pending = false;
    wasDead = deathHandled = false;
    expectStageBgm = true;
    StartClearRate();
    ReplaySpeed::Update();
}

// GameManager_OnUpdate entry: once per pass of the calc chain, before the
// stage, player and enemies run.
void OnPass()
{
    if (GAME_MANAGER->demoMode)
        return;
    // Without the calc detour, the replay speed override follows the game passes.
    if (!detourOk)
        ReplaySpeed::Update();
    heldInput = Input();
    if (!InGame() || Paused())
        return;
    uint32_t tick = Tick();
    if (muted) {
        Input() &= ~BTN_MENU;
        PrevInput() &= ~BTN_MENU;
    }
    // A hit becomes a miss when the deathbomb window closes without a bomb.
    if (PLAYER->playerState == 2) {
        if (!wasDead) {
            wasDead = true;
            deathHandled = false;
            deathBombs = GAME_MANAGER->bombsUsed;
            hitTick = tick;
        } else if (!deathHandled && PLAYER->respawnTimer == 0) {
            deathHandled = true;
            if (GAME_MANAGER->bombsUsed == deathBombs) {
                Rewind::NoteMiss(hitTick);
                if (!muted && PracticeActive()) {
                    if (autoSaveReplay)
                        AutoSaveReplayOnMiss();
                    if (autoRetry)
                        RequestRetry();
                }
            }
        }
    } else
        wasDead = false;
    if (PracticeActive())
        ClearRateFrame();
}

// The respawn after a miss (th06_track_miss). Playing live from a replay, the
// last life would end the replay; keep one through the respawn and open the
// pause menu instead. Returns true when edx (the lives test) must be set to 1.
bool OnRespawnAfterMiss()
{
    if (!(Playback() && takenOver && GAME_MANAGER->livesRemaining <= 0))
        return false;
    GAME_MANAGER->livesRemaining = 1; // decremented right after
    if (!muted)
        pauseRequested = true;
    return true;
}

// Supervisor::PlayAudio. Returns false when the call must be dropped.
bool NoteBgm(const char* path)
{
    if (!(InGame() || expectStageBgm) || GAME_MANAGER->demoMode)
        return true;
    expectStageBgm = false;
    uint32_t tick = InGame() ? Tick() : 0;
    // Frames run again still note the BGM they would start, so a jump forward
    // (to the next miss) knows what plays there.
    if (Rewind::bgms.empty() || tick > Rewind::bgms.back().tick)
        Rewind::bgms.push_back({ tick, path ? path : "" });
    if (muted)
        return false;
    Rewind::bgmPlaying = Rewind::BgmAt(tick);
    return true;
}

void SetTakenOver(bool value) { takenOver = value; }
bool TakenOver() { return takenOver && Playback(); }

// Pause-menu actions.
void TakeOver()
{
    if (!Playback() || takenOver)
        return;
    takenOver = true;
    takeoverTick = Tick();
    Rewind::BeginTakeover();
}
void RetryFromTakeover()
{
    if (Playback() && takenOver)
        Rewind::Request(takeoverTick, true);
}
void SeekBack()
{
    if (Playback() && !takenOver)
        Rewind::Request(Tick() > SEEK_LEAD ? Tick() - SEEK_LEAD : 0, false);
}
void SeekNextMiss()
{
    if (Playback() && !takenOver)
        Rewind::RequestNextMiss();
}
void ExitReplay(DWORD stageMenu)
{
    *(int32_t*)stageMenu = 0;
    GAME_MANAGER->isInGameMenu = 0;
    SUPERVISOR->curState = SUPERVISOR_STATE_REPLAY_MENU;
}

// Auto retry: the pause menu's retry path (quit to the main menu with the
// restart flag), with the same "keep BGM" rule.
void DoRetry()
{
    auto& pause = THPauseMenu::singleton();
    DisableShakeScreenEffect();
    if (*(THOverlay::singleton().mElBgm) && !pause.el_bgm_changed)
        pause.el_bgm_signal = true;
    thRestartFlag = true;
    GAME_MANAGER->isInGameMenu = 0;
    SUPERVISOR->curState = SUPERVISOR_STATE_TITLE;
}

// Shot + Skip held while watching a replay: rewind it. Skip alone stays Skip.
bool RewindHeld()
{
    constexpr uint16_t keys = BTN_SHOOT | BTN_SKIP;
    return replayRewind && detourOk && Playback() && !takenOver && (heldInput & keys) == keys;
}

// Playing live from a replay keeps the replay flag, so OpenInputLagPatch and
// vpatch would slow the game down on Shift and speed it up on Ctrl. Meanwhile
// (and while Shot + Skip rewinds a replay) their replay speed keys move to S
// (slow) and Q (fast).
namespace ReplaySpeed {
    OilpReplayKeys oilp { OilpReplayKeys::Th06 };
    void Update()
    {
        bool replay = InGame() && Playback();
        bool moved = replay && (takenOver || RewindHeld());
        oilp.Update(moved);
        SetVpatchReplayKeys(moved);
    }
}

// Called for each rendered frame's calc (Chain::RunCalcChain).
int CalcFrame(void* chain)
{
    using namespace Rewind;
    if (!nested)
        ReplaySpeed::Update();
    if (nested || !InGame()) {
        int value = RunCalc(chain);
        // A search for the next miss continues through a stage transition, silently.
        if (!nested && scanning) {
            if (SUPERVISOR->curState == SUPERVISOR_STATE_GAME || SUPERVISOR->curState == 3)
                ClearSe();
            else
                scanning = false;
        }
        return value;
    }
    if (retryPending) {
        retryPending = false;
        if (PracticeActive() && !Paused()) {
            DoRetry();
            return RunCalc(chain);
        }
    }
    if (pauseRequested && !Paused()) {
        pauseRequested = false;
        GAME_MANAGER->isInGameMenu = 1;
        SUPERVISOR->screenBorderForceRedrawFrames = 3;
    }
    if (pending && !Paused()) {
        pending = false;
        if (Seek(chain, pendingTick)) {
            if (pendingTakeover) {
                takenOver = true;
                pauseRequested = false;
                BeginTakeover();
            }
        }
        FixBgm();
    }
    if (scanning)
        Scan(chain);
    if (snapshotNext && Recordable()) {
        snapshotNext = false;
        if (LastSnapshotTick() != Tick())
            Take();
    }
    // 4x once held for 2 seconds.
    holdFrames = RewindHeld() ? holdFrames + 1 : 0;
    int step = !holdFrames ? 0 : holdFrames > HOLD_FAST ? 4 : 1;
    auto oldest = snapshots.empty() ? nullptr : &snapshots.front();
    if (!step || !Recordable() || !oldest || scanning) {
        if (reversing) {
            reversing = atOldest = false;
            FixBgm();
        }
        if (Recordable() && DueSnapshot())
            Take();
        return RunCalc(chain);
    }
    reversing = true;
    // Reach the frame before the one to show, then run this calc normally (muted)
    // so the shown frame is exactly the one the replay had.
    uint32_t now = Tick();
    uint32_t shown = now > oldest->tick + step ? now - step : oldest->tick + 1;
    atOldest = shown == oldest->tick + 1;
    Seek(chain, shown - 1);
    muted = true;
    int value = RunCalc(chain);
    ClearSe();
    muted = false;
    return value;
}
int __fastcall CalcDetour(void* chain, void*)
{
    return CalcFrame(chain);
}

// Replaces the first instructions of Chain::RunCalcChain with a jump to
// CalcDetour, which calls the original through a trampoline.
bool InstallCalcDetour()
{
    if (detourOk)
        return true;
    static const uint8_t expected[] = { 0x55, 0x8b, 0xec, 0x83, 0xec, 0x14 };
    auto target = (uint8_t*)RUN_CALC_CHAIN_ADDR;
    if (memcmp(target, expected, sizeof(expected)))
        return false; // Patched by something else: keep the game as it is.
    auto trampoline = (uint8_t*)VirtualAlloc(nullptr, 16, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!trampoline)
        return false;
    memcpy(trampoline, expected, sizeof(expected));
    trampoline[6] = 0xe9;
    *(int32_t*)(trampoline + 7) = int32_t(RUN_CALC_CHAIN_ADDR + sizeof(expected) - uintptr_t(trampoline + 11));
    FlushInstructionCache(GetCurrentProcess(), trampoline, 16);
    Rewind::originalCalc = (Rewind::CalcFn)trampoline;
    DWORD protect;
    if (!VirtualProtect(target, sizeof(expected), PAGE_EXECUTE_READWRITE, &protect))
        return false;
    target[0] = 0xe9;
    *(int32_t*)(target + 1) = int32_t(uintptr_t(&CalcDetour) - (RUN_CALC_CHAIN_ADDR + 5));
    target[5] = 0x90;
    VirtualProtect(target, sizeof(expected), protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(expected));
    detourOk = true;
    return true;
}

// Replay list (MainMenu::ReplayHandling, file list state): the focus button
// opens the AutoMiss list. Returns -1 to run the native handler, otherwise the
// value ReplayHandling returns (1 starts the game).
int OnReplayMenu(MainMenu* menu)
{
    if (menu->gameState != STATE_REPLAY_ANIM || menu->stateTimer < 40) {
        autoMiss.Close();
        return -1;
    }
    uint16_t input = Input(), previous = PrevInput();
    bool repeat = Mem<uint16_t>(INPUT_EIGHTH_ADDR) != 0;
    auto pressed = [&](uint16_t mask) { return (input & mask) && (!(previous & mask) || repeat); };
    auto edge = [&](uint16_t mask) { return (input & mask) && !(previous & mask); };
    AutoMissList::Keys keys { pressed(BTN_UP), pressed(BTN_DOWN), edge(BTN_LEFT), edge(BTN_RIGHT), edge(BTN_FOCUS), edge(BTN_BOMB | BTN_MENU), edge(BTN_SHOOT | BTN_ENTER) };
    switch (autoMiss.Input(keys, ReadAutoMiss, LaunchAutoMiss)) {
    case AutoMissList::Result::Native:
        return -1;
    case AutoMissList::Result::Launched:
        return 1;
    default:
        return 0;
    }
}

// ---- Overlay ----

// Session clears, session attempts, total clears, total attempts.
bool TrackerClearRate(uint32_t rate[4]) { return PracticeActive() && clearRates.Get(rate); }
std::string SectionLabel(const AutoMissInfo& e)
{
    char buf[160];
    if (e.section >= 10000)
        snprintf(buf, sizeof(buf), "%s #%d", S(TH_STAGE_PORTION), e.section % 100);
    else if (auto port = Port::Find(e.section))
        return S(port->label);
    else if (e.section > 0 && e.section < int(std::size(th_sections_str[0][0]))) {
        auto name = th_sections_str[Gui::LocaleGet()][std::clamp(e.difficulty, 0, 3)][e.section];
        return name ? name : "";
    } else
        snprintf(buf, sizeof(buf), "%s (%s %d)", S(TH06NC_AUTOMISS_FROM_START), S(TH_FRAME), e.frame);
    return buf;
}
const char* ShotName(int shot) { return S(SHOTNAMES[std::clamp(shot, 0, 3)]); }
void DrawOverlays()
{
    if (InGame()) {
        // Notices above the tracker (the same layout as the Classic module).
        NoticeState state { Playback() && Rewind::scanning, Rewind::reversing, Rewind::atOldest, TakenOver(), Rewind::noMissUntil };
        DrawNotices(state, { 424.0f, 296.0f }, { 630.0f, 440.0f });
    }
    if (SUPERVISOR->curState == SUPERVISOR_STATE_TITLE && MAIN_MENU->gameState == STATE_REPLAY_ANIM)
        autoMiss.Draw(SectionLabel, ShotName, "Lunatic (ReimuA)");
    else
        autoMiss.Close();
}
}
