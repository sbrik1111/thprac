#pragma once
#include <array>
namespace THPrac::TH06NC {
// Append NC-only IDs so existing TH06 selections and saved replays stay stable.
inline constexpr int FragileWing=71, CreepingBloodstain=72, DanmakuHeart=73;
// Practice-only port of UFO's Extra last spell; New Classic only.
inline constexpr int GenzanmiBow=74;
inline constexpr std::array<int,7> PortionCounts={6,4,7,9,5,2,7};
// Original TH06 timeline frame at which each stage portion starts.
inline constexpr int PortionStarts[7][9]={
    {68,580,1160,1540,2348,4438},{270,924,3528,4563},{340,1050,1670,2762,3807,4118,5274},
    {380,1454,2328,0x0d40,4872,5712,7434,8354,9784},{350,1352,2292,3814,6774},{380,1484},
    {380,1300,2600,3680,4803,5933,7733}};
inline constexpr bool IsAddedSpell(int section) {
    return section>=FragileWing && section<=DanmakuHeart;
}
// The Extra spells after the original 70 sections: NC's own three and the port.
inline constexpr bool IsExtraAppendedSpell(int section) {
    return section>=FragileWing && section<=GenzanmiBow;
}
}
