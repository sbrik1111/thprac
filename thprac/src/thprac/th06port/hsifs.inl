// HSiFS (1.00a) ports of Okina's last spells in st06bs.ecl:
//   BossCard6: 「裏・ブリージーチェリーブロッサム」 (Hidden Breezy Cherry Blossom), on Remilia
//   BossCard7: 「裏・パーフェクトサマーアイス」 (Hidden Perfect Summer Ice), on Cirno
//
// What HSiFS does, read from st06bs.ecl and checked against th16.exe:
// - 5000 life, 7200 frame limit. The attacks start 90 frames in. Phases 2-4
//   begin when life falls to 3500, 2500 and 1500; each change clears the
//   bullets without items. (The cards also test their own sub time against
//   30/60/90 s, but every loop jumps back to time 90, so only life counts.)
// - Each phase adds a sub: at (all phases), at2 (from P2, restarted at each
//   later phase), at3 (from P3, restarted at P4), at4 (and at4b) at P4.
// - ECL function set 2 (th16.exe 0x4253b0) empties the player's power and the
//   season gauge every frame, and ins_565(0) makes bombs do no damage. Here the
//   power is held at 0 and bombs do no damage to the boss.
// - Bullet types (th16.exe's table at 0x49f2e0) are matched to EoSD's sprites:
//   rice 8 -> rice, ring ball 7 -> ring ball, glowing ball 4 -> ball, big balls
//   18/19 -> big ball, bubble 33 -> bubble, ice shard 10 -> shard (drawn
//   and hit at double scale where HSiFS scales it). The 16- and 8-colour orders are the same in both.
// - HSiFS x runs from -192 to 192; EoSD's from 0 to 384.
//
// Included by thprac_th06.cpp inside namespace THPrac::TH06, after framework.inl.
namespace Port::Hsifs {

float EaseIn(float t) { return t * t; } // HSiFS interpolation method 1
constexpr float CenterY = 128.0f;

namespace Cherry {
    // BossCard6_at: a spiral, then a move; six steps, alternating the turn.
    constexpr float Turn = 3.883222f; // 2pi minus the golden angle
    constexpr float Targets[6][2] = { { 64, 96 }, { 128, 128 }, { 0, 144 }, { -128, 128 }, { -64, 96 }, { 0, 128 } };
    int SpiralLength() { return ByRank<int>({ 40, 40, 50, 60 }); }
    int CycleLength() { return SpiralLength() + 180; }

    void MoveBoss(const Frame& f)
    {
        if (f.u < 60)
            return;
        int c = f.u - 60, length = CycleLength(), k = c / length, r = c % length;
        float sx = 0.0f, sy = CenterY;
        if (k > 0) {
            sx = Targets[(k - 1) % 6][0];
            sy = Targets[(k - 1) % 6][1];
        }
        int moveStart = SpiralLength() + 60;
        float t = 0.0f;
        if (r >= moveStart)
            t = EaseIn(std::min(float(r - moveStart + 1), 120.0f) / 120.0f);
        const float* goal = Targets[k % 6];
        f.boss->position.x = CenterX + sx + (goal[0] - sx) * t;
        f.boss->position.y = sy + (goal[1] - sy) * t;
    }

    // BossCard6_at_f: each frame a ring of 7 rice bullets, 4 px further out and
    // turned by the golden angle; each waits 120 + 2G frames, then speeds up.
    void Spiral(const Frame& f)
    {
        if (f.u < 60)
            return;
        int c = f.u - 60, length = CycleLength(), r = c % length;
        if (r >= SpiralLength())
            return;
        float& angle = f.boss->currentContext.float0;
        if (r == 0)
            angle = RandomSigned() * Pi;
        float turn = (c / length) % 2 ? -Turn : Turn;
        float distance = 4.0f * float(r);
        for (int i = 0; i < 7; ++i) {
            Shot s { Rice, Purple };
            s.angle = angle + float(i) * TwoPi / 7.0f;
            s.x = f.boss->position.x + std::cos(s.angle) * distance;
            s.y = f.boss->position.y + std::sin(s.angle) * distance;
            s.speed = 0.1f;
            s.aim = Fan; // a fan of one: the angle as given
            s.ex = Delayed;
            s.exInts[0] = 120 + 2 * r;
            s.sound = i == 0;
            Spawn(f.boss, s);
        }
        angle += turn;
    }

