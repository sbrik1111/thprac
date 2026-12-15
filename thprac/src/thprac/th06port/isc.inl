// ISC (1.00a) port, on Remilia: ec_1004.ecl, Remilia's 「フィットフルナイトメア」, read with th143.exe:
// - 4100 life, 7200 frame limit, one phase. The boss stands at (0, 192) (EoSD
//   (192, 192)); the attacks start 60 frames after the declaration.
// - All bullets are type 21, red (colour 1): th143.exe's type table (0x4daf60)
//   gives it script 75 of bullet.anm, the knife; EoSD's type 8. Each ring starts
//   16 px out at 0.5 and speeds up to its speed over 60 frames (ex 0x200000).
// - Attack01: 50 rings of 1 + n/5 knives at random angles, one every 10 frames,
//   to speed 6; 80 rings of 12, every 10 - n/10 frames, to 8; then se_powerup
//   (sound 30) and 360 rings of 15, every 2 frames, to 10, turning 1.941611 a
//   ring and drawn additively (ex 0x100000, a = 1). Then 90 frames' rest.
// - Between rounds (ins_412(60, 4, 2.0)) the boss moves within the area set by
//   ins_504(0, 192, 280, 64): a random direction, chosen as th143.exe does, at a
//   speed falling linearly from 2 to 0 over 60 frames (th143.exe sets the method,
//   4, on the angle's interpolation only), kept inside the area.
// - ins_1004 only marks the round in a game-wide flag and counter; ins_516(54)
//   at the declaration is se_ch02, which EoSD lacks.
//
// Included by thprac_th06.cpp inside namespace THPrac::TH06, after framework.inl.
namespace Port::Isc {

namespace Fitful {
    constexpr float AreaX = 192.0f, AreaY = 192.0f, AreaW = 280.0f, AreaH = 64.0f;
    constexpr int Part2 = 50 * 10; // the 12-knife rings
    // When the n-th 12-knife ring fires, from Part2: the waits are 10 - n/10.
    constexpr int Part2Time(int n)
    {
        int t = 0;
        for (int k = 0; k < n; ++k)
            t += 10 - k / 10;
        return t;
    }
    constexpr int Part3 = Part2 + Part2Time(80); // the 15-knife rings
    constexpr int Rest = Part3 + 360 * 2;
    constexpr int Round = Rest + 90;
    constexpr int MoveFrames = 60;
    constexpr float MoveSpeed = 2.0f;
    constexpr int PowerUpSound = 31; // powerup.wav

    void Ring(const Frame& f, int count, float angle, float target, bool additive)
    {
        for (int i = 0; i < count; ++i) {
            Shot s { Dagger, Red8 };
            s.angle = angle + float(i) * TwoPi / float(count);
            s.x = f.boss->position.x + std::cos(s.angle) * 16.0f;
            s.y = f.boss->position.y + std::sin(s.angle) * 16.0f;
            s.speed = 0.5f;
            s.aim = Fan;
            s.sound = i == 0;
            s.additive = additive;
            Spawn(f.boss, WithSpeedUp(s, target, 60));
        }
    }
    // ins_412 as th143.exe has it: the direction depends on where the boss is
    // in the area and, in its middle third, on the player's side.
    float MoveAngle(const Enemy* boss)
    {
        float x = boss->position.x, y = boss->position.y, angle;
        if (x < AreaX - AreaW * 0.25f) {
            angle = RandomSigned() * Pi / 3.0f;
        } else if (x > AreaX + AreaW * 0.25f) {
            angle = RandomSigned() * Pi / 3.0f + Pi;
            if (angle > Pi)
                angle -= TwoPi;
        } else {
            angle = RandomSigned() * Pi * 0.25f;
            int random = int(Random01() * 3.0f);
            if (::THPrac::TH06::Tools::PLAYER->positionCenter.x <= x ? random != 0 : random == 0)
                angle += Pi;
        }
        if (y < AreaY - AreaH * 0.25f)
            angle = std::fabs(angle);
        else if (y > AreaY + AreaH * 0.25f)
            angle = -std::fabs(angle);
        if (std::fabs(angle + HalfPi) < 0.05f)
            angle = angle >= -HalfPi ? -HalfPi + 0.05f : -HalfPi - 0.05f;
        else if (std::fabs(angle - HalfPi) < 0.05f)
            angle = angle >= HalfPi ? HalfPi + 0.05f : HalfPi - 0.05f;
        return angle;
    }
    void Run(const Frame& f)
    {
        auto& ctx = f.boss->currentContext;
        float& turn = ctx.float0;      // the 15-knife rings' angle
        float& moveAngle = ctx.float1; // the current move's direction
        int round = f.u / Round, c = f.u % Round;
        if (round > 0 && c < MoveFrames) {
            if (c == 0)
                moveAngle = MoveAngle(f.boss);
            float speed = MoveSpeed * (1.0f - float(c) / float(MoveFrames));
            auto& pos = f.boss->position;
            pos.x = std::clamp(pos.x + std::cos(moveAngle) * speed, AreaX - AreaW / 2.0f, AreaX + AreaW / 2.0f);
            pos.y = std::clamp(pos.y + std::sin(moveAngle) * speed, AreaY - AreaH / 2.0f, AreaY + AreaH / 2.0f);
        }
        if (c < Part2) {
            if (c % 10 == 0)
                Ring(f, 1 + c / 10 / 5, RandomSigned() * Pi, 6.0f, false);
        } else if (c < Part3) {
            for (int n = 0; n < 80; ++n)
                if (c == Part2 + Part2Time(n))
                    Ring(f, 12, RandomSigned() * Pi, 8.0f, false);
        } else if (c < Rest) {
            if (c == Part3) {
                PlaySound(PowerUpSound);
                turn = RandomSigned() * Pi;
            }
            if ((c - Part3) % 2 == 0) {
                Ring(f, 15, turn, 10.0f, true);
                turn += 1.941611f;
            }
        }
    }
}


// 「フィットフルナイトメア」
constexpr Pattern FitfulNightmare {
    .name = "\x81\x75\x83\x74\x83\x42\x83\x62\x83\x67\x83\x74\x83\x8b\x83\x69\x83\x43\x83\x67\x83\x81\x83\x41\x81\x76",
    .life = 4100,
    .timeLimit = 7200,
    .phases = { .attackDelay = 60 },
    .x = Fitful::AreaX,
    .y = Fitful::AreaY,
    .clearMoveBounds = true,
    .run = Fitful::Run,
};

}
