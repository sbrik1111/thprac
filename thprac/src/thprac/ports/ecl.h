#pragma once
// Shared by the spell ports of the original EoSD module (th06port/) and the
// New Classic module (th06nc/): New Classic runs EoSD's ECL format, so both
// build their scripts and run their patterns' phases the same way.
#include <algorithm>
#include <bit>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <span>
#include <string_view>
#include <vector>

namespace THPrac::Ports {

// --- ECL writer ------------------------------------------------------------------
// One argument word: an int, an unsigned bit pattern or a float.
struct A {
    uint32_t v;
    constexpr A(int i)
        : v(uint32_t(i))
    {
    }
    constexpr A(unsigned u)
        : v(u)
    {
    }
    A(float f)
        : v(std::bit_cast<uint32_t>(f))
    {
    }
};
// Two 16-bit arguments in one word (op 93's sprite and card, op 95's life and
// item, op 98's scripts, ops 68/70's sprite and colour).
constexpr A H(int low, int high) { return A(unsigned(uint16_t(low)) | unsigned(uint16_t(high)) << 16); }

// ECL variables.
constexpr int VarI0 = -10001, VarI1 = -10002, VarI2 = -10003, VarI3 = -10004;
constexpr int VarF0 = -10005, VarF1 = -10006, VarF2 = -10007, VarF3 = -10008;
constexpr int VarI4 = -10009, VarI5 = -10010, VarI6 = -10011, VarI7 = -10012;

// A sub, built instruction by instruction. EoSD instruction: time, opcode,
// size, then rank mask 0xff and parameter mask 0x00ff; jumps take a byte offset
// from the instruction, given here as a label.
class Ecl {
    std::vector<uint8_t> bytes;
    std::vector<size_t> labels;
    struct Fixup {
        size_t instr;
        int label;
    };
    std::vector<Fixup> fixups;
    void Put(uint32_t value)
    {
        for (int i = 0; i < 4; ++i)
            bytes.push_back(uint8_t(value >> (i * 8)));
    }
    void Emit(int time, int opcode, const A* args, size_t count, std::string_view text = {})
    {
        size_t start = bytes.size();
        size_t textSize = text.empty() ? 0 : (text.size() + 4) & ~size_t(3);
        size_t size = 12 + count * 4 + textSize;
        Put(uint32_t(time));
        Put(uint32_t(uint16_t(opcode)) | uint32_t(size) << 16);
        // As in the game's files: run on every difficulty, all parameters plain.
        Put(0x00ffff00);
        for (size_t i = 0; i < count; ++i)
            Put(args[i].v);
        if (textSize) {
            bytes.insert(bytes.end(), text.begin(), text.end());
            bytes.resize(start + size, 0);
        }
    }

public:
    // The card's banner portrait and card id, for op 93.
    int16_t sprite = 3, card = 0;
    void Ins(int time, int opcode, std::initializer_list<A> args = {}) { Emit(time, opcode, args.begin(), args.size()); }
    void Label(int id)
    {
        if (labels.size() <= size_t(id))
            labels.resize(id + 1, SIZE_MAX);
        labels[id] = bytes.size();
    }
    // Ops 2, 3 and 29-34: (new time, offset[, variable]).
    void Jump(int time, int opcode, int newTime, int label)
    {
        fixups.push_back({ bytes.size(), label });
        A args[] = { newTime, 0 };
        Emit(time, opcode, args, 2);
    }
    void Jump(int time, int opcode, int newTime, int label, int var)
    {
        fixups.push_back({ bytes.size(), label });
        A args[] = { newTime, 0, var };
        Emit(time, opcode, args, 3);
    }
    // Op 93: start the spell card. The original game draws the name (Shift-JIS)
    // with a system font: the banner text sprite is 256 pixels wide and EoSD
    // draws 8 pixels a byte, right-aligned, so only 32 bytes show. New Classic
    // draws it from a pre-rendered font.
    void Declare(int time, std::string_view name)
    {
        A args[] = { H(sprite, card) };
        Emit(time, 93, args, 1, name);
    }
    std::vector<uint8_t> Take()
    {
        Ins(-1, -1);
        for (auto& f : fixups) {
            int32_t offset = int32_t(labels.at(f.label) - f.instr);
            std::memcpy(&bytes[f.instr + 16], &offset, 4);
        }
        return std::move(bytes);
    }
};

// --- Pattern ports ---------------------------------------------------------------
// A pattern port's card runs as a host script that declares it, sets life and
// the time limit and idles; the pattern itself runs natively once per frame.
constexpr float Pi = 3.14159265358979f;
constexpr float TwoPi = Pi * 2.0f, HalfPi = Pi / 2.0f;
constexpr float PlayfieldWidth = 384.0f, PlayfieldHeight = 448.0f;
// Ports from later games: their x runs from -192 to 192, EoSD's from 0 to 384.
constexpr float CenterX = PlayfieldWidth / 2.0f, HalfWidth = PlayfieldWidth / 2.0f;

// Marker in the boss's I7 while a pattern's host script runs.
constexpr int32_t Magic = 0x59A1B0;

struct HostCard {
    std::string_view name;
    int life, timeLimit;
    float x, y;           // where the boss moves at the declaration
    bool clearMoveBounds; // the host's move bounds would cramp the moves
    int deathSlot;
};

// As the host card does: end the previous card, clear the field and stop
// shooting; then declare, set life and the time limit, move into place and idle.
inline void HostScript(Ecl& s, const HostCard& c)
{
    s.Ins(0, 94);
    s.Ins(0, 96);
    s.Ins(0, 122, { -1 });
    s.Ins(0, 76, { 0 });
    s.Ins(0, 84, { -1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 1 });
    if (c.clearMoveBounds)
        s.Ins(0, 66);
    s.Ins(0, 81, { 0.0f, 0.0f, 0.0f });
    s.Ins(0, 111, { c.life });
    s.Ins(0, 113, { -1 });
    s.Ins(0, 107, { 3 });
    s.Ins(0, 108, { c.deathSlot });
    s.Ins(0, 115, { c.timeLimit });
    s.Ins(0, 116, { c.deathSlot });
    s.Declare(0, c.name);
    s.Ins(0, 133);
    s.Ins(0, 112, { 0 });
    s.Ins(0, 4, { VarI4, 0 });
    s.Ins(0, 4, { VarI7, Magic });
    s.Ins(0, 57, { 60, c.x, c.y, 0.0f });
    s.Ins(60, 105, { 1 });
    s.Label(0);
    s.Ins(61, 0);
    s.Jump(62, 2, 61, 0);
}

// Q.E.D.'s defeat sub, with the marker cleared so the pattern stops.
inline void DeathScript(Ecl& s)
{
    s.Ins(0, 4, { VarI7, 0 });
    s.Ins(0, 47, { 0.0f });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 50, { -Pi, Pi });
    s.Ins(0, 47, { 0.6f });
    s.Ins(0, 61, { 60 });
    s.Ins(0, 115, { -1 });
    s.Ins(0, 113, { -1 });
    s.Ins(0, 122, { -1 });
    s.Ins(0, 4, { VarI4, 6 });
    s.Label(0);
    s.Ins(2, 118, { 3, 2, 0xffffffffu });
    s.Ins(4, 118, { 3, 2, 0xffff8080u });
    s.Ins(6, 118, { 3, 2, 0xff80ff80u });
    s.Ins(8, 118, { 3, 2, 0xff8080ffu });
    s.Ins(10, 118, { 3, 2, 0xffffff80u });
    s.Ins(10, 106, { 7 });
    s.Jump(10, 3, 0, 0, VarI4);
    s.Ins(10, 106, { 18 });
    s.Ins(10, 94);
    s.Ins(10, 111, { 0 });
    s.Ins(3010, 1, { 0 });
}

