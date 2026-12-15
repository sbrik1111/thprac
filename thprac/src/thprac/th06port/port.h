// Practice-only ports of spell cards from other games onto original EoSD
// (1.02h) bosses. Each port is one entry of the registry in spells.inl; the
// practice menu, the ECL entry, the BGM, the AutoMiss list and the per-frame
// update all go through it.
//
// A port takes the place of a host card: the practice enters the host as usual,
// then Install() puts the port's scripts in the host's sub table entries. There
// are two kinds:
// - Pattern (framework.inl): a host script declares the card, sets life and the
//   time limit and idles; the pattern runs natively once per frame, through the
//   game's own bullet and laser spawners, with the phase changes done here.
// - ScriptCard (framework.inl): the card is ordinary ECL, run by the game's
//   interpreter from subs added after the stage file's own.
// Either way the state lives in game memory (the boss's ECL variables, the
// bullets), so replays, seeks and takeovers see it like everything else.
//
// To add a port: write the pattern (or the scripts) in a file of its own,
// include it in thprac_th06.cpp after framework.inl, and add its entry to
// spells.inl with a new section id and a name in thprac_games_def.json. A new
// host also needs its ECL entry in THPatch (thprac_th06.cpp).
//
// Included by thprac_th06.cpp inside namespace THPrac::TH06, before the GUI.
namespace Port {

enum class HostId { Cirno, Remilia, Qed };

// The boss card a port takes the place of. The practice patch makes the boss
// call mainSlots[0] on Easy and Normal, mainSlots[1] on Hard and Lunatic;
// these, and deathSlot for patterns, run the port's scripts. The banner
// portrait and the card id (whose history the port must leave alone) come from
// declSlots' op 93, or the defaults if it cannot be read.
struct Host {
    HostId id;
    int stage;   // 0-based stage whose end-boss and spell lists show the ports
    int section; // the host card's own practice section (its BGM is used)
    int mainSlots[2];
    int declSlots[2];
    int deathSlot;
    int16_t defaultSprite, defaultCards[2];
};
// Cirno in ecldata2.ecl: the practice has Sub25 call Sub32 (雪符「ダイアモンド
// ブリザード」, on Normal and up) at once, on every difficulty. The card is
// declared as Sub31's 凍符「パーフェクトフリーズ」, her card on every difficulty;
// Sub28 is her defeat sub.
inline constexpr Host Cirno { HostId::Cirno, 1, TH06_ST2_BOSS5, { 32, 32 }, { 31, 31 }, 28, 0, { 5, 5 } };
// Remilia's last card in ecldata6.ecl: Sub43 is 「レッドマジック」 (called on
// Easy and Normal), Sub44 「紅色の幻想郷」 (Hard and Lunatic); both declare the
// card themselves. Sub45 is their defeat sub.
inline constexpr Host Remilia { HostId::Remilia, 5, TH06_ST6_BOSS9, { 0x2b, 0x2c }, { 0x2b, 0x2c }, 0x2d, 2, { 45, 50 } };
// Q.E.D. in ecldata7.ecl (70 subs): 67 opens the card, 68 declares it and 69
// is its defeat sub. The Extra practice calls 67 on every difficulty.
inline constexpr Host Qed { HostId::Qed, 6, TH06_ST7_END_S10, { 0x43, 0x43 }, { 0x44, 0x44 }, 0x45, 3, { 63, 63 } };

struct Pattern;
struct ScriptCard;

struct Spell {
    int section;                 // past the original sections; kept stable for replays and clear rates
    th_glossary_t label;         // in the practice menu and the AutoMiss list
    const Host& host;
    const th_glossary_t* phases; // the phase choice, or nullptr
    const Pattern* pattern;      // one of these two
    const ScriptCard* script;
};

// All ports, in menu order (spells.inl).
const Spell* begin();
const Spell* end();
inline auto All() { return std::ranges::subrange(begin(), end()); }
const Spell* Find(int section);
// The port being practiced, if any.
const Spell* Current();
// After THPatch has entered the host: put the port's scripts in place.
bool Install(const Spell& spell);
// On the game thread at the end of every EnemyManager::OnUpdate.
void Update();

}
