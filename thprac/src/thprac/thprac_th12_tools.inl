// Practice tools for UFO (th12 1.00b), ported from the EoSD module
// (thprac_th06_tools.inl): retry on miss / on section clear, per-section clear
// rates, replay takeover, replay seeking ("Back 5 seconds", "5 s before next
// miss", rewinding a replay), AutoMiss replay saving and the AutoMiss list on
// the replay screen.
// Included by thprac_th12.cpp inside namespace THPrac::TH12, after the GUI classes.
//
// th12 keeps its game objects on the heap (managers, enemies, the update chain,
// the replay recording), so replay seeking cannot copy a few static blocks the way
// EoSD does. Allocations made by the game code go to an arena of our own
// instead of the CRT heap: a snapshot is then the arena pages (tracked with
// write watching) plus the static game data.
namespace Tools {
using namespace ::THPrac::PracticeTools; // thprac_practice_tools.h

// ---- Game addresses (1.00b) ----
template <class T> T& Mem(uintptr_t addr) { return *(T*)addr; }
constexpr uintptr_t GLOBALS_SCORE = 0x4b0c44, GLOBALS_LIVES = 0x4b0c98, GLOBALS_DIFFICULTY = 0x4b0ca8,
                    GLOBALS_CHAPTER = 0x4b0cb8, GLOBALS_FLAGS = 0x4b0ce0;
constexpr uintptr_t ENEMY_MANAGER_PTR = 0x4b43dc, GAME_THREAD_PTR = 0x4b44e8, PAUSE_MENU_PTR = 0x4b4510,
                    PLAYER_PTR = 0x4b4514, REPLAY_MANAGER_PTR = 0x4b4518, MAIN_MENU_PTR = 0x4b4530,
                    ANM_MANAGER_PTR = 0x4ce8cc;
constexpr uintptr_t GAMEMODE_CURRENT = 0x4cee3c, GAMEMODE_NEXT = 0x4cee40;
constexpr uintptr_t INPUT_ADDR = 0x4d48b8; // g_Inputs[0], InputState (0x148 bytes)
constexpr size_t INPUT_SIZE = 0x148;
constexpr uintptr_t SE_QUEUE_ADDR = 0x4cf4e8 + 0x20, SE_COUNTS_ADDR = 0x4cf4e8 + 0x50;
constexpr uintptr_t RUN_ALL_ON_TICK_ADDR = 0x4624c0;
constexpr uintptr_t PLAY_STAGE_BGM_ADDR = 0x430150, CREATE_PLAYBACK_ADDR = 0x43b6f0;

constexpr uint32_t BTN_SHOOT = 1, BTN_BOMB = 2, BTN_FOCUS = 8, BTN_UP = 0x10, BTN_DOWN = 0x20, BTN_LEFT = 0x40,
                   BTN_RIGHT = 0x80, BTN_MENU = 0x100, BTN_SKIP = 0x200, BTN_ENTER = 0x80000;
constexpr uint32_t SEEK_LEAD = 300; // 5 seconds

uint8_t* GameThread() { return Mem<uint8_t*>(GAME_THREAD_PTR); }
uint8_t* PauseMenu() { return Mem<uint8_t*>(PAUSE_MENU_PTR); }
uint8_t* ReplayManagerPtr() { return Mem<uint8_t*>(REPLAY_MANAGER_PTR); }
uint32_t& Input(size_t offset) { return Mem<uint32_t>(INPUT_ADDR + offset); }
int32_t& Lives() { return Mem<int32_t>(GLOBALS_LIVES); }
bool Demo() { return (Mem<uint32_t>(GLOBALS_FLAGS) & 0x20) != 0; }

bool InGame()
{
    return Mem<int32_t>(GAMEMODE_CURRENT) == 7 && Mem<int32_t>(GAMEMODE_NEXT) == 7 && GameThread() && !Demo();
}
bool Playback()
{
    auto gt = GameThread();
    auto rm = ReplayManagerPtr();
    return gt && rm && *(int32_t*)(gt + 0x74) != 0 && *(int32_t*)(rm + 0x10) == 1 && !Demo();
}
bool Paused()
{
    auto gt = GameThread();
    auto pm = PauseMenu();
    return (gt && (*(uint32_t*)(gt + 0x60) & 0x70)) || (pm && *(int32_t*)(pm + 4) != 0);
}
bool PracticeActive() { return thPracParam.mode == 1 && InGame() && !Playback(); }
int PlayerState()
{
    auto p = Mem<uint8_t*>(PLAYER_PTR);
    return p ? *(int32_t*)(p + 0xa28) : -1;
}

bool detourOk = false;             // RunAllOnTick detour installed
bool nested = false;               // extra ticks run inside one rendered frame
bool muted = false;                // ticks run again: no SE, no BGM changes, no side effects
uint32_t heldInput = 0;            // hardware input of the last read, before masking
bool takenOver = false;            // playing live from a replay
uint32_t takeoverTick = 0;
bool pauseRequested = false, retryPending = false;
bool ourPauseMenu = false;         // the pause menu that is open is ours
bool replayEndHit = false;         // a replay ran out of input while muted
uint32_t tickCount = 0;            // gameplay ticks since the stage started

uint32_t Tick() { return tickCount; }

// ---- Arena: the game's own heap objects ----
namespace Arena {
    constexpr size_t RESERVE = 256u << 20;
    constexpr uint32_t HEAP_START = 0x1000, HDR = 16, MIN_BLOCK = 32;
    constexpr int NBINS = 128 + 80, BITMAP_WORDS = (NBINS + 31) / 32;
    // Allocations whose caller is game code go to the arena, except for the
    // file, sound, font and window code (buffers and D3D/DirectSound objects
    // that must stay alive whatever the game state is).
    constexpr uintptr_t GAME_CODE_BEGIN = 0x401000, GAME_CODE_END = 0x46c6b0;
    constexpr uintptr_t EXCLUDED[][2] = {
        { 0x44b5b0, 0x44d0d0 }, // Pbg archives, files, LZSS
        { 0x44d280, 0x451d70 }, // fonts, window and D3D device
        { 0x452fc0, 0x454b80 }, // SoundManager
        { 0x465610, 0x466ea0 }, // CSound
    };
    // WinMain's "new AnmManager" lies in the window range above, but the
    // animation manager holds game state (every VM) and must be in the arena.
    constexpr uintptr_t NEW_ANM_MANAGER_RET = 0x44f76c;
    // Allocator state, at the start of the arena so that snapshots include it.
    struct State {
        uint32_t top;      // end of the last block
        uint32_t lastSize; // size of the block that ends at top
        uint32_t used;
        uint32_t bitmap[BITMAP_WORDS];
        uint32_t bins[NBINS];
    };
    // Block header. In use: next holds the requested size.
    struct Block {
        uint32_t size; // bytes including the header; bit 0: in use
        uint32_t prevSize;
        uint32_t next, prev;
    };

    uint8_t* base = nullptr;
    uint32_t committed = 0;
    bool ok = false;
    bool overflow = false; // a game allocation did not fit: snapshots are incomplete
    uint32_t peak = 0;
    CRITICAL_SECTION cs;

    struct Lock {
        Lock() { EnterCriticalSection(&cs); }
        ~Lock() { LeaveCriticalSection(&cs); }
    };
    State& S() { return *(State*)base; }
    Block* B(uint32_t off) { return (Block*)(base + off); }
    bool Contains(const void* p) { return base && uintptr_t(p) - uintptr_t(base) < RESERVE; }
    bool GameCaller(uintptr_t ret)
    {
        if (ret < GAME_CODE_BEGIN || ret >= GAME_CODE_END)
            return false;
        if (ret == NEW_ANM_MANAGER_RET)
            return true;
        for (auto& r : EXCLUDED)
            if (ret >= r[0] && ret < r[1])
                return false;
        return true;
    }

