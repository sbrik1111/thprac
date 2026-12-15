// What the ports (port.h) share: game helpers, bullets, the ECL writer, the two
// kinds of port and their installation.
//
// Included by thprac_th06.cpp inside namespace THPrac::TH06, after the GUI classes.
namespace Port {

// --- Game helpers ----------------------------------------------------------------
using namespace ::THPrac::Ports; // the ECL writer, pattern phases, Pi... (ports/ecl.h)

// 1.02h: BulletManager (16 bullet types, 640 bullets, 64 lasers),
// SpawnBulletPattern(shooter), SpawnLaserPattern(shooter) -> Laser*,
// RemoveAllBullets(turnIntoItem), SoundPlayer::PlaySoundByIdx(idx, unused) and
// the replay RNG's GetRandomU16().
constexpr uintptr_t BULLET_MANAGER = 0x5a5ff8;
constexpr uintptr_t BULLET_TYPES = BULLET_MANAGER, BULLETS = BULLET_MANAGER + 0x5600, LASERS = BULLET_MANAGER + 0xec000;
constexpr uintptr_t SPAWN_BULLETS = 0x4145c0, SPAWN_LASER = 0x414670, REMOVE_BULLETS = 0x414160;
constexpr uintptr_t SOUND_PLAYER = 0x6d3f50, PLAY_SOUND = 0x4311e0;
constexpr uintptr_t RNG = 0x69d8f8, RNG_U16 = 0x41e780;
constexpr int BulletCount = 640, LaserCount = 64;
static_assert(offsetof(Laser, inUse) == 0x258 && offsetof(Laser, timer) == 0x25c && offsetof(Laser, state) == 0x26c);
static_assert(offsetof(Enemy, bulletProps) == 0xd00 && offsetof(EnemyLaserShooter, type) == 0x48);
static_assert(offsetof(GameManager, catk) == 0x30);

uint16_t RandomU16() { return asm_call<RNG_U16, Thiscall, uint16_t>((void*)RNG); }
float Random01()
{
    uint32_t high = RandomU16(), low = RandomU16();
    return float((high << 16) | low) / 4294967296.0f;
}
float RandomSigned() { return Random01() * 2.0f - 1.0f; }
void PlaySound(int id) { asm_call<PLAY_SOUND, Thiscall>((void*)SOUND_PLAYER, id, 0); }
void RemoveBullets(bool toItems) { asm_call<REMOVE_BULLETS, Thiscall>((void*)BULLET_MANAGER, int(toItems)); }
int Difficulty() { return std::clamp(int(GAME_MANAGER->difficulty), 0, 3); }
template <class T>
T ByRank(const T (&values)[4]) { return values[Difficulty()]; }

// --- Bullets ---------------------------------------------------------------------
// EoSD bullet sprites and colours.
constexpr int16_t RingBall = 1, Rice = 2, Ball = 3, Shard = 5, BigBall = 6, Dagger = 8, Bubble = 9;
constexpr int16_t Purple = 4, Red = 2, Blue = 6, Cyan = 8; // 16 colours
constexpr int16_t Red8 = 1, Purple8 = 2, Blue8 = 3;        // 8 colours
constexpr int16_t Red4 = 0;                                // 4 colours
// Aim modes and bullet ex flags.
constexpr uint16_t Fan = 1, Circle = 3, OffsetCircle = 5;
constexpr uint32_t SpawnShort = 0x2, Accel = 0x10, Velocity = 0x20, AnglePlayer = 0x80, ShotSound = 0x200;
// Our own flags in a bullet's exFlags (EoSD uses 0x1-0x800); the game ignores
// them and Update drives them:
// Delayed: the bullet waits, then speeds up from 0.1 to 3.0 over 60 frames.
constexpr uint16_t Delayed = 0x8000;
// Large: drawn and hit at LargeScale (HSiFS ex 0x400000, which scales the
// sprite and the hitbox alike). Only for sprite type LargeSprite.
constexpr uint16_t Large = 0x4000;
constexpr float LargeScale = 2.0f;
constexpr int16_t LargeSprite = Shard;
// Additive: drawn additively (ISC ex 0x100000 with a != 0).
constexpr uint16_t Additive = 0x1000;
// SE: tan00 for shots, kira00 when bullets change.
constexpr int ShotSoundId = 7, ChangeSound = 25;

// 1.02h BulletManager: 16 bullet type templates (0x560 each), then 640 bullets.
// Each bullet keeps its own copy of its type's sprites and hitbox size.
struct BulletSprites {
    AnmVm bullet;
    AnmVm spawnEffects[4]; // fast, normal, slow, and the despawn donut
    Float3 hitboxSize;      // grazeSize in the decomp: the box bullets hit in
    uint8_t unk_55c;
    uint8_t bulletHeight;
    uint16_t padding;
};
static_assert(sizeof(BulletSprites) == 0x560 && offsetof(BulletSprites, hitboxSize) == 0x550);
struct Bullet {
    BulletSprites sprites;
    Float3 pos;
    Float3 velocity;
    Float3 ex4Acceleration;
    float speed;
    float exVelSpeed;
    float dirChangeSpeed;
    float angle;
    float exVelAngle;
    float dirChangeRotation;
    ZunTimer timer;
    int32_t exDuration;
    int32_t dirChangeInterval;
    int32_t dirChangeNumTimes;
    int32_t dirChangeMaxTimes;
    uint16_t exFlags;
    int16_t color;
    uint16_t unk_5bc;
    uint16_t state;
    uint16_t outOfBoundsTime;
    uint8_t unk_5c2;
    uint8_t isGrazed;
};
static_assert(sizeof(Bullet) == 0x5c4 && offsetof(Bullet, exFlags) == 0x5b8 && offsetof(Bullet, state) == 0x5be);
static_assert(BULLETS + BulletCount * sizeof(Bullet) == LASERS);
constexpr uint16_t Fired = 1;

// One SpawnBulletPattern call through the boss's bullet shooter.
struct Shot {
    Shot(int16_t sprite, int16_t color)
        : sprite(sprite)
        , color(color)
    {
    }
    int16_t sprite, color;
    float x = 0.0f, y = 0.0f; // EoSD playfield coordinates
    float angle = 0.0f, speed = 0.0f;
    int16_t count = 1;
    uint16_t aim = Circle;
    uint32_t ex = 0; // Accel, Velocity, AnglePlayer or Delayed
    float exFloats[2] {};
    int32_t exInts[2] {};
    bool sound = true;
    int sfx = ShotSoundId;
    // Later games' bullets fade in for a few frames (ex "anim" 1) at half speed:
    // EoSD's short spawn effect.
    bool spawnEffect = true;
    bool large = false; // drawn and hit at LargeScale (LargeSprite only)
    bool additive = false;
};

void Spawn(Enemy* boss, const Shot& shot)
{
    EnemyBulletShooter& s = boss->bulletProps;
    memset(&s, 0, sizeof(s));
    s.sprite = shot.sprite;
    s.spriteOffset = shot.color;
    s.position = { shot.x, shot.y, 0.0f };
    s.angle1 = shot.angle;
    s.speed1 = shot.speed;
    s.speed2 = shot.speed;
    s.count1 = shot.count;
    s.count2 = 1;
    s.aimMode = shot.aim;
    // Large bullets appear at once: EoSD's spawn effect (a glow shrinking from
    // double size) would hang over them as an afterimage.
    s.flags = (shot.spawnEffect && !shot.large ? SpawnShort : 0) | (shot.sound ? ShotSound : 0);
    if (shot.ex == Delayed) {
        // EX_VELOCITY with no change holds the bullet as it is for exInts[0]
        // frames and keeps that time in exDuration; then it speeds up.
        s.flags |= Velocity | Delayed;
        s.exInts[0] = shot.exInts[0];
    } else {
        s.flags |= shot.ex;
        if (shot.large)
            s.flags |= Large;
        if (shot.additive)
            s.flags |= Additive;
        s.exFloats[0] = shot.exFloats[0];
        s.exFloats[1] = shot.exFloats[1];
        s.exInts[0] = shot.exInts[0];
        s.exInts[1] = shot.exInts[1];
    }
    s.sfx = (SoundIdx)shot.sfx;
    asm_call<SPAWN_BULLETS, Thiscall>((void*)BULLET_MANAGER, &s);
}

// Later games' speed change to r over a frames along the bullet's angle (HSiFS
// ex 0x200000): EoSD's EX_ACCELERATION adds the same step to the velocity for a frames.
Shot WithSpeedUp(Shot shot, float target, int frames)
{
    shot.ex = Accel;
    shot.exFloats[0] = (target - shot.speed) / float(frames);
    shot.exFloats[1] = -1000.0f; // along the bullet's own angle
    shot.exInts[0] = frames;
    return shot;
}

// Delayed bullets whose wait is over (the game cleared EX_VELOCITY): 0.1 to 3.0
// over 60 frames (HSiFS ex 0x200000).
constexpr int DelayedRampFrames = 60;
constexpr float DelayedStep = (3.0f - 0.1f) / float(DelayedRampFrames);
void UpdateDelayedBullets()
{
    bool released = false;
    auto bullets = (Bullet*)BULLETS;
    for (int i = 0; i < BulletCount; ++i) {
        Bullet& b = bullets[i];
        if (b.state != Fired || !(b.exFlags & Delayed) || (b.exFlags & Velocity))
            continue;
        // The game clears EX_VELOCITY when the timer reaches exDuration and then
        // counts that frame, so this first sees ramp 1, in either update order.
        int ramp = b.timer.current - b.exDuration;
        if (ramp > DelayedRampFrames) {
            b.exFlags &= ~Delayed;
            continue;
        }
        if (ramp <= 1)
            released = true;
        b.speed += DelayedStep;
        b.velocity.x += std::cos(b.angle) * DelayedStep;
        b.velocity.y += std::sin(b.angle) * DelayedStep;
    }
    if (released)
        PlaySound(ChangeSound);
}

// Large and Additive bullets: set every frame (the bullet sprite's scale and
// blend mode, the hitbox from the type's), so nothing can undo it. The despawn
// donut is left alone: its script grows it with a scale speed that a fixed scale
// would stop.
void UpdateMarkedBullets()
{
    auto types = (const BulletSprites*)BULLET_TYPES;
    const Float3& baseHitbox = types[LargeSprite].hitboxSize;
    auto bullets = (Bullet*)BULLETS;
    for (int i = 0; i < BulletCount; ++i) {
        Bullet& b = bullets[i];
        if (!b.state)
            continue;
        if (b.exFlags & Large) {
            b.sprites.bullet.scaleX = b.sprites.bullet.scaleY = LargeScale;
            b.sprites.hitboxSize.x = baseHitbox.x * LargeScale;
            b.sprites.hitboxSize.y = baseHitbox.y * LargeScale;
        }
        if (b.exFlags & Additive)
            b.sprites.bullet.flags.blendMode = 1;
    }
}

// --- Scripts -------------------------------------------------------------------
using Builder = void (*)(Ecl&);

// Built subs, kept for good: the ECL, and anything that saved its state,
// keeps pointers to them.
const uint8_t* Build(const void* id, int16_t sprite, int16_t card, const std::function<void(Ecl&)>& build)
{
    static std::map<std::tuple<const void*, int16_t, int16_t>, std::vector<uint8_t>> built;
    auto [it, added] = built.try_emplace({ id, sprite, card });
    if (added) {
        Ecl s;
        s.sprite = sprite;
        s.card = card;
        build(s);
        it->second = s.Take();
    }
    return it->second.data();
}

// --- Card history ----------------------------------------------------------------
// The card history entry the port's declaration borrows. Op 93 records the
// attempt, the name and a capture under that card in score.dat; the entry as it
// was before the attempt is put back every frame.
int historyCard = -1;
Catk historyBackup {};

// A host sub's op 93 (spell card start): its cut-in sprite and card index.
void ReadDeclaration(const uint8_t* sub, int16_t& sprite, int16_t& card)
{
    MEMORY_BASIC_INFORMATION memory {};
    if (!VirtualQuery(sub, &memory, sizeof(memory)) || memory.State != MEM_COMMIT)
        return;
    auto fileEnd = (const uint8_t*)memory.BaseAddress + memory.RegionSize;
    for (const uint8_t* p = sub; p + 12 <= fileEnd;) {
        auto instr = (const EclRawInstr*)p;
        if (instr->time == -1 || instr->offsetToNext < 12)
            return;
        if (instr->opCode == 93 && p + 16 <= fileEnd) {
            int16_t s = *(const int16_t*)(p + 12), c = *(const int16_t*)(p + 14);
            if (c >= 0 && c < int(CATK_NUM_CAPTURES)) {
                sprite = s;
                card = c;
            }
            return;
        }
        p += instr->offsetToNext;
    }
}

// --- Pattern ports ---------------------------------------------------------------
// u: frames since the attacks began; l: frames since the current phase began.
struct Frame {
    Enemy* boss;
    int phase; // 1 to Pattern::phases.count
    int u, l;
};

struct Pattern {
    const char* name; // Shift-JIS banner text
    int life, timeLimit;
    Phases phases;
    float x = CenterX, y = 128.0f; // where the boss moves at the declaration
    bool clearMoveBounds = false;  // the host's move bounds would cramp the moves
    bool phaseItems = false;       // a phase change turns the bullets into items
    int captureBonus = 0;          // 0: the game's
    bool noPowerNoBombDamage = false;
    void (*run)(const Frame&) = nullptr;
};

Enemy* FindBoss()
{
    for (int i = 0; i < 256; ++i) {
        Enemy& enemy = ENEMY_MANAGER->enemies[i];
        if (enemy.flags.isSlotOccupied && enemy.currentContext.var7 == Magic)
            return &enemy;
    }
    return nullptr;
}

void RunPattern(const Pattern& p)
{
    UpdateDelayedBullets();
    // Last, after this frame's shots, so a marked bullet is never drawn unmarked.
    defer(UpdateMarkedBullets());
    Enemy* boss = FindBoss();
    if (!boss)
        return;
    auto& ctx = boss->currentContext;
    auto step = StepPhases(p.phases, thPracParam.phase, ctx.var4, ctx.var5, ctx.var6, boss->life, boss->bossTimer.current);
    if (step.kind == Step::Setup && p.captureBonus)
        ENEMY_MANAGER->spellcardInfo.captureScore = p.captureBonus;
    if (step.kind != Step::Running)
        return;
    if (p.noPowerNoBombDamage) {
        // EoSD spares the boss from a bomb only while usedBomb is clear.
        GAME_MANAGER->currentPower = 0;
        ENEMY_MANAGER->spellcardInfo.usedBomb = 0;
    }
    if (step.changed)
        RemoveBullets(p.phaseItems);
    p.run({ boss, step.phase, step.u, step.l });
}

// --- Script ports ----------------------------------------------------------------
// Subs added after the stage file's own (which must number baseSubs). The game
// looks subs up through EclManager::subTable on every call, and resets it when
// the stage's ECL is loaded again.
struct ScriptSet {
    int baseSubs;
    std::span<const Builder> subs;
    void (*prepare)() = nullptr; // once per installation
};
struct ScriptCard {
    const ScriptSet& set;
    Builder entry; // replaces the host's main subs
};

uint8_t* extendedSubs[256];

bool InstallScript(const ScriptCard& c, const Host& host, uint8_t** table, int16_t sprite, int16_t card)
{
    const ScriptSet& set = c.set;
    if (size_t(set.baseSubs) + set.subs.size() > std::size(extendedSubs))
        return false;
    std::copy(table, table + set.baseSubs, extendedSubs);
    for (size_t i = 0; i < set.subs.size(); ++i)
        extendedSubs[set.baseSubs + i] = (uint8_t*)Build((const void*)set.subs[i], sprite, card, set.subs[i]);
    auto entry = (uint8_t*)Build((const void*)c.entry, sprite, card, c.entry);
    extendedSubs[host.mainSlots[0]] = extendedSubs[host.mainSlots[1]] = entry;
    ECL_MANAGER->subTable = (EclRawInstr**)extendedSubs;
    if (set.prepare)
        set.prepare();
    return true;
}

// --- Installation and updates ----------------------------------------------------
const Spell* Find(int section)
{
    for (auto& spell : All())
        if (spell.section == section)
            return &spell;
    return nullptr;
}

const Spell* Current() { return thPracParam.mode == 1 ? Find(thPracParam.section) : nullptr; }

bool Install(const Spell& spell)
{
    historyCard = -1;
    auto file = ECL_MANAGER->eclFile;
    auto table = (uint8_t**)ECL_MANAGER->subTable;
    if (!file || !table)
        return false;
    const Host& host = spell.host;
    int which = Difficulty() >= 2 ? 1 : 0;
    int decl = host.declSlots[which];
    for (int slot : { host.mainSlots[0], host.mainSlots[1], decl, host.deathSlot })
        if (file->subCount <= slot || !table[slot])
            return false;
    if (spell.script && file->subCount != spell.script->set.baseSubs)
        return false;
    int16_t sprite = host.defaultSprite, card = host.defaultCards[which];
    ReadDeclaration(table[decl], sprite, card);
    if (const Pattern* p = spell.pattern) {
        HostCard c { p->name, p->life, p->timeLimit, p->x, p->y, p->clearMoveBounds, host.deathSlot };
        auto main = (uint8_t*)Build(p, sprite, card, [&](Ecl& s) { HostScript(s, c); });
        table[host.mainSlots[0]] = table[host.mainSlots[1]] = main;
        table[host.deathSlot] = (uint8_t*)Build((const void*)DeathScript, 0, 0, DeathScript);
    } else if (!spell.script || !InstallScript(*spell.script, host, table, sprite, card)) {
        return false;
    }
    historyCard = card;
    historyBackup = GAME_MANAGER->catk[card];
    return true;
}

void Update()
{
    const Spell* spell = Current();
    if (!spell)
        return;
    if (historyCard >= 0)
        GAME_MANAGER->catk[historyCard] = historyBackup;
    if (spell->pattern)
        RunPattern(*spell->pattern);
}

}