    // BossCard6_at2: single ring balls falling from the top edge.
    void Rain(const Frame& f)
    {
        if (f.l % ByRank<int>({ 16, 4, 3, 3 }))
            return;
        Shot s { RingBall, Purple };
        s.x = CenterX + RandomSigned() * HalfWidth;
        s.y = 0.0f;
        s.angle = HalfPi + RandomSigned() * 0.17453292f;
        float base = ByRank<float>({ 1.0f, 1.0f, 1.4f, 1.5f });
        s.speed = base + Random01() * base;
        Spawn(f.boss, s);
    }

    // BossCard6_at3: rings of 8 big balls that curve, alternately each way.
    void Curves(const Frame& f)
    {
        int first = ByRank<int>({ 120, 40, 30, 20 }), second = ByRank<int>({ 120, 50, 30, 20 });
        int m = f.l % (first + second);
        if (m != 0 && m != first)
            return;
        Shot s { BigBall, Purple8 };
        s.x = f.boss->position.x;
        s.y = f.boss->position.y;
        s.angle = HalfPi;
        s.speed = 1.2f + Random01() * 0.5f;
        s.count = 8;
        s.aim = OffsetCircle;
        s.ex = Velocity; // ex 8: angular velocity for 120 frames
        s.exFloats[0] = 0.0f;
        s.exFloats[1] = m == 0 ? 0.0052359877f : -0.0052359877f;
        s.exInts[0] = 120;
        Spawn(f.boss, s);
        PlaySound(ChangeSound);
    }

    // BossCard6_at4 and at4b: rings of bubbles and balls that speed up to 3.
    void Bursts(const Frame& f)
    {
        bool fired = false;
        if (f.l % 90 == 0) {
            Shot s { Bubble, Red4 };
            s.x = f.boss->position.x;
            s.y = f.boss->position.y;
            s.angle = HalfPi;
            s.speed = 0.1f;
            s.count = 16;
            s.aim = OffsetCircle;
            Spawn(f.boss, WithSpeedUp(s, 3.0f, 60));
            fired = true;
        }
        // at4b runs on Normal, Hard and Lunatic.
        if (Difficulty() >= 1 && f.l % ByRank<int>({ 90, 90, 90, 60 }) == 0) {
            Shot s { Ball, Red };
            s.x = f.boss->position.x;
            s.y = f.boss->position.y;
            s.angle = HalfPi;
            s.speed = 0.1f;
            s.count = 64;
            s.aim = OffsetCircle;
            s.sound = !fired;
            Spawn(f.boss, WithSpeedUp(s, 3.0f, 60));
            fired = true;
        }
        if (fired)
            PlaySound(ChangeSound);
    }

    void Run(const Frame& f)
    {
        MoveBoss(f);
        Spiral(f);
        if (f.phase >= 2)
            Rain(f);
        if (f.phase >= 3)
            Curves(f);
        if (f.phase >= 4)
            Bursts(f);
    }
}

namespace Summer {
    // BossCard7_at: from 60 frames in, the boss circles (0, 128), its radius
    // growing to 96 over 300 frames, half a degree a frame.
    void MoveBoss(const Frame& f)
    {
        if (f.u < 60)
            return;
        int t = f.u - 60;
        float angle = HalfPi + 0.008726646f * float(t);
        float radius = 96.0f * float(std::min(t, 300)) / 300.0f;
        f.boss->position.x = CenterX + std::cos(angle) * radius;
        f.boss->position.y = CenterY + std::sin(angle) * radius;
    }

    // BossCard7_at_f: rings of large ice shards (type 10, colour 6, scaled 2.0 from
    // the start by ex 0x400000) set 48 px out, at rest, speeding up over 60 frames.
    void Rings(const Frame& f)
    {
        if (f.u < 120 || (f.u - 120) % ByRank<int>({ 10, 10, 9, 8 }))
            return;
        int count = ByRank<int>({ 5, 11, 11, 11 });
        float target = ByRank<float>({ 3.0f, 3.0f, 3.5f, 4.0f });
        float base = RandomSigned() * Pi;
        for (int i = 0; i < count; ++i) {
            Shot s { Shard, Blue };
            s.large = true;
            s.angle = base + float(i) * TwoPi / float(count);
            s.x = f.boss->position.x + std::cos(s.angle) * 48.0f;
            s.y = f.boss->position.y + std::sin(s.angle) * 48.0f;
            s.speed = 0.0f;
            s.aim = Fan;
            s.sound = i == 0;
            Spawn(f.boss, WithSpeedUp(s, target, 60));
        }
        PlaySound(ChangeSound);
    }