    int BinOf(uint32_t size)
    {
        if (size < 2048)
            return int(size >> 4);
        unsigned long hi;
        _BitScanReverse(&hi, size);
        return std::min(NBINS - 1, 128 + (int(hi) - 11) * 4 + int((size >> (hi - 2)) & 3));
    }
    void Link(uint32_t off)
    {
        Block* b = B(off);
        int bin = BinOf(b->size & ~1u);
        b->prev = 0;
        b->next = S().bins[bin];
        if (b->next)
            B(b->next)->prev = off;
        S().bins[bin] = off;
        S().bitmap[bin >> 5] |= 1u << (bin & 31);
    }
    void Unlink(uint32_t off)
    {
        Block* b = B(off);
        int bin = BinOf(b->size & ~1u);
        if (b->prev)
            B(b->prev)->next = b->next;
        else
            S().bins[bin] = b->next;
        if (b->next)
            B(b->next)->prev = b->prev;
        if (!S().bins[bin])
            S().bitmap[bin >> 5] &= ~(1u << (bin & 31));
    }
    int NextBin(int bin)
    {
        for (int w = bin >> 5; w < BITMAP_WORDS; ++w) {
            uint32_t m = S().bitmap[w];
            if (w == (bin >> 5))
                m &= ~0u << (bin & 31);
            if (m) {
                unsigned long i;
                _BitScanForward(&i, m);
                return w * 32 + int(i);
            }
        }
        return -1;
    }
    bool Commit(uint32_t end)
    {
        if (end <= committed)
            return true;
        uint32_t want = (end + 0xffff) & ~0xffffu;
        if (want > RESERVE || !VirtualAlloc(base + committed, want - committed, MEM_COMMIT, PAGE_READWRITE))
            return false;
        committed = want;
        return true;
    }
    // The block after [off, off + size) learns its new neighbour's size.
    void SetNextPrev(uint32_t off, uint32_t size)
    {
        if (off + size < S().top)
            B(off + size)->prevSize = size;
        else
            S().lastSize = size;
    }
    uint32_t BlockSize(size_t n) { return std::max<uint32_t>(MIN_BLOCK, (uint32_t(n) + HDR + 15) & ~15u); }
    void* Alloc(size_t n)
    {
        if (n >= RESERVE / 2)
            return nullptr;
        uint32_t need = BlockSize(n);
        int bin = BinOf(need);
        uint32_t off = 0;
        for (uint32_t o = S().bins[bin]; o; o = B(o)->next)
            if (B(o)->size >= need) {
                off = o;
                break;
            }
        if (!off && bin + 1 < NBINS) {
            int nb = NextBin(bin + 1);
            if (nb >= 0)
                off = S().bins[nb];
        }
        if (off) {
            Unlink(off);
            uint32_t size = B(off)->size;
            if (size - need >= MIN_BLOCK) {
                uint32_t rest = off + need;
                B(rest)->size = size - need;
                B(rest)->prevSize = need;
                SetNextPrev(rest, size - need);
                Link(rest);
                size = need;
            }
            B(off)->size = size | 1;
        } else {
            off = S().top;
            if (!Commit(off + need))
                return nullptr;
            B(off)->size = need | 1;
            B(off)->prevSize = S().lastSize;
            S().top = off + need;
            S().lastSize = need;
            peak = std::max(peak, S().top);
        }
        B(off)->next = uint32_t(n);
        B(off)->prev = 0;
        S().used += B(off)->size & ~1u;
        return base + off + HDR;
    }
    void Free(void* p)
    {
        uint32_t off = uint32_t((uint8_t*)p - base) - HDR;
        uint32_t size = B(off)->size & ~1u;
        S().used -= size;
        uint32_t next = off + size;
        if (next < S().top && !(B(next)->size & 1)) {
            Unlink(next);
            size += B(next)->size;
        }
        uint32_t prevSize = B(off)->prevSize;
        if (prevSize && !(B(off - prevSize)->size & 1)) {
            off -= prevSize;
            Unlink(off);
            size += B(off)->size;
        }
        if (off + size >= S().top) {
            S().top = off;
            S().lastSize = B(off)->prevSize;
            return;
        }
        B(off)->size = size;
        SetNextPrev(off, size);
        Link(off);
    }
    size_t Size(void* p) { return B(uint32_t((uint8_t*)p - base) - HDR)->next; }
    void* Realloc(void* p, size_t n)
    {
        uint32_t off = uint32_t((uint8_t*)p - base) - HDR;
        uint32_t size = B(off)->size & ~1u;
        if (n < RESERVE / 2 && BlockSize(n) <= size) {
            B(off)->next = uint32_t(n);
            return p;
        }
        void* q = Alloc(n);
        if (!q)
            return nullptr;
        memcpy(q, p, std::min<size_t>(B(off)->next, n));
        Free(p);
        return q;
    }

    using MallocFn = void*(__cdecl*)(size_t);
    using FreeFn = void(__cdecl*)(void*);
    using ReallocFn = void*(__cdecl*)(void*, size_t);
    using MsizeFn = size_t(__cdecl*)(void*);
    MallocFn origMalloc = nullptr, origNew = nullptr;
    FreeFn origFree = nullptr;
    ReallocFn origRealloc = nullptr;
    MsizeFn origMsize = nullptr;

    void* ArenaAlloc(size_t n)
    {
        if (!ok)
            return nullptr;
        Lock lock;
        void* p = Alloc(n ? n : 1);
        if (!p)
            overflow = true;
        return p;
    }
    void* __cdecl HookMalloc(size_t n)
    {
        if (GameCaller((uintptr_t)_ReturnAddress()))
            if (void* p = ArenaAlloc(n))
                return p;
        return origMalloc(n);
    }
    void* __cdecl HookNew(size_t n)
    {
        if (GameCaller((uintptr_t)_ReturnAddress()))
            if (void* p = ArenaAlloc(n))
                return p;
        return origNew(n);
    }
    void __cdecl HookFree(void* p)
    {
        if (Contains(p)) {
            Lock lock;
            Free(p);
            return;
        }
        origFree(p);
    }
    void* __cdecl HookRealloc(void* p, size_t n)
    {
        if (Contains(p)) {
            Lock lock;
            if (!n) {
                Free(p);
                return nullptr;
            }
            void* q = Realloc(p, n);
            if (!q)
                overflow = true;
            return q;
        }
        if (!p && GameCaller((uintptr_t)_ReturnAddress()))
            if (void* q = ArenaAlloc(n))
                return q;
        return origRealloc(p, n);
    }
    size_t __cdecl HookMsize(void* p)
    {
        if (Contains(p)) {
            Lock lock;
            return Size(p);
        }
        return origMsize(p);
    }

