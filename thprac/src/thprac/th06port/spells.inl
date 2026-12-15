// The ports (port.h), in the order the practice menus list them: after the
// host stage's own end-boss attacks and spells, while "Enable modded spell
// cards" is checked. Section ids follow the game's 70 sections and must not
// change: replays and clear rates record them. 71-74 are the same ids as in the
// New Classic module.
//
// Included by thprac_th06.cpp inside namespace THPrac::TH06, after the ports.
namespace Port {

const Spell Spells[] = {
    { 75, TH06_HSIFS_CHERRY_BLOSSOM, Remilia, TH_SPELL_PHASE2, &Hsifs::CherryBlossom, nullptr },
    { 77, TH06_ISC_FITFUL_NIGHTMARE, Remilia, nullptr, &Isc::FitfulNightmare, nullptr },
    { 76, TH06_HSIFS_SUMMER_ICE, Cirno, TH_SPELL_PHASE2, &Hsifs::SummerIce, nullptr },
    { 71, TH06_NC_FRAGILE_WING, Qed, nullptr, nullptr, &Phantom::FragileWing },
    { 72, TH06_NC_CREEPING_BLOODSTAIN, Qed, nullptr, nullptr, &Phantom::CreepingBloodstain },
    { 73, TH06_NC_DANMAKU_HEART, Qed, nullptr, nullptr, &Phantom::DanmakuHeart },
    { 74, TH06NC_GENZANMI_BOW, Qed, TH_SPELL_PHASE3, &Ufo::GenzanmiBow, nullptr },
};

const Spell* begin() { return std::begin(Spells); }
const Spell* end() { return std::end(Spells); }

}