    // BossCard7_at2: two rings of ice shards, one turning each way. (On Easy, both
    // steps turn the first ring, as in HSiFS.)
    void Spokes(const Frame& f)
    {
        int wait = ByRank<int>({ 14, 7, 6, 5 });
        int m = f.l % (2 * wait), k = f.l / (2 * wait);
        if (m != 0 && m != wait)
            return;
        constexpr float Step = 0.05236f;
        Shot s { Shard, Blue };
        s.x = f.boss->position.x;
        s.y = f.boss->position.y;
        s.angle = m == 0 ? HalfPi + float(k) * Step * (Difficulty() == 0 ? 3.0f : 1.0f) : HalfPi - float(k) * Step;
        s.speed = ByRank<float>({ 2.0f, 3.0f, 3.2f, 3.5f });
        s.count = ByRank<int16_t>({ 4, 4, 5, 6 });
        Spawn(f.boss, s);
    }

    // BossCard7_at3: rings of 6 big balls that slow to a stop over 90 frames,
    // then head for the player (EoSD's EX_ANGLE_PLAYER does exactly this).
    void Aimed(const Frame& f)
    {
        if (f.l % ByRank<int>({ 240, 120, 120, 60 }))
            return;
        Shot s { BigBall, Blue8 };
        s.x = f.boss->position.x;
        s.y = f.boss->position.y;
        s.angle = RandomSigned() * Pi;
        s.speed = 2.0f;
        s.count = 6;
        s.aim = OffsetCircle;
        s.ex = AnglePlayer;
        s.exFloats[0] = 0.0f;
        s.exFloats[1] = ByRank<float>({ 2.0f, 2.0f, 2.4f, 3.3f });
        s.exInts[0] = 90;
        s.exInts[1] = 1;
        Spawn(f.boss, s);
    }

    // BossCard7_at4: rings of ice shards that speed up from 0.1.
    void Bursts(const Frame& f)
    {
        if (f.l % 90)
            return;
        Shot s { Shard, Cyan };
        s.x = f.boss->position.x;
        s.y = f.boss->position.y;
        s.angle = HalfPi;
        s.speed = 0.1f;
        s.count = ByRank<int16_t>({ 24, 48, 48, 48 });
        s.aim = OffsetCircle;
        Spawn(f.boss, WithSpeedUp(s, ByRank<float>({ 3.0f, 3.0f, 3.5f, 4.0f }), 60));
        PlaySound(ChangeSound);
    }

    void Run(const Frame& f)
    {
        MoveBoss(f);
        Rings(f);
        if (f.phase >= 2)
            Spokes(f);
        if (f.phase >= 3)
            Aimed(f);
        if (f.phase >= 4)
            Bursts(f);
    }
}


// HSiFS's rules for both cards: 5000 life, 7200 frames, attacks from 90
// frames in, phases at 3500/2500/1500; no power, and bombs do no damage.
constexpr int Thresholds[3] = { 3500, 2500, 1500 };
constexpr Pattern Rules {
    .life = 5000,
    .timeLimit = 7200,
    .phases = { 4, Thresholds, -1, 90 },
    .clearMoveBounds = true,
    .noPowerNoBombDamage = true,
};
constexpr Pattern With(const char* name, void (*run)(const Frame&))
{
    Pattern p = Rules;
    p.name = name;
    p.run = run;
    return p;
}
// 「裏・ブリージーチェリーブロッサム」 loses its brackets to fit the banner's 32 bytes.
constexpr Pattern CherryBlossom = With("\x97\xa0\x81\x45\x83\x75\x83\x8a\x81\x5b\x83\x57\x81\x5b\x83\x60\x83\x46\x83\x8a\x81\x5b\x83\x75\x83\x8d\x83\x62\x83\x54\x83\x80", Cherry::Run);
// 「裏・パーフェクトサマーアイス」
constexpr Pattern SummerIce = With("\x81\x75\x97\xa0\x81\x45\x83\x70\x81\x5b\x83\x74\x83\x46\x83\x4e\x83\x67\x83\x54\x83\x7d\x81\x5b\x83\x41\x83\x43\x83\x58\x81\x76", Summer::Run);

}
