// UFO's Extra last spell, Grudge Bow "The Bow of Genzanmi Yorimasa", on Q.E.D.
// The pattern is shared with the New Classic port (ports/genzanmi_bow.h); this
// gives it the original game's lasers and bullets.
//
// Included by thprac_th06.cpp inside namespace THPrac::TH06, after framework.inl.
namespace Port::Ufo {
namespace Bow = ::THPrac::Ports::GenzanmiBow;

struct Game {
    Enemy* boss;
    static Laser* At(int i) { return (Laser*)LASERS + i; }
    Bow::LaserInfo LaserAt(int i)
    {
        const Laser* l = At(i);
        return { l->inUse != 0, l->state, l->duration, l->timer.current, l->angle, l->startOffset, l->endOffset, l->pos.x, l->pos.y };
    }
    void FreeLaser(int i) { At(i)->inUse = 0; }
    void AddLaserSpeed(int i, float v) { At(i)->speed += v; }
    void SpawnLaser(const Bow::LaserShot& l)
    {
        EnemyLaserShooter& s = boss->laserProps;
        memset(&s, 0, sizeof(s));
        s.sprite = l.sprite;
        s.spriteOffset = l.color;
        s.position = { l.x, l.y, 0.0f };
        s.angle = l.angle;
        s.speed = l.speed;
        s.startOffset = l.offset; // tail
        s.endOffset = l.offset;   // head
        s.startLength = l.length;
        s.width = l.width;
        s.duration = l.duration;
        s.type = 1; // absolute angle
        asm_call<SPAWN_LASER, Thiscall, Laser*>((void*)BULLET_MANAGER, &s);
    }
    void SpawnFragment(const Bow::FragmentShot& f)
    {
        Shot s { f.sprite, f.color };
        s.x = f.x;
        s.y = f.y;
        s.angle = f.angle;
        s.speed = f.speed;
        s.aim = Fan;
        s.spawnEffect = false;
        s.sfx = f.sound;
        Spawn(boss, s);
    }
    float BossX() { return boss->position.x; }
    float BossY() { return boss->position.y; }
    float& Origin(int slot) { return slot ? boss->currentContext.float1 : boss->currentContext.float0; }
    float Random01() { return Port::Random01(); }
    void PlaySound(int id) { Port::PlaySound(id); }
};

void Run(const Frame& f)
{
    Game g { f.boss };
    Bow::Run(g, f.phase, f.l);
}

constexpr Pattern GenzanmiBow {
    .name = "\x8d\xa6\x8b\x7c\x81\x75\x8c\xb9\x8e\x4f\x88\xca\x97\x8a\x90\xad\x82\xcc\x8b\x7c\x81\x76", // 恨弓「源三位頼政の弓」
    .life = Bow::Life,
    .timeLimit = Bow::TimeLimit,
    .phases = Bow::Rules,
    .phaseItems = true, // ins_512(640)
    .captureBonus = Bow::Bonus,
    .run = Run,
};

}