    // Replaces the first instructions of a CRT function with a jump to the
    // hook; returns a trampoline that runs the original.
    void* Detour(uintptr_t target, const uint8_t* expected, size_t len, void* hook, uint8_t*& exec)
    {
        if (memcmp((void*)target, expected, len))
            return nullptr;
        uint8_t* tramp = exec;
        exec += 16;
        memcpy(tramp, expected, len);
        tramp[len] = 0xe9;
        *(int32_t*)(tramp + len + 1) = int32_t(target + len - uintptr_t(tramp + len + 5));
        DWORD protect;
        VirtualProtect((void*)target, len, PAGE_EXECUTE_READWRITE, &protect);
        auto t = (uint8_t*)target;
        t[0] = 0xe9;
        *(int32_t*)(t + 1) = int32_t(uintptr_t(hook) - (target + 5));
        for (size_t i = 5; i < len; ++i)
            t[i] = 0x90;
        VirtualProtect((void*)target, len, protect, &protect);
        return tramp;
    }
    // Before the game starts: every game object after this point is in the arena.
    void Install()
    {
        static const uint8_t MALLOC[] = { 0x8b, 0xff, 0x55, 0x8b, 0xec };
        static const uint8_t NEW[] = { 0x8b, 0xff, 0x55, 0x8b, 0xec };
        static const uint8_t FREE[] = { 0x6a, 0x0c, 0x68, 0xf8, 0xa9, 0x4a, 0x00 };
        static const uint8_t REALLOC[] = { 0x6a, 0x10, 0x68, 0x18, 0xb0, 0x4a, 0x00 };
        static const uint8_t MSIZE[] = { 0x6a, 0x10, 0x68, 0xf8, 0xad, 0x4a, 0x00 };
        struct Target {
            uintptr_t addr;
            const uint8_t* bytes;
            size_t len;
        } targets[] = { { 0x46d04a, MALLOC, 5 }, { 0x46c9ea, NEW, 5 }, { 0x46c941, FREE, 7 }, { 0x48b606, REALLOC, 7 }, { 0x4778ff, MSIZE, 7 } };
        for (auto& t : targets)
            if (memcmp((void*)t.addr, t.bytes, t.len))
                return; // Not 1.00b, or patched by something else.
        base = (uint8_t*)VirtualAlloc(nullptr, RESERVE, MEM_RESERVE | MEM_WRITE_WATCH, PAGE_READWRITE);
        if (!base)
            return;
        if (!Commit(HEAP_START)) {
            VirtualFree(base, 0, MEM_RELEASE);
            base = nullptr;
            return;
        }
        S().top = HEAP_START;
        InitializeCriticalSection(&cs);
        auto exec = (uint8_t*)VirtualAlloc(nullptr, 0x1000, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
        if (!exec)
            return;
        ok = true;
        origMalloc = (MallocFn)Detour(0x46d04a, MALLOC, 5, (void*)&HookMalloc, exec);
        origNew = (MallocFn)Detour(0x46c9ea, NEW, 5, (void*)&HookNew, exec);
        origFree = (FreeFn)Detour(0x46c941, FREE, 7, (void*)&HookFree, exec);
        origRealloc = (ReallocFn)Detour(0x48b606, REALLOC, 7, (void*)&HookRealloc, exec);
        origMsize = (MsizeFn)Detour(0x4778ff, MSIZE, 7, (void*)&HookMsize, exec);
        FlushInstructionCache(GetCurrentProcess(), nullptr, 0);
    }
}

// ---- Pause-menu options, saved in %APPDATA%\thprac\th12-options.txt ----
bool autoRetry = false, retryOnClear = false, autoSaveReplay = false, replayRewind = true;
const BoolOption<> OPTIONS[] = {
    { "retry_on_hit", &autoRetry },
    { "retry_on_clear", &retryOnClear },
    { "save_replay_on_miss", &autoSaveReplay },
    { "replay_rewind", &replayRewind },
};
void LoadOptions() { PracticeTools::LoadOptions(L"th12-options.txt", OPTIONS); }
void SaveOptions() { PracticeTools::SaveOptions(L"th12-options.txt", OPTIONS); }

// ---- Per-section no-miss/no-bomb clear rate ----
ClearRates clearRates { L"th12-clears.txt" };
enum class RateState { Off, Waiting, Running, Done };
// A boss attack is identified by its boss and the interrupts (life/timer
// thresholds and the subroutines they call) armed on it.
constexpr size_t INTERRUPTS_OFFSET = 0x270c, INTERRUPTS_SIZE = 8 * 0x10;
struct Armed {
    uintptr_t boss = 0;
    uint8_t interrupts[INTERRUPTS_SIZE] {};
    bool operator==(const Armed& o) const { return boss == o.boss && !memcmp(interrupts, o.interrupts, sizeof(interrupts)); }
    bool Any() const
    {
        if (!boss)
            return false;
        for (size_t i = 0; i < INTERRUPTS_SIZE; i += 0x10)
            if (*(int32_t*)(interrupts + i) >= 0 || *(int32_t*)(interrupts + i + 4) >= 0)
                return true;
        return false;
    }
};
// Stage portions end when the stage chapter changes or a boss arrives; the
// chapter is read once the warp has settled.
constexpr uint32_t CHAPTER_LOCK_TICK = 200;
RateState rateState = RateState::Off;
bool rateBoss = false, rateFailed = false;
int rateArmedAge = 0, clearRetryFrames = 0, rateChapter = -1;
uint32_t rateBombs = 0, rateMisses = 0;
Armed rateArmed {}, rateLocked {};

// ---- Miss tracking ----
bool wasHit = false;
uint32_t hitTick = 0;

void ResetClearAttempt()
{
    rateBombs = tracker_info.th12.bombs;
    rateMisses = tracker_info.th12.misses;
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
    sprintf_s(key, "st%d-sec%d-ph%d-d%d-shot%d", thPracParam.stage + 1, thPracParam.section, thPracParam.phase,
        thPracParam.stage == 6 ? 4 : std::clamp(Mem<int32_t>(GLOBALS_DIFFICULTY), 0, 3),
        Mem<int32_t>(CHARA) * 2 + Mem<int32_t>(SUBSHOT));
    rateArmed = {};
    rateArmedAge = 0;
    rateChapter = -1;
    ResetClearAttempt();
    rateBoss = thPracParam.section < 10000;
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
Armed CurrentArmed()
{
    Armed a {};
    auto em = Mem<uint8_t*>(ENEMY_MANAGER_PTR);
    auto boss = em ? *(uint8_t**)(em + 0x1c) : nullptr;
    if (boss) {
        a.boss = (uintptr_t)boss;
        memcpy(a.interrupts, boss + INTERRUPTS_OFFSET, INTERRUPTS_SIZE);
    }
    return a;
}
// Once per gameplay tick, before it runs.
void ClearRateFrame()
{
    // Retry-on-clear waits a moment so the end of the section stays visible.
    if (clearRetryFrames > 0 && --clearRetryFrames == 0 && !muted)
        RequestRetry();
    if (rateState != RateState::Waiting && rateState != RateState::Running)
        return;
    // A hit fails the attempt: it becomes a miss or costs a bomb.
    if (tracker_info.th12.bombs != rateBombs || tracker_info.th12.misses != rateMisses || PlayerState() == 4 || PlayerState() == 2 || Invincible())
        rateFailed = true;
    auto now = CurrentArmed();
    bool ended = false;
    if (!rateBoss) {
        if (now.boss)
            ended = true;
        else if (rateChapter < 0) {
            if (Tick() >= CHAPTER_LOCK_TICK)
                rateChapter = Mem<int32_t>(GLOBALS_CHAPTER);
        } else
            ended = Mem<int32_t>(GLOBALS_CHAPTER) != rateChapter;
    } else if (rateState == RateState::Waiting) {
        // Skip lead-in attacks that practice recipes end immediately.
        if (now.Any() && now == rateArmed) {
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
        ended = !(now == rateLocked); // A fired interrupt or a defeated boss ends the attack.
    if (ended && rateState == RateState::Running) {
        rateState = RateState::Done;
        if (!rateFailed)
            clearRates.Count(true);
        if (retryOnClear)
            clearRetryFrames = 30;
    }
}

// ---- Replay snapshots ----
// While a replay stage runs, snapshots are taken every INTERVAL ticks: the
// static game data (STATIC_BLOCKS) and the arena pages written since the
// previous snapshot. Restoring a snapshot and running the ticks after it again
// without rendering, with the replay's input, reaches any earlier tick of the
// stage: for seeking, and for rewinding while Shot + Skip is held.
//
// Rewinding (hold Shot + Skip) only works while watching a replay, never in live play
// or while playing live from a replay: no input of live play is ever recorded,
// so there is nothing to run again. A taken-over game can only go back by
// leaving live play (Back 5 seconds, Retry from takeover).
namespace Rewind {
    constexpr uint32_t INTERVAL = 30;
    constexpr size_t PAGE = 0x1000, CHUNK = 256, PER_PAGE = PAGE / CHUNK, SLAB_CHUNKS = 4096;
    constexpr size_t MAX_SLABS = 320; // 320 MiB of page data in this 32-bit process
    constexpr uint32_t ZERO = UINT32_MAX;
    // Game data only: the CRT, file, D3D, sound, window and supervisor data stay live.
    constexpr uintptr_t STATIC_BLOCKS[][2] = {
        { 0x4ae594, 0x4b0cf8 }, { 0x4b0e6c, 0x4b0ec8 }, { 0x4b2ed0, 0x4b3510 }, { 0x4b43b8, 0x4b4538 },
        { 0x4ce55c, 0x4ce570 }, { 0x4ce8a0, 0x4ce8e8 }, { 0x4d48b8, 0x4d4c90 }, { 0x4d4da0, 0x4d4ea8 },
        { 0x4d4f30, 0x4d52d0 },
    };
    struct PageVer {
        uint32_t snap;
        uint32_t chunk[PER_PAGE];
    };
    struct Module {
        uint32_t tick;
        TH12Info tracker;
        bool wasHit;
        uint32_t hitTick;
        RateState rateState;
        bool rateFailed;
        uint32_t rateBombs, rateMisses;
        int rateArmedAge, clearRetryFrames, rateChapter;
        Armed rateArmed, rateLocked;
    };
    struct Snapshot {
        uint32_t id, tick;
        std::vector<uint8_t> statics;
        Module module;
    };

    std::vector<std::unique_ptr<uint8_t[]>> slabs;
    size_t used = 0;
    std::vector<std::vector<PageVer>> hist; // per arena page, by snapshot id
    std::vector<uint32_t> changed;          // pages with versions after the first snapshot
    std::vector<uint8_t> inChanged;
    std::vector<Snapshot> snapshots;
    uint32_t nextId = 1, firstId = 0;
    uint32_t baseId = 0;   // arena memory = snapshot baseId + the pages written since
    bool fullScan = false; // baseId was dropped: compare every page at the next snapshot
    std::vector<void*> watch;
    std::vector<uint8_t> mark;
    bool usable = false;   // the game objects of this run are in the arena

    bool snapshotNext = false; // take a snapshot at the next tick (takeover start)
    bool reversing = false;    // the last rendered frame came from a rewind
    constexpr uint32_t HOLD_FAST = 120;
    uint32_t holdFrames = 0;   // frames Shot + Skip has been held
    bool atOldest = false;

    bool Usable() { return usable && Arena::ok && !Arena::overflow && detourOk; }

    // BGM started during this stage, in tick order. Seeking to before one of
    // them switches the music back to the one playing at that point.
    struct Bgm {
        uint32_t tick;
        int mode, track;
    };
    std::vector<Bgm> bgms;
    size_t bgmPlaying = SIZE_MAX;
    bool fixingBgm = false;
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
        fixingBgm = true;
        ((int(__stdcall*)(int, int))PLAY_STAGE_BGM_ADDR)(bgms[i].mode, bgms[i].track);
        fixingBgm = false;
    }
    // Drop the sound effects queued by a tick run again; stop commands stay so
    // that looping sounds still end.
    void ClearSe()
    {
        auto queue = (int32_t*)SE_QUEUE_ADDR;
        auto counts = (int32_t*)SE_COUNTS_ADDR;
        int n = 0;
        while (n < 12 && queue[n] >= 0)
            ++n;
        int kept = 0;
        for (int i = 0; i < n; ++i)
            if (counts[i] < 0) {
                queue[kept] = queue[i];
                counts[kept++] = -1;
            }
        for (int i = kept; i < n; ++i) {
            queue[i] = -1;
            counts[i] = 0;
        }
    }

    uint8_t* ChunkData(uint32_t id) { return slabs[id / SLAB_CHUNKS].get() + size_t(id % SLAB_CHUNKS) * CHUNK; }
    uint32_t AddChunk(const uint8_t* p)
    {
        if (used / SLAB_CHUNKS >= slabs.size())
            slabs.push_back(std::make_unique<uint8_t[]>(SLAB_CHUNKS * CHUNK));
        auto id = uint32_t(used++);
        memcpy(ChunkData(id), p, CHUNK);
        return id;
    }
    bool IsZero(const uint8_t* p)
    {
        auto w = (const uint32_t*)p;
        for (size_t i = 0; i < CHUNK / 4; ++i)
            if (w[i])
                return false;
        return true;
    }
    bool ChunkEquals(uint32_t id, const uint8_t* p) { return id == ZERO ? IsZero(p) : !memcmp(ChunkData(id), p, CHUNK); }

    const PageVer* VersionAt(uint32_t page, uint32_t id)
    {
        if (page >= hist.size())
            return nullptr;
        auto& h = hist[page];
        auto it = std::upper_bound(h.begin(), h.end(), id, [](uint32_t v, const PageVer& p) { return v < p.snap; });
        return it == h.begin() ? nullptr : &*(it - 1);
    }
    void Grow()
    {
        size_t pages = Arena::committed / PAGE;
        if (hist.size() < pages) {
            hist.resize(pages);
            inChanged.resize(pages);
            mark.resize(pages);
        }
    }
    // Pages written since the last call, as page numbers.
    bool Dirty(std::vector<uint32_t>& out)
    {
        Grow();
        if (watch.size() < hist.size())
            watch.resize(hist.size());
        ULONG_PTR count = watch.size();
        ULONG granularity = 0;
        if (GetWriteWatch(WRITE_WATCH_FLAG_RESET, Arena::base, Arena::committed, watch.data(), &count, &granularity))
            return false;
        for (ULONG_PTR i = 0; i < count; ++i)
            out.push_back(uint32_t((uintptr_t(watch[i]) - uintptr_t(Arena::base)) / PAGE));
        return true;
    }
    void AddChangedBetween(std::vector<uint32_t>& out, uint32_t lo, uint32_t hi)
    {
        if (lo >= hi)
            return;
        for (auto p : changed) {
            auto& h = hist[p];
            auto it = std::upper_bound(h.begin(), h.end(), lo, [](uint32_t v, const PageVer& v2) { return v < v2.snap; });
            if (it != h.end() && it->snap <= hi)
                out.push_back(p);
        }
    }
    // Unique page numbers, in place.
    void Unique(std::vector<uint32_t>& pages)
    {
        size_t n = 0;
        for (auto p : pages)
            if (p < mark.size() && !mark[p]) {
                mark[p] = 1;
                pages[n++] = p;
            }
        pages.resize(n);
        for (auto p : pages)
            mark[p] = 0;
    }

    void StorePage(uint32_t page, uint32_t id, uint32_t prevId)
    {
        const uint8_t* mem = Arena::base + size_t(page) * PAGE;
        const PageVer* prev = prevId ? VersionAt(page, prevId) : nullptr;
        PageVer v {};
        v.snap = id;
        bool same = true;
        for (size_t c = 0; c < PER_PAGE; ++c) {
            uint32_t was = prev ? prev->chunk[c] : ZERO;
            const uint8_t* src = mem + c * CHUNK;
            if (ChunkEquals(was, src))
                v.chunk[c] = was;
            else {
                v.chunk[c] = IsZero(src) ? ZERO : AddChunk(src);
                same = false;
            }
        }
        if (same)
            return;
        hist[page].push_back(v);
        if (id != firstId && !inChanged[page]) {
            inChanged[page] = 1;
            changed.push_back(page);
        }
    }

    // Snapshots dropped from the middle leave versions no snapshot reads any
    // more; copy the chunks still in use into fresh slabs.
    void Compact(bool force = false)
    {
        std::vector<uint32_t> remap(used, UINT32_MAX);
        size_t referenced = 0;
        for (auto& h : hist)
            for (auto& v : h)
                for (auto c : v.chunk)
                    if (c != ZERO && remap[c] == UINT32_MAX) {
                        remap[c] = 0;
                        ++referenced;
                    }
        if (!force && (used < SLAB_CHUNKS || referenced * 2 > used))
            return;
        auto old = std::move(slabs);
        slabs.clear();
        used = 0;
        std::fill(remap.begin(), remap.end(), UINT32_MAX);
        for (auto& h : hist)
            for (auto& v : h)
                for (auto& c : v.chunk) {
                    if (c == ZERO)
                        continue;
                    if (remap[c] == UINT32_MAX)
                        remap[c] = AddChunk(old[c / SLAB_CHUNKS].get() + size_t(c % SLAB_CHUNKS) * CHUNK);
                    c = remap[c];
                }
    }
    // Keep only the versions some snapshot still reads.
    void CollectVersions()
    {
        for (auto& h : hist) {
            if (h.size() < 2)
                continue;
            std::vector<uint8_t> need(h.size());
            size_t j = 0;
            for (auto& s : snapshots) {
                while (j + 1 < h.size() && h[j + 1].snap <= s.id)
                    ++j;
                if (h[j].snap <= s.id)
                    need[j] = 1;
            }
            size_t n = 0;
            for (size_t i = 0; i < h.size(); ++i)
                if (need[i])
                    h[n++] = h[i];
            h.resize(n);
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
            if (i == 0 || i >= dense || i % 2 == 0 || snapshots[i].id == baseId)
                kept.push_back(std::move(snapshots[i]));
        snapshots = std::move(kept);
        CollectVersions();
        Compact(true);
    }
    void Clear()
    {
        snapshots.clear();
        slabs.clear();
        used = 0;
        hist.clear();
        changed.clear();
        inChanged.clear();
        mark.clear();
        baseId = firstId = 0;
        fullScan = false;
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
        if (snapshots.empty()) {
            auto keepBgms = std::move(bgms);
            Clear();
            bgms = std::move(keepBgms);
            return;
        }
        uint32_t last = snapshots.back().id;
        for (auto& h : hist)
            while (!h.empty() && h.back().snap > last)
                h.pop_back();
        if (baseId > last)
            fullScan = true;
        Compact();
    }

    void CaptureModule(Module& m)
    {
        m = { tickCount, tracker_info.th12, wasHit, hitTick, rateState, rateFailed, rateBombs, rateMisses,
            rateArmedAge, clearRetryFrames, rateChapter, rateArmed, rateLocked };
    }
    void RestoreModule(const Module& m)
    {
        tickCount = m.tick;
        tracker_info.th12 = m.tracker;
        wasHit = m.wasHit;
        hitTick = m.hitTick;
        rateState = m.rateState;
        rateFailed = m.rateFailed;
        rateBombs = m.rateBombs;
        rateMisses = m.rateMisses;
        rateArmedAge = m.rateArmedAge;
        clearRetryFrames = m.clearRetryFrames;
        rateChapter = m.rateChapter;
        rateArmed = m.rateArmed;
        rateLocked = m.rateLocked;
    }
    size_t StaticSize()
    {
        size_t n = 0;
        for (auto& b : STATIC_BLOCKS)
            n += b[1] - b[0];
        return n;
    }

    void Take()
    {
        if (!Usable())
            return;
        if (snapshots.size() >= 2 && slabs.size() >= MAX_SLABS)
            Thin();
        if (slabs.size() >= MAX_SLABS)
            return;
        Arena::Lock lock;
        Snapshot s;
        s.id = nextId++;
        s.tick = Tick();
        std::vector<uint32_t> pages;
        uint32_t prevId = snapshots.empty() ? 0 : snapshots.back().id;
        if (snapshots.empty() || fullScan) {
            if (snapshots.empty())
                firstId = s.id;
            std::vector<uint32_t> ignored;
            Dirty(ignored);
            for (uint32_t p = 0; p < hist.size(); ++p)
                pages.push_back(p);
            fullScan = false;
        } else {
            if (!Dirty(pages)) {
                usable = false;
                return;
            }
            AddChangedBetween(pages, baseId, prevId);
            Unique(pages);
        }
        for (auto p : pages)
            StorePage(p, s.id, prevId);
        baseId = s.id;
        s.statics.resize(StaticSize());
        size_t at = 0;
        for (auto& b : STATIC_BLOCKS) {
            memcpy(s.statics.data() + at, (void*)b[0], b[1] - b[0]);
            at += b[1] - b[0];
        }
        CaptureModule(s.module);
        snapshots.push_back(std::move(s));
    }
    void Restore(const Snapshot& s)
    {
        Arena::Lock lock;
        std::vector<uint32_t> pages;
        if (!Dirty(pages)) {
            usable = false;
            return;
        }
        if (fullScan) {
            // The memory was relative to a dropped snapshot: write every page.
            pages.clear();
            for (uint32_t p = 0; p < hist.size(); ++p)
                pages.push_back(p);
            fullScan = false;
        } else {
            AddChangedBetween(pages, std::min(baseId, s.id), std::max(baseId, s.id));
            Unique(pages);
        }
        for (auto p : pages) {
            uint8_t* mem = Arena::base + size_t(p) * PAGE;
            auto v = VersionAt(p, s.id);
            for (size_t c = 0; c < PER_PAGE; ++c) {
                uint32_t id = v ? v->chunk[c] : ZERO;
                if (id == ZERO)
                    memset(mem + c * CHUNK, 0, CHUNK);
                else
                    memcpy(mem + c * CHUNK, ChunkData(id), CHUNK);
            }
        }
        std::vector<uint32_t> ignored;
        Dirty(ignored);
        baseId = s.id;
        size_t at = 0;
        for (auto& b : STATIC_BLOCKS) {
            memcpy((void*)b[0], s.statics.data() + at, b[1] - b[0]);
            at += b[1] - b[0];
        }
        RestoreModule(s.module);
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
        return Usable() && Playback() && InGame() && !Paused();
    }

    using CalcFn = int(__cdecl*)(void*);
    CalcFn callOriginal = nullptr;
    int RunCalc(void* registry) { return callOriginal(registry); }
    // Run one more tick inside the current rendered frame: no GUI, no sound.
    int RunHidden(void* registry)
    {
        bool wasNested = nested;
        nested = true;
        int value = RunCalc(registry);
        nested = wasNested;
        ClearSe();
        return value;
    }
    // Restore the latest snapshot at or before tick and run the replay up to it
    // again without rendering or sound. Returns false when no snapshot covers it.
    bool Seek(void* registry, uint32_t tick)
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
            RunHidden(registry);
        muted = false;
        takenOver = taken;
        return Tick() == tick;
    }

    // A jump requested from the pause menu ("Back 5 seconds", "Retry from
    // takeover"), done at the start of the next tick.
    bool pending = false, pendingTakeover = false;
    uint32_t pendingTick = 0;
    void Request(uint32_t tick, bool takeover)
    {
        pending = true;
        pendingTick = tick;
        pendingTakeover = takeover;
    }
    // "5 s before the next miss": run the replay ahead without rendering until a
    // miss, then seek to 5 seconds before its hit. Misses less than 5 seconds
    // ahead are skipped, so the jump always moves forward.
    bool scanning = false, missFound = false;
    uint32_t missTick = 0, scanFrom = 0;
    int scanStage = 0;
    ULONGLONG noMissUntil = 0;
    int Stage() { return Mem<int32_t>(STAGE_NUM); }
    void RequestNextMiss()
    {
        scanning = true;
        missFound = false;
        scanFrom = Tick();
        scanStage = Stage();
    }
    void NoteMiss(uint32_t hit)
    {
        if (scanning && !missFound && (Stage() != scanStage || hit > scanFrom + SEEK_LEAD)) {
            missFound = true;
            missTick = hit;
        }
    }
    void BeginTakeover()
    {
        DropAfter(Tick());
        snapshotNext = true;
    }
    void Scan(void* registry)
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
        replayEndHit = false;
        for (int guard = 0; !missFound; ++guard) {
            // Nothing left to find within an hour of ticks.
            if (guard >= 216000) {
                noMore = true;
                break;
            }
            // A miss replay ends inside the deathbomb window of its last hit.
            if (replayEndHit) {
                if (wasHit)
                    NoteMiss(hitTick);
                if (!missFound)
                    noMore = true;
                break;
            }
            if (!InGame() || Paused())
                break;
            if (DueSnapshot())
                Take();
            RunHidden(registry);
        }
        muted = false;
        replayEndHit = false;
        if (missFound) {
            scanning = false;
            uint32_t target = missTick > SEEK_LEAD ? missTick - SEEK_LEAD : 0;
            Seek(registry, target);
            FixBgm();
        } else if (noMore) {
            scanning = false;
            noMissUntil = GetTickCount64() + 2500;
            if (Stage() == scanStage)
                Seek(registry, scanFrom);
            FixBgm();
        }
        // Otherwise the stage ended: keep looking in the next one.
    }
}

// ---- Replay files ----
void EncryptBuffer(uint8_t* buffer, uint32_t size, uint8_t key, uint8_t step, int blockSize, uint32_t limit)
{
    int remainder = int(size) % blockSize;
    remainder = remainder < blockSize / 4 ? remainder : 0;
    uint32_t copySize = int(limit) <= int(size) ? limit : size;
    std::vector<uint8_t> copy(buffer, buffer + copySize);
    size -= (size & 1) + remainder;
    uint8_t* destination = buffer;
    uint8_t* block = copy.data();
    while (int(size) > 0 && int(limit) > 0) {
        if (int(size) < blockSize)
            blockSize = int(size);
        block += blockSize;
        uint8_t* source = block - 1;
        for (int count = (blockSize + 1) / 2; count > 0; --count, source -= 2) {
            *destination++ = *source ^ key;
            key += step;
        }
        source = block - 2;
        for (int count = blockSize / 2; count > 0; --count, source -= 2) {
            *destination++ = *source ^ key;
            key += step;
        }
        size -= blockSize;
        limit -= blockSize;
    }
}
void DecryptBuffer(uint8_t* buffer, uint32_t size, uint8_t key, uint8_t step, int blockSize, uint32_t limit)
{
    int remainder = int(size) % blockSize;
    remainder = remainder < blockSize / 4 ? remainder : 0;
    uint32_t copySize = int(limit) <= int(size) ? limit : size;
    std::vector<uint8_t> copy(buffer, buffer + copySize);
    size -= (size & 1) + remainder;
    const uint8_t* source = copy.data();
    uint8_t* block = buffer;
    while (int(size) > 0 && int(limit) > 0) {
        if (int(size) < blockSize)
            blockSize = int(size);
        block += blockSize;
        uint8_t* destination = block - 1;
        for (int count = (blockSize + 1) / 2; count > 0; --count, destination -= 2) {
            *destination = *source++ ^ key;
            key += step;
        }
        destination = block - 2;
        for (int count = blockSize / 2; count > 0; --count, destination -= 2) {
            *destination = *source++ ^ key;
            key += step;
        }
        size -= blockSize;
        limit -= blockSize;
    }
}
// The game's LZSS (13-bit offsets, 4-bit lengths, 8 KiB window).
bool LzssDecompress(const uint8_t* src, size_t n, uint8_t* dst, size_t dn)
{
    std::vector<uint8_t> window(0x2000);
    size_t in = 0, out = 0, pos = 1;
    uint8_t mask = 0x80;
    int rack = 0;
    auto bit = [&]() {
        if (mask == 0x80)
            rack = in < n ? src[in++] : 0;
        bool b = (rack & mask) != 0;
        mask >>= 1;
        if (!mask)
            mask = 0x80;
        return b;
    };
    auto bits = [&](int count) {
        uint32_t v = 0;
        while (count--)
            v = v << 1 | (bit() ? 1 : 0);
        return v;
    };
    for (;;) {
        if (bit()) {
            uint8_t c = uint8_t(bits(8));
            if (out >= dn)
                return false;
            dst[out++] = c;
            window[pos] = c;
            pos = (pos + 1) & 0x1fff;
        } else {
            uint32_t offset = bits(13);
            if (!offset)
                break;
            uint32_t length = bits(4) + 3;
            if (length > dn - out)
                return false;
            for (uint32_t i = 0; i < length; ++i) {
                uint8_t c = window[(offset + i) & 0x1fff];
                dst[out++] = c;
                window[pos] = c;
                pos = (pos + 1) & 0x1fff;
            }
        }
    }
    return out == dn;
}
// An LZSS stream of literals only, which the game's decoder reads as is.
std::vector<uint8_t> LzssStore(const std::vector<uint8_t>& data)
{
    std::vector<uint8_t> out;
    out.reserve(data.size() * 9 / 8 + 4);
    uint8_t rack = 0, mask = 0x80;
    auto put = [&](bool b) {
        if (b)
            rack |= mask;
        mask >>= 1;
        if (!mask) {
            out.push_back(rack);
            rack = 0;
            mask = 0x80;
        }
    };
    for (uint8_t c : data) {
        put(true);
        for (uint8_t b = 0x80; b; b >>= 1)
            put((c & b) != 0);
    }
    for (int i = 0; i < 14; ++i) // flag 0, offset 0: end
        put(false);
    if (mask != 0x80)
        out.push_back(rack);
    return out;
}
constexpr uint32_t REPLAY_MAGIC = 0x72323174; // "t12r"
constexpr size_t FILE_HEADER_SIZE = 0x24, USER_HEADER_SIZE = 0x70, STAGE_HEADER_SIZE = 0xa0;
struct ReplaySummary {
    int difficulty, shot, firstStage;
};
bool SummarizeReplay(const char* path, ReplaySummary& out)
{
    std::vector<uint8_t> file;
    if (!ReadWholeFile(path, file, 16u << 20) || file.size() < FILE_HEADER_SIZE)
        return false;
    if (*(uint32_t*)file.data() != REPLAY_MAGIC || *(uint16_t*)(file.data() + 4) != 4)
        return false;
    uint32_t packed = *(uint32_t*)(file.data() + 0x1c), decoded = *(uint32_t*)(file.data() + 0x20);
    if (packed > file.size() - FILE_HEADER_SIZE || decoded < USER_HEADER_SIZE + STAGE_HEADER_SIZE || decoded > (16u << 20))
        return false;
    std::vector<uint8_t> data(file.begin() + FILE_HEADER_SIZE, file.begin() + FILE_HEADER_SIZE + packed);
    DecryptBuffer(data.data(), packed, 0x5e, 0xe1, 0x800, packed);
    DecryptBuffer(data.data(), packed, 0x7d, 0x3a, 0x40, packed);
    std::vector<uint8_t> user(decoded);
    if (!LzssDecompress(data.data(), data.size(), user.data(), user.size()))
        return false;
    out.shot = *(int32_t*)(user.data() + 0x5c) * 2 + *(int32_t*)(user.data() + 0x60);
    out.difficulty = *(int32_t*)(user.data() + 0x64);
    out.firstStage = *(uint16_t*)(user.data() + USER_HEADER_SIZE);
    return out.firstStage >= 1 && out.firstStage <= 7;
}

// ---- AutoMiss (thprac_practice_tools.h) ----
constexpr char AUTOMISS_SUBDIR[] = "thprac_automiss"; // relative to replay/
constexpr int AUTOMISS_SLOT = 99; // MainMenu::replays slot outside the 75 the menu lists
AutoMissList autoMiss;

bool ReadAutoMiss(const char* path, AutoMissInfo& info)
{
    ReplaySummary summary {};
    if (!SummarizeReplay(path, summary))
        return false;
    THPracParam param {};
    std::string json;
    if (ReplayLoadParam(mb_to_utf16(path, 932).c_str(), json))
        param.ReadJson(json);
    info = { summary.firstStage, param.mode ? param.section : 0, summary.difficulty, summary.shot, 0, {} };
    return true;
}
// Writes the replay being recorded the way ReplayManager::Save does, from
// copies: the recording and the replay manager are left untouched, so the
// attempt continues unchanged.
bool WriteRecordingCopy(const char* path)
{
    auto rm = ReplayManagerPtr();
    if (!rm || *(int32_t*)(rm + 0x10) != 0) // must be recording
        return false;
    auto fileHeader = *(uint8_t**)(rm + 0x18);
    auto userHeader = *(uint8_t**)(rm + 0x1c);
    int current = *(int32_t*)(rm + 0x1d8);
    if (!fileHeader || !userHeader || current < 0 || current > 7 || !*(uint8_t**)(rm + 0x20 + 4 * current))
        return false;
    std::vector<uint8_t> decoded(userHeader, userHeader + USER_HEADER_SIZE);
    int stageCount = 0;
    for (int stage = 0; stage < 8; ++stage) {
        auto header = *(uint8_t**)(rm + 0x20 + 4 * stage);
        if (!header)
            continue;
        ++stageCount;
        std::vector<uint8_t> frames, fps;
        int guard = 0;
        for (auto node = *(uint8_t**)(rm + 0x40 + 0xc * stage + 4); node && guard < 100000; node = *(uint8_t**)(node + 4), ++guard) {
            auto block = *(uint8_t**)node;
            if (!block)
                continue;
            auto frameEnd = *(uint8_t**)(block + 0x1518);
            auto fpsEnd = *(uint8_t**)(block + 0x18a0);
            if (frameEnd < block || frameEnd > block + 900 * 6 || fpsEnd < block + 0x151c || fpsEnd > block + 0x151c + 900)
                return false;
            frames.insert(frames.end(), block, frameEnd);
            fps.insert(fps.end(), block + 0x151c, fpsEnd);
        }
        if (stage == current) {
            // Save(): the end marker is the last frame.
            static const uint8_t END[6] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff };
            frames.insert(frames.end(), END, END + 6);
        }
        size_t at = decoded.size();
        decoded.insert(decoded.end(), header, header + STAGE_HEADER_SIZE);
        *(int32_t*)(decoded.data() + at + 4) = int32_t(frames.size() / 6);
        *(int32_t*)(decoded.data() + at + 8) = int32_t(frames.size() + fps.size());
        decoded.insert(decoded.end(), frames.begin(), frames.end());
        decoded.insert(decoded.end(), fps.begin(), fps.end());
    }
    auto user = decoded.data();
    memcpy(user, "AutoMiss", 8);
    __time64_t now = _time64(nullptr);
    *(__time64_t*)(user + 0xc) = now;
    *(int32_t*)(user + 0x14) = Mem<int32_t>(GLOBALS_SCORE);
    *(float*)(user + 0x54) = 0.0f;
    *(int32_t*)(user + 0x58) = stageCount;
    *(int32_t*)(user + 0x68) = current;
    auto packed = LzssStore(decoded);
    uint32_t packedSize = uint32_t(packed.size());
    EncryptBuffer(packed.data(), packedSize, 0x7d, 0x3a, 0x40, packedSize);
    EncryptBuffer(packed.data(), packedSize, 0x5e, 0xe1, 0x800, packedSize);
    std::vector<uint8_t> out(fileHeader, fileHeader + FILE_HEADER_SIZE);
    *(int32_t*)(out.data() + 0xc) = int32_t(packedSize + FILE_HEADER_SIZE);
    *(int32_t*)(out.data() + 0x1c) = int32_t(packedSize);
    *(int32_t*)(out.data() + 0x20) = int32_t(decoded.size());
    out.insert(out.end(), packed.begin(), packed.end());
    // The information chunk replay viewers read.
    char text[512];
    tm date {};
    _localtime64_s(&date, &now);
    static const char* const CHARAS[] = { "ReimuA", "ReimuB", "MarisaA", "MarisaB", "SanaeA", "SanaeB" };
    static const char* const RANKS[] = { "Easy", "Normal", "Hard", "Lunatic", "Extra" };
    int chara = std::clamp(*(int32_t*)(user + 0x5c) * 2 + *(int32_t*)(user + 0x60), 0, 5);
    int len = sprintf_s(text, "Version 1.00b\r\nName AutoMiss\r\nDate %.2d/%.2d/%.2d %.2d:%.2d\r\nChara %s\r\nRank %s\r\nStage %d\r\nScore %d\r\nSlow Rate 0.00\r\n",
        date.tm_year % 100, date.tm_mon + 1, date.tm_mday, date.tm_hour, date.tm_min, CHARAS[chara],
        RANKS[std::clamp(*(int32_t*)(user + 0x64), 0, 4)], current, Mem<int32_t>(GLOBALS_SCORE));
    std::vector<uint8_t> chunk(0xc + len + 1);
    *(uint32_t*)chunk.data() = 0x52455355; // "USER"
    memcpy(chunk.data() + 0xc, text, len);
    chunk.resize((chunk.size() + 3) & ~size_t(3));
    *(uint32_t*)(chunk.data() + 4) = uint32_t(chunk.size());
    out.insert(out.end(), chunk.begin(), chunk.end());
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
// MainMenu::ChangeAnimationStatus.
void ChangeAnimationStatus(uint8_t* menu, int status)
{
    *(int32_t*)(menu + 0x24) = status;
    auto& control = *(uint32_t*)(menu + 0x2c4);
    if (!(control & 1)) {
        *(int32_t*)(menu + 0x2b4) = -999999;
        *(float**)(menu + 0x2c0) = (float*)0x4b2ed0;
        control |= 1;
    }
    *(float*)(menu + 0x2bc) = 0.0f;
    *(int32_t*)(menu + 0x2b8) = 0;
    *(int32_t*)(menu + 0x2b4) = -1;
}
// Same steps as the replay menu's stage confirm: the replay goes into a spare
// slot and the menu starts it from its first stage.
bool LaunchAutoMiss(uint8_t* menu, const AutoMissFile& file)
{
    ReplaySummary summary {};
    if (!SummarizeReplay(file.path.c_str(), summary))
        return false;
    std::string name = std::string(AUTOMISS_SUBDIR) + "/" + file.name;
    if (name.size() >= 0x100)
        return false;
    auto rm = ((uint8_t * (__stdcall*)(const char*)) CREATE_PLAYBACK_ADDR)(name.c_str());
    if (!rm || !*(uint8_t**)(rm + 0xa8 + 0x24 * summary.firstStage + 0x10))
        return false;
    auto replays = (uint8_t**)(menu + 0x5a80);
    replays[AUTOMISS_SLOT] = rm;
    *(int32_t*)(menu + 0x5a78) = AUTOMISS_SLOT;
    *(int32_t*)(menu + 0x5a7c) = summary.firstStage - 1;
    *(uint32_t*)(menu + 0x5c18) |= 4;
    THGuiRep::singleton().LoadFile(file.path.c_str());
    ChangeAnimationStatus(menu, 3);
    return true;
}

// ---- Hook entry points ----
bool Invincible() { return THOverlay::singleton().Invincible(); }

namespace ReplaySpeed {
    void Update();
}

// Stage start (ItemManager::ClearItems, from GameThread::Tick).
void OnStageInit()
{
    Rewind::Clear();
    tickCount = 0;
    takenOver = false;
    pauseRequested = false;
    retryPending = false;
    Rewind::pending = false;
    wasHit = false;
    // Seeking needs the game objects of this run in the arena (thprac
    // loaded before the game started).
    Rewind::usable = Arena::Contains(Mem<void*>(PLAYER_PTR)) && Arena::Contains(GameThread()) && Arena::Contains(Mem<void*>(ANM_MANAGER_PTR));
    StartClearRate();
    ReplaySpeed::Update();
}

// GameThread::OnTick entry: once per tick, before the replay manager, the
// player and the enemies run.
void OnPass()
{
    if (!InGame())
        return;
    auto gt = GameThread();
    if (*(uint32_t*)(gt + 0x60) & 0x70)
        return; // paused: no gameplay this tick
    // A new game thread's first tick: the stage is set up inside it (OnStageInit),
    // and until then everything here still describes the previous attempt (whose
    // boss is gone, which would count as a clear).
    if (*(int32_t*)(gt + 0x14) == 0)
        return;
    uint32_t tick = ++tickCount;
    // The player was hit; the respawn after the deathbomb window is the miss.
    int state = PlayerState();
    if (state == 4) {
        if (!wasHit) {
            wasHit = true;
            hitTick = tick;
        }
    } else if (state != 2)
        wasHit = false;
    if (PracticeActive())
        ClearRateFrame();
}

// Player::Respawn: a hit became a miss. Playing live from a replay, the last
// life would end the replay; keep one and open the pause menu instead.
void OnRespawn()
{
    uint32_t hit = wasHit ? hitTick : (Tick() > 8 ? Tick() - 8 : 0);
    wasHit = false;
    Rewind::NoteMiss(hit);
    if (!muted && PracticeActive()) {
        if (autoSaveReplay)
            AutoSaveReplayOnMiss();
        if (autoRetry)
            RequestRetry();
    }
    if (Playback() && takenOver && Lives() <= 0) {
        Lives() = 1; // decremented right after
        if (!muted)
            pauseRequested = true;
    }
}

// Supervisor::PlayStageBgm. Returns false when the call must be dropped.
bool NoteBgm(int mode, int track)
{
    if (Rewind::fixingBgm || !GameThread() || Demo())
        return true;
    uint32_t tick = Tick();
    // Ticks run again still note the BGM they would start, so a jump forward
    // (to the next miss) knows what plays there.
    if (Rewind::bgms.empty() || tick > Rewind::bgms.back().tick)
        Rewind::bgms.push_back({ tick, mode, track });
    if (muted)
        return false;
    Rewind::bgmPlaying = Rewind::BgmAt(tick);
    return true;
}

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

// Auto retry: the pause menu's restart (a new game thread for the same stage).
void DoRetry()
{
    Mem<int32_t>(GAMEMODE_NEXT) = 10;
}

// Shot + Skip held while watching a replay: rewind it. Skip alone stays Skip.
bool RewindHeld()
{
    constexpr uint32_t keys = BTN_SHOOT | BTN_SKIP;
    return replayRewind && Rewind::Usable() && Playback() && !takenOver && (heldInput & keys) == keys;
}

// Playing live from a replay keeps the replay flag, so OpenInputLagPatch would
// slow the game down on Shift and speed it up on Ctrl. Meanwhile (and while
// Shot + Skip rewinds a replay) its replay speed keys move to S (slow) and Q
// (fast).
namespace ReplaySpeed {
    OilpReplayKeys oilp { OilpReplayKeys::Th12 };
    void Update()
    {
        bool replay = InGame() && Playback();
        oilp.Update(replay && (takenOver || RewindHeld()));
    }
}

// ReadHardwareInput, before the new state is stored: bits is what was read.
void OnRawInput(uint32_t& bits)
{
    heldInput = bits;
    if (muted) {
        bits = 0;
        return;
    }
    // While Shot + Skip rewinds a replay, the game must not also fast-forward it.
    if (InGame() && !Paused() && RewindHeld())
        bits &= ~(BTN_SKIP | BTN_SHOOT);
}
// ReadHardwareInput, after pressed/released are worked out.
void OnInputUpdated()
{
    if (pauseRequested && !muted && InGame() && !Paused()) {
        Input(0) |= BTN_MENU;
        Input(0xc) |= BTN_MENU;
    }
}

// Called for each rendered frame's tick (UpdateFuncRegistry::RunAllOnTick).
int CalcFrame(void* registry)
{
    using namespace Rewind;
    if (!nested)
        ReplaySpeed::Update();
    if (nested || !InGame()) {
        int value = RunCalc(registry);
        // A search for the next miss continues through a stage transition, silently.
        if (!nested && scanning) {
            int next = Mem<int32_t>(GAMEMODE_NEXT), current = Mem<int32_t>(GAMEMODE_CURRENT);
            if ((next == 7 || next == 12) && (current == 7 || current == 12))
                ClearSe();
            else
                scanning = false;
        }
        return value;
    }
    if (pauseRequested && Paused())
        pauseRequested = false;
    if (retryPending) {
        retryPending = false;
        if (PracticeActive() && !Paused()) {
            DoRetry();
            return RunCalc(registry);
        }
    }
    if (pending && !Paused()) {
        pending = false;
        if (Seek(registry, pendingTick)) {
            if (pendingTakeover) {
                takenOver = true;
                pauseRequested = false;
                BeginTakeover();
            }
        }
        FixBgm();
    }
    if (scanning)
        Scan(registry);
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
        return RunCalc(registry);
    }
    reversing = true;
    // Reach the tick before the one to show, then run this tick normally (muted)
    // so the shown frame is exactly the one the replay had.
    uint32_t now = Tick();
    uint32_t shown = now > oldest->tick + step ? now - step : oldest->tick + 1;
    atOldest = shown == oldest->tick + 1;
    Seek(registry, shown - 1);
    muted = true;
    int value = RunCalc(registry);
    ClearSe();
    muted = false;
    return value;
}
int __cdecl CalcDetour(void* registry) { return CalcFrame(registry); }

// Replaces the first instructions of UpdateFuncRegistry::RunAllOnTick (this in
// ebx) with a jump to an entry thunk that calls CalcDetour; the original runs
// through a trampoline.
bool InstallCalcDetour()
{
    if (detourOk)
        return true;
    static const uint8_t expected[] = { 0x83, 0xec, 0x08, 0xf7, 0x05, 0x78, 0xee, 0x4c, 0x00, 0x00, 0x80, 0x00, 0x00 };
    auto target = (uint8_t*)RUN_ALL_ON_TICK_ADDR;
    if (memcmp(target, expected, sizeof(expected)))
        return false; // Patched by something else: keep the game as it is.
    auto code = (uint8_t*)VirtualAlloc(nullptr, 0x100, MEM_COMMIT | MEM_RESERVE, PAGE_EXECUTE_READWRITE);
    if (!code)
        return false;
    auto rel = [](uint8_t* at, uintptr_t to) { *(int32_t*)at = int32_t(to - (uintptr_t(at) + 4)); };
    // Trampoline: the original prologue, then back into the function.
    uint8_t* tramp = code;
    memcpy(tramp, expected, sizeof(expected));
    tramp[13] = 0xe9;
    rel(tramp + 14, RUN_ALL_ON_TICK_ADDR + sizeof(expected));
    // int __cdecl CallOriginal(void* registry)
    uint8_t* call = code + 0x20;
    static const uint8_t callCode[] = { 0x53, 0x56, 0x57, 0x55, 0x8b, 0x5c, 0x24, 0x14, 0xe8, 0, 0, 0, 0, 0x5d, 0x5f, 0x5e, 0x5b, 0xc3 };
    memcpy(call, callCode, sizeof(callCode));
    rel(call + 9, uintptr_t(tramp));
    // Entry from the game: registry in ebx; every register but eax is kept.
    uint8_t* entry = code + 0x40;
    static const uint8_t entryCode[] = { 0x51, 0x52, 0x56, 0x57, 0x55, 0x53, 0xe8, 0, 0, 0, 0, 0x83, 0xc4, 0x04, 0x5d, 0x5f, 0x5e, 0x5a, 0x59, 0xc3 };
    memcpy(entry, entryCode, sizeof(entryCode));
    rel(entry + 7, uintptr_t(&CalcDetour));
    FlushInstructionCache(GetCurrentProcess(), code, 0x100);
    Rewind::callOriginal = (Rewind::CalcFn)call;
    DWORD protect;
    if (!VirtualProtect(target, sizeof(expected), PAGE_EXECUTE_READWRITE, &protect))
        return false;
    target[0] = 0xe9;
    rel(target + 1, uintptr_t(entry));
    for (size_t i = 5; i < sizeof(expected); ++i)
        target[i] = 0x90;
    VirtualProtect(target, sizeof(expected), protect, &protect);
    FlushInstructionCache(GetCurrentProcess(), target, sizeof(expected));
    detourOk = true;
    return true;
}

// ---- Pause menu ----
// PauseMenu::OpenPause: practice and replays get our menu instead of the
// game's (the game's menu sprite is not created).
bool WantPauseMenu()
{
    ourPauseMenu = PracticeActive() || (Playback() && InGame());
    return ourPauseMenu;
}
void ResetPauseTimer(uint8_t* pm)
{
    *(int32_t*)(pm + 0x10) = -1;
    *(int32_t*)(pm + 0x14) = 0;
    *(float*)(pm + 0x18) = 0.0f;
}
// The game's own "close the menu with this choice" state.
void PauseSelect(uint8_t* pm, int selection)
{
    *(int32_t*)(pm + 0x38) = selection;
    *(int32_t*)(pm + 4) = 4;
    ResetPauseTimer(pm);
}
// The pause menu's cancel key: the game resumes (and fades its background out).
bool PauseResume()
{
    Input(0xc) = BTN_MENU;
    Input(8) = 0;
    return false;
}
// PauseMenu::Tick, states 1-11. Returns true when the game's TickPauseMenu must not run.
bool OnPauseTick(uint8_t* pm)
{
    if (!ourPauseMenu || *(int32_t*)(pm + 4) != 3 || *(int32_t*)(pm + 0x1fc))
        return false;
    auto& pause = THPauseMenu::singleton();
    bool replay = Playback();
    pause.SetMode(replay, TakenOver());
    switch (pause.PMState()) {
    case THPauseMenu::SIGNAL_RESUME:
        return PauseResume();
    case THPauseMenu::SIGNAL_EXIT:
        if (replay)
            PauseSelect(pm, 1);
        else {
            // The game's "save replay and quit" list; cancelling it quits.
            *(int32_t*)(pm + 4) = 8;
            ResetPauseTimer(pm);
        }
        return true;
    case THPauseMenu::SIGNAL_RESTART:
        if (replay) {
            RetryFromTakeover();
            return PauseResume();
        }
        PauseSelect(pm, 3);
        return true;
    case THPauseMenu::SIGNAL_TAKEOVER:
        TakeOver();
        return PauseResume();
    case THPauseMenu::SIGNAL_BACK:
        SeekBack();
        return PauseResume();
    case THPauseMenu::SIGNAL_NEXT_MISS:
        SeekNextMiss();
        return PauseResume();
    default:
        return true;
    }
}

// MainMenu::TickReplayBrowser: the focus button opens the AutoMiss list.
// Returns true when the game's handler must not run this tick.
bool OnReplayMenu(uint8_t* menu)
{
    // The replay list is shown and its loader thread (which changes the
    // current directory) has finished.
    if (*(int32_t*)(menu + 0x24) != 2 || !(*(uint32_t*)(menu + 0x5c18) & 8)) {
        autoMiss.Close();
        return false;
    }
    uint32_t pressedBits = Input(0xc), repeated = Input(8);
    auto pressed = [&](uint32_t mask) { return ((pressedBits | repeated) & mask) != 0; };
    auto edge = [&](uint32_t mask) { return (pressedBits & mask) != 0; };
    AutoMissList::Keys keys { pressed(BTN_UP), pressed(BTN_DOWN), edge(BTN_LEFT), edge(BTN_RIGHT), edge(BTN_FOCUS), edge(BTN_BOMB | BTN_MENU), edge(BTN_SHOOT | BTN_ENTER) };
    return autoMiss.Input(keys, ReadAutoMiss, [&](const AutoMissFile& file) { return LaunchAutoMiss(menu, file); }) != AutoMissList::Result::Native;
}

// ---- Overlay ----
float trackerTop = 470.0f; // where the tracker began last frame, for the notices above it

// Session clears, session attempts, total clears, total attempts.
bool TrackerClearRate(uint32_t rate[4]) { return PracticeActive() && clearRates.Get(rate); }
std::string SectionLabel(const AutoMissInfo& e)
{
    char buf[160];
    if (e.section >= 10000)
        snprintf(buf, sizeof(buf), "%s #%d", S(TH_STAGE_PORTION), e.section % 100);
    else if (e.section > 0 && e.section < int(std::size(th_sections_str[0][0]))) {
        auto name = th_sections_str[Gui::LocaleGet()][std::clamp(e.difficulty, 0, 3)][e.section];
        return name ? name : "";
    } else
        snprintf(buf, sizeof(buf), "%s", S(TH06NC_AUTOMISS_FROM_START));
    return buf;
}
const char* ShotName(int shot) { return S(SHOTTYPE_NAMES[std::clamp(shot, 0, 5)]); }
void DrawOverlays(bool trackerShown)
{
    if (!trackerShown)
        trackerTop = 470.0f;
    if (InGame()) {
        NoticeState state { Playback() && Rewind::scanning, Rewind::reversing, Rewind::atOldest, TakenOver(), Rewind::noMissUntil };
        DrawNotices(state, { 425.0f, trackerTop - 4.0f }, { 412.0f, 460.0f });
    }
    auto menu = Mem<uint8_t*>(MAIN_MENU_PTR);
    if (Mem<int32_t>(GAMEMODE_CURRENT) == 4 && menu && *(int32_t*)(menu + 0x1c) == 11)
        autoMiss.Draw(SectionLabel, ShotName, "Lunatic (MarisaB)");
    else
        autoMiss.Close();
}
}