// A pattern's phases.
struct Phases {
    int count = 1;
    // Life at which phase 2, 3... begin. A phase choice starts at its threshold;
    // phases past the thresholds (a rage) start at once with full life.
    std::span<const int> thresholds = {};
    // Boss timer frame from which every phase also ends (UFO's 90 s), or -1.
    int timedEnd = -1;
    int attackDelay = 0; // frames from the declaration to the first attack
};

// One frame of a pattern, kept in the boss's I4 (phase, 0 until set up), I5
// (clock frame the phase began) and I6 (frames since the card began).
struct Step {
    enum Kind { Setup, Waiting, Running } kind;
    bool changed = false; // a new phase begins this frame
    int phase = 0;
    int u = 0, l = 0; // frames since the attacks began, since the phase began
};
inline Step StepPhases(const Phases& p, int choice, int& phase, int& start, int& clock, int& life, int bossTimer)
{
    if (phase < 1 || phase > p.count) {
        int chosen = std::clamp(choice, 0, p.count - 1);
        phase = chosen + 1;
        start = p.attackDelay;
        clock = 0;
        if (chosen > 0 && size_t(chosen) <= p.thresholds.size())
            life = p.thresholds[chosen - 1];
        return { Step::Setup };
    }
    ++clock;
    if (clock < p.attackDelay)
        return { Step::Waiting };
    size_t index = size_t(phase - 1);
    bool lifeEnd = index < p.thresholds.size() && life <= p.thresholds[index];
    bool timeEnd = p.timedEnd >= 0 && bossTimer >= p.timedEnd;
    bool changed = phase < p.count && (lifeEnd || timeEnd);
    if (changed) {
        ++phase;
        start = clock;
    }
    return { Step::Running, changed, phase, clock - p.attackDelay, clock - start };
}

}
