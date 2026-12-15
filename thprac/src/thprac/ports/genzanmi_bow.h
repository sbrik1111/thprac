#pragma once
// UFO's Extra last spell, Grudge Bow "The Bow of Genzanmi Yorimasa"
// (stage07boss.ecl BossCard10 and its At1/At2/At3 subs). The pattern is shared
// by the original EoSD port (th06port/genzanmi_bow.inl) and the New Classic one
// (th06nc/genzanmi_bow.cpp); each gives it its game's lasers, bullets, sound and
// RNG through an adapter G:
//   LaserInfo G::LaserAt(int i)          one of the game's 64 lasers
//   void G::FreeLaser(int i)
//   void G::AddLaserSpeed(int i, float v)
//   void G::SpawnLaser(const LaserShot&)
//   void G::SpawnFragment(const FragmentShot&)
//   float G::BossX(), G::BossY()
//   float& G::Origin(int slot)           two of the boss's float variables
//   float G::Random01()                  the replay RNG, [0, 1)
//   void G::PlaySound(int id)            an EoSD SE id
#include "ecl.h"
#include <cmath>

namespace THPrac::Ports::GenzanmiBow {

// UFO: 6500 life, phase changes at 4600/3000/1150 or once 90 s have passed,
// 120 s limit, attacks from 90 frames in. Life is scaled so an instant-rage
// attempt takes about as long to clear as in UFO (about 40 s; 4000 took 28 s
// in New Classic); the time limits are UFO's.
constexpr int Life = 5700;
constexpr int Thresholds[3] = { Life * 4600 / 6500, Life * 3000 / 6500, Life * 1150 / 6500 };
constexpr int TimeLimit = 7200;
constexpr int Bonus = 800000;
// P1-P4 and the rage.
constexpr Phases Rules { 5, Thresholds, 90 * 60, 90 };

// 64 lasers are not enough for UFO's rain: ours carry this tag in their
// duration (never reached: they break up at 60 or 75 frames).
constexpr int LaserTag = 0x7a00, BossArrow = 1, FallingArrow = 2;
constexpr int LaserCount = 64;
// UFO's bullet type 7 (sprites 112-127, the oval row) is EoSD's type 2.
// UFO uses colour 4 for the arrows and 0 for the fragments.
constexpr int16_t ArrowSprite = 1, ArrowColor = 4, FragmentSprite = 2, FragmentColor = 0;
constexpr float ArrowWidth = 14.0f;
// SE ids: lazer00 for the bow, tan00 for the rain and the fragments.
constexpr int BowSound = 13, RainSound = 5, FragmentSound = 5;

struct LaserInfo {
    bool inUse;
    int state, duration, age;
    float angle, start, end, x, y; // tail and head offsets along the angle from (x, y)
};
// A laser with no warning line, active at once, at an absolute angle.
struct LaserShot {
    float x, y, angle, offset, speed, length;
    int duration;
    int16_t sprite = ArrowSprite, color = ArrowColor;
    float width = ArrowWidth;
};
// One bullet at an absolute angle, with the shot sound and no spawn effect.
struct FragmentShot {
    float x, y, angle, speed;
    int16_t sprite = FragmentSprite, color = FragmentColor;
    int sound = FragmentSound;
};

struct Sweep {
    bool fromLeft;
    float turn;
};
struct PhaseInfo {
    int cycle, rainStart, interval, gap; // gap: frames after the second sweep of the second bow
    float rainLength;
    Sweep rain[2][4];
    int slots;
    int breakAge;
    float breakStep, breakSpeed;
};
// BossCard10 phases. The sweeps start within 20 px of a wall.
constexpr Sweep L(float t) { return { true, t }; }
constexpr Sweep R(float t) { return { false, t }; }
constexpr float T = 0.05236f;
constexpr PhaseInfo Phases[5] = {
    // At1 every 320 frames, At2 120 frames in; At3: 40 px, 2.4 + rand, 60 frames.
    { 320, 120, 3, 0, 128.0f, { { L(-T), R(T), L(-T), R(T) } }, 1, 60, 40.0f, 2.4f },
    // At2b: from the right, 224 px arrows; At3b: 1.0 + rand, 75 frames.
    { 320, 120, 3, 0, 224.0f, { { R(T), L(-T), R(T), L(-T) } }, 1, 75, 40.0f, 1.0f },
    // At2c and At2c2 together; At3c: 3.0 + rand.
    { 250, 50, 3, 0, 130.0f, { { R(T), L(-T), R(T), L(-T) }, { L(T), R(-T), L(T), R(-T) } }, 2, 60, 40.0f, 3.0f },
    // At2d and At2d2, every 2 frames; At3d: 60 px, 2.2 + rand.
    { 182, 2, 2, 20, 130.0f, { { R(T), L(-T), R(T), L(-T) }, { L(T), R(-T), L(-T), R(T) } }, 2, 60, 60.0f, 2.2f },
    // Rage: the same rain; At3e: 30 px, 3.5 + rand.
    { 182, 2, 2, 20, 130.0f, { { R(T), L(-T), R(T), L(-T) }, { L(T), R(-T), L(-T), R(T) } }, 2, 60, 30.0f, 3.5f },
};

// Length of a laser inside the playfield (Liang-Barsky clipping).
inline float VisibleLength(const LaserInfo& laser)
{
    float dx = std::cos(laser.angle), dy = std::sin(laser.angle);
    float t0 = laser.start, t1 = laser.end;
    const float p[4] = { -dx, dx, -dy, dy }, q[4] = { laser.x, PlayfieldWidth - laser.x, laser.y, PlayfieldHeight - laser.y };
    for (int i = 0; i < 4; ++i) {
        if (p[i] == 0.0f) {
            if (q[i] < 0.0f)
                return 0.0f;
            continue;
        }
        float r = -q[i] / p[i];
        if (p[i] < 0.0f)
            t0 = std::max(t0, r);
        else
            t1 = std::min(t1, r);
    }
    return std::max(0.0f, t1 - t0);
}

inline bool Outside(float x, float y, float margin)
{
    return x < -margin || x > PlayfieldWidth + margin || y < -margin || y > PlayfieldHeight + margin;
}

// UFO has no laser limit, and phase 4 and the rage keep about 75 alive. With
// the pool full, the bow arrow with the least length left in the playfield
// (nearly always one already leaving it) makes room, so no arrow of the rain
// goes missing.
template <class G>
void SpawnArrow(G& g, float x, float y, float angle, float offset, float speed, float length, int kind)
{
    int victim = -1;
    float shortest = 0.0f;
    for (int i = 0; i < LaserCount; ++i) {
        LaserInfo laser = g.LaserAt(i);
        if (!laser.inUse) {
            victim = -1;
            break;
        }
        if (laser.duration != LaserTag + BossArrow)
            continue;
        float visible = VisibleLength(laser);
        if (victim < 0 || visible < shortest) {
            victim = i;
            shortest = visible;
        }
    }
    if (victim >= 0)
        g.FreeLaser(victim);
    g.SpawnLaser({ x, y, angle, offset, speed, length, LaserTag + kind });
}

// At3's ConvertLasersToBullets, plus the rain's acceleration and UFO's
// removal of lasers that have left the playfield.
template <class G>
void UpdateLasers(G& g, const PhaseInfo& phase)
{
    for (int i = 0; i < LaserCount; ++i) {
        LaserInfo laser = g.LaserAt(i);
        if (!laser.inUse || laser.state != 1)
            continue;
        int kind = laser.duration - LaserTag;
        if (kind != BossArrow && kind != FallingArrow)
            continue;
        float dx = std::cos(laser.angle), dy = std::sin(laser.angle);
        float tail = laser.start, length = laser.end - tail;
        float x = laser.x + dx * tail, y = laser.y + dy * tail;
        if (laser.age >= 30 && Outside(x, y, ArrowWidth) && Outside(x + dx * length, y + dy * length, ArrowWidth)) {
            g.FreeLaser(i);
            continue;
        }
        if (laser.age >= phase.breakAge) {
            for (float d = 0.0f; d < length; d += phase.breakStep) {
                float a = laser.angle + (g.Random01() * 2.0f - 1.0f) * Pi / 56.0f;
                float v = phase.breakSpeed + g.Random01();
                g.SpawnFragment({ x + dx * d, y + dy * d, a, v });
            }
            g.FreeLaser(i);
            continue;
        }
        // ins_509 type 4: +1/12 px/frame for the first 60 frames.
        if (kind == FallingArrow && laser.age < 59)
            g.AddLaserSpeed(i, 0.083333336f);
    }
}

template <class G>
void Fire(G& g, const PhaseInfo& phase, int t)
{
    // At1: 90 arrows from the bow, every 2 frames, spreading out from straight up.
    int bow = t % phase.cycle;
    if (bow < 180 && bow % 2 == 0) {
        float spread = 0.174533f + 0.020944f * float(bow / 2);
        float angle = -HalfPi + (g.Random01() * 2.0f - 1.0f) * spread;
        SpawnArrow(g, g.BossX(), g.BossY(), angle, 50.0f, 8.0f, 128.0f, BossArrow);
        g.PlaySound(BowSound);
    }
    // At2: four sweeps of 20 arrows falling from above the playfield.
    if (t < phase.rainStart)
        return;
    int rain = (t - phase.rainStart) % phase.cycle;
    for (int slot = 0; slot < phase.slots; ++slot) {
        int pos = rain, gap = slot == 1 ? phase.gap : 0;
        for (int sweep = 0; sweep < 4; ++sweep) {
            int length = 20 * phase.interval;
            if (pos < length) {
                if (pos % phase.interval)
                    break;
                int shot = pos / phase.interval;
                const auto& s = phase.rain[slot][sweep];
                float& origin = g.Origin(slot);
                if (shot == 0)
                    origin = s.fromLeft ? -HalfWidth + g.Random01() * 20.0f : HalfWidth - g.Random01() * 20.0f;
                float x = origin + float(shot) * (s.fromLeft ? 19.0f : -19.0f) + CenterX;
                float angle = HalfPi + s.turn * float(shot);
                SpawnArrow(g, x, -32.0f, angle, 0.0f, 1.0f + 0.083333336f, phase.rainLength, FallingArrow);
                g.PlaySound(RainSound);
                break;
            }
            pos -= length;
            if (sweep == 1) {
                if (pos < gap)
                    break;
                pos -= gap;
            }
        }
    }
}

// One frame of the pattern, in phase 1-5 (Step::phase).
template <class G>
void Run(G& g, int phase, int l)
{
    const PhaseInfo& info = Phases[phase - 1];
    UpdateLasers(g, info);
    Fire(g, info, l);
}

}
