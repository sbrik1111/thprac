// New Classic's three "Extra Phantom" spell cards, on Q.E.D.:
//   呪弾「フラジャイルウィング」 (Cursed Barrage "Fragile Wing")
//   呪弾「這い寄る血痕」 (Cursed Barrage "Creeping Bloodstain")
//   「弾幕の心臓」 ("Danmaku Heart")
//
// New Classic (Steam th06nc 1.03) adds them to ecldata7.ecl as ordinary EoSD
// ECL: subs 101-105, 106-111 and 112-118 (one card each, chained by their
// defeat subs), with 119 as the final defeat. The scripts below are those subs,
// instruction for instruction, renumbered after the original file's 70 subs and
// run by the game's own ECL interpreter (a ScriptCard port). The boss runs the
// chosen card's sub in place of Q.E.D.'s, and later cards follow as in New Classic.
//
// What New Classic's engine (th06nc.exe) does beyond the original, and how it is
// done here:
// - Variable -10100 reads a new random angle in [-pi, pi) each time, and -10101
//   is a fifth float variable. Spawned enemies (op 95) start with a copy of
//   their parent's variables, -10101 included; in EoSD they start from the
//   enemy template's. Op 200 (angle, radius, 0) sets the shot offset to
//   (cos, sin) * radius. The instructions that need these go through one
//   function of the game's ins_121 table (slot 15, which no original script
//   calls), which runs them for these scripts only and otherwise calls the
//   original function. -10101 is kept in a spawned enemy's last call-stack
//   entry, which an enemy that never calls a sub (as none of the spawned ones
//   do) leaves alone, and which the spawn copies from the template.
// - ins_122(17) is the same function as 10 (New Classic's table points 17 at
//   it); 19 is 10 with a new overlay animation; both are 10 here.
// - ins_121(18) only resets New Classic's cached render state, so it is left out.
// - The phantom's new animations (scripts 166-176 of its stg7enm2.anm) are
//   Flandre's own here: 160 and her usual movement set. Script 167 is the
//   spawners' invisible one; they are hidden by ins_132(1) as well.
// - The phantom is a new enemy in New Classic, so its variables start at 0;
//   the entry scripts clear Flandre's, which the cards read (as the waits of
//   the Danmaku Heart's spawners).
// - Card ids 131-133 are past EoSD's 64 history entries: the cards borrow
//   Q.E.D.'s, which is put back every frame.
//
// Included by thprac_th06.cpp inside namespace THPrac::TH06, after framework.inl.
namespace Port::Phantom {
// The new subs follow ecldata7.ecl's own 70.
constexpr int BaseSubs = 70;

namespace Id {
enum : int {
    FwMain = BaseSubs, FwBody, FwDeclare, FwAttack, FwShot,
    CbMain, CbBody, CbDeclare, CbAttack, CbRain, CbFan,
    DhMain, DhBody, DhDeclare, DhAttack, DhLeft, DhRight, DhShot,
    Defeat, Empty, End
};
}
constexpr int SubCount = Id::End - BaseSubs;

// Shift-JIS; each fits the 32 bytes the spell banner shows.
constexpr const char* CardNames[3] = {
    "\x8e\xf4\x92\x65\x81\x75\x83\x74\x83\x89\x83\x57\x83\x83\x83\x43\x83\x8b\x83\x45\x83\x42\x83\x93\x83\x4f\x81\x76",
    "\x8e\xf4\x92\x65\x81\x75\x94\x87\x82\xa2\x8a\xf1\x82\xe9\x8c\x8c\x8d\xad\x81\x76",
    "\x81\x75\x92\x65\x96\x8b\x82\xcc\x90\x53\x91\x9f\x81\x76",
};

// The extension function in the ins_121 table, and what it runs.
constexpr uintptr_t EX_INSN_TABLE = 0x476220;
constexpr int ExtSlot = 15;
constexpr unsigned ExtMagic = 0x4e43'5048; // "HPCN"
enum ExtKind : int { ExtSpawn = 1, ExtPolar, ExtFloat, ExtSwap };
constexpr int RandomAngleVar = -10100, SideVar = -10101;

// The instructions the extension runs, in ins_121 slot ExtSlot.
void SpawnChild(Ecl& s, int time, int sub, A x, A y, A z, A lifeItem, int score) { s.Ins(time, 121, { ExtSlot, ExtMagic, int(ExtSpawn), sub, x, y, z, lifeItem, score }); }
void Polar(Ecl& s, int time, A angle, A radius) { s.Ins(time, 121, { ExtSlot, ExtMagic, int(ExtPolar), angle, radius }); }
void FloatOp(Ecl& s, int time, int opcode, int dest, A a, A b) { s.Ins(time, 121, { ExtSlot, ExtMagic, int(ExtFloat), opcode, dest, a, b }); }
void SwapSide(Ecl& s, int time, int var) { s.Ins(time, 121, { ExtSlot, ExtMagic, int(ExtSwap), var }); }

// --- New Classic's subs ------------------------------------------------------
// Generated from ecldata7.ecl; "NC n" marks a value changed for EoSD.
void Empty(Ecl& s) { s.Ins(0, 1, { 0 }); }

// NC ecldata7 sub 101
void FwMain(Ecl& s)
{
    s.Ins(0, 126, { 2 });
    s.Ins(0, 94);
    s.Ins(0, 111, { 3900 });
    s.Ins(0, 132, { 0 });
    s.Ins(0, 104, { 1 });
    s.Ins(0, 117, { 1 });
    s.Ins(0, 100, { 258 });
    s.Ins(0, 65, { 32.0f, 48.0f, 352.0f, 120.0f });
    s.Ins(0, 122, { 6 });
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) });
    s.Ins(0, 96);
    s.Ins(0, 76, { 0 });
    s.Ins(0, 107, { 2 });
    s.Ins(0, 108, { Id::CbMain });
    s.Ins(0, 115, { 7200 });
    s.Ins(0, 116, { Id::CbMain });
    s.Ins(0, 113, { 0 });
    s.Ins(0, 114, { Id::CbMain });
    s.Ins(0, 135, { 0 });
    s.Ins(0, 81, { 0.0f, -12.0f, 0.0f });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 84, { 7 });
    s.Ins(0, 4, { -10012, 0 });
    s.Ins(0, 35, { Id::FwBody, 0, 0.0f });
}

// NC ecldata7 sub 102
void FwBody(Ecl& s)
{
    s.Ins(0, 122, { 6 });
    s.Ins(0, 133);
    s.Ins(0, 4, { -10012, 0 });
    s.Ins(0, 35, { Id::FwDeclare, 0, 0.0f });
    s.Ins(0, 35, { Id::FwAttack, 0, 0.0f });
}

// NC ecldata7 sub 103
void FwDeclare(Ecl& s)
{
    s.Ins(0, 135, { 0 });
    s.Declare(0, CardNames[0]);
    s.Ins(0, 76, { 0 });
    s.Ins(0, 96);
    s.Ins(0, 84, { -1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 1 });
    s.Ins(0, 81, { 0.0f, 0.0f, 0.0f });
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 166, 166, 166
    s.Ins(0, 112, { 0 });
    s.Ins(0, 57, { 110, 192.0f, 128.0f, 0.0f });
    s.Ins(120, 65, { 128.0f, 80.0f, 256.0f, 144.0f });
    s.Ins(120, 105, { 1 });
    s.Ins(120, 36);
}

// NC ecldata7 sub 104
void FwAttack(Ecl& s)
{
    s.Ins(0, 122, { 10 }); // NC 17: function 10 with its own overlay
    s.Ins(0, 4, { -10009, 40 });
    s.Ins(0, 106, { 5 });
    s.Ins(0, 97, { 160 }); // NC 171
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 171, 166, 166
    s.Label(0);
    s.Ins(0, 118, { 17, 6, 0xff8080ffu });
    s.Jump(2, 3, 0, 0, -10009);
    s.Ins(2, 84, { 7 });
    s.Ins(2, 4, { -10010, 115 });
    s.Label(1);
    s.Ins(2, 23, { -10008, -3.1415927f, 14.0f });
    s.Ins(2, 20, { -10007, -10008.0f, 0.0f });
    s.Ins(2, 22, { -10007, -10007.0f, 1.5f });
    s.Ins(2, 20, { -10006, -10021.0f, 0.0f });
    SpawnChild(s, 2, Id::FwShot, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(122, 22, { -10008, -10008.0f, -1.0f });
    s.Ins(122, 20, { -10007, -10008.0f, 0.0f });
    s.Ins(122, 22, { -10007, -10007.0f, 1.5f });
    s.Ins(122, 20, { -10006, -10021.0f, 0.0f });
    SpawnChild(s, 122, Id::FwShot, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(122, 50, { -3.1415927f, 3.1415927f });
    s.Ins(122, 47, { 1.2f });
    s.Ins(122, 61, { 90 });
    s.Ins(242, 22, { -10008, -10008.0f, -1.0f });
    s.Ins(242, 20, { -10007, -10008.0f, 0.0f });
    s.Ins(242, 22, { -10007, -10007.0f, 1.5f });
    s.Ins(242, 20, { -10006, -10021.0f, 0.0f });
    SpawnChild(s, 242, Id::FwShot, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(362, 22, { -10008, -10008.0f, -1.0f });
    s.Ins(362, 20, { -10007, -10008.0f, 0.0f });
    s.Ins(362, 22, { -10007, -10007.0f, 1.5f });
    s.Ins(362, 20, { -10006, -10021.0f, 0.0f });
    SpawnChild(s, 362, Id::FwShot, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(362, 50, { -3.1415927f, 3.1415927f });
    s.Ins(362, 47, { 1.2f });
    s.Ins(362, 61, { 90 });
    s.Ins(482, 97, { 160 }); // NC 171
    s.Ins(482, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 171, 166, 166
    s.Ins(482, 4, { -10009, 30 });
    s.Ins(482, 106, { 5 });
    s.Label(2);
    s.Ins(482, 118, { 17, 6, 0xff8080ffu });
    s.Jump(484, 3, 482, 2, -10009);
    s.Ins(514, 23, { -10006, -3.1415927f, 2.0f });
    s.Ins(514, 20, { -10006, -10006.0f, 0.392699f });
    s.Ins(514, 20, { -10006, -10006.0f, -10021.0f });
    s.Ins(514, 4, { -10009, 5 });
    s.Ins(514, 20, { -10007, -10008.0f, 0.0f });
    s.Ins(514, 22, { -10007, -10007.0f, 1.5f });
    s.Ins(514, 84, { 7 });
    s.Ins(514, 14, { -10010, -10010, 10 });
    s.Label(3);
    SpawnChild(s, 514, Id::FwShot, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(514, 20, { -10006, -10006.0f, 0.589049f });
    s.Ins(514, 22, { -10007, -10007.0f, -1.0f });
    s.Ins(514, 26, { -10006 });
    s.Jump(514, 3, 514, 3, -10009);
    s.Ins(674, 97, { 160 });
    s.Ins(674, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 160, 166, 166
    s.Ins(774, 13, { -10010, -10010, 10 });
    s.Ins(774, 27, { -10010, 140 });
    s.Jump(774, 33, 774, 4);
    s.Ins(774, 13, { -10010, -10010, 5 });
    s.Label(4);
    s.Jump(774, 2, 2, 1);
    s.Ins(9774, 1, { 0 });
}

// NC ecldata7 sub 105
void FwShot(Ecl& s)
{
    s.Ins(0, 132, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 117, { 0 });
    s.Ins(0, 97, { 160 }); // NC 167
    s.Ins(0, 108, { Id::Empty });
    s.Ins(0, 106, { 22 });
    s.Ins(0, 54, { 140, -10006.0f, 6.0f });
    FloatOp(s, 0, 20, -10006, -10100.0f, 0.0f);
    s.Ins(0, 4, { -10002, 1 });
    s.Ins(0, 5, { -10005, 100.0f });
    FloatOp(s, 0, 20, -10101, -10100.0f, 0.0f);
    s.Label(0);
    Polar(s, 0, -10006.0f, -10005.0f);
    s.Ins(0, 28, { -10005.0f, 0.0f });
    s.Jump(0, 30, 0, 1);
    s.Ins(0, 21, { -10005, -10005.0f, 0.9f });
    s.Label(1);
    s.Ins(0, 82, { 300, -1, -1, -1, 0.005f, -999.0f, 0.0f, 0.0f });
    SwapSide(s, 0, -10005);
    s.Ins(0, 70, { H(5, -10002), 1, 1, 0.0f, 0.0f, -10005.0f, 0.0f, 530 });
    SwapSide(s, 0, -10005);
    s.Ins(0, 13, { -10002, -10002, 2 });
    s.Ins(0, 17, { -10002, -10002, 14 });
    s.Ins(0, 20, { -10006, -10006.0f, -10008.0f });
    s.Ins(0, 26, { -10006 });
    FloatOp(s, 0, 20, -10101, -10101.0f, -10007.0f);
    FloatOp(s, 0, 26, -10101, 0.0f, 0.0f);
    s.Jump(1, 3, 0, 0, -10010);
}

// NC ecldata7 sub 106
void CbMain(Ecl& s)
{
    s.Ins(0, 126, { 1 });
    s.Ins(0, 94);
    s.Ins(0, 111, { 4000 });
    s.Ins(0, 132, { 0 });
    s.Ins(0, 104, { 1 });
    s.Ins(0, 117, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 100, { 258 });
    s.Ins(0, 65, { 32.0f, 48.0f, 352.0f, 192.0f });
    s.Ins(0, 57, { 110, 192.0f, 192.0f, 0.0f });
    s.Ins(0, 122, { 6 });
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) });
    s.Ins(0, 96);
    s.Ins(0, 76, { 0 });
    s.Ins(0, 107, { 2 });
    s.Ins(0, 108, { Id::DhMain });
    s.Ins(0, 115, { 7200 });
    s.Ins(0, 116, { Id::DhMain });
    s.Ins(0, 113, { -1 });
    s.Ins(0, 114, { Id::DhMain });
    s.Ins(0, 135, { 0 });
    s.Ins(0, 81, { 0.0f, -12.0f, 0.0f });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 84, { 7 });
    s.Ins(0, 4, { -10012, 0 });
    s.Ins(30, 119, { 40 });
    s.Ins(30, 124, { 3 });
    s.Label(0);
    s.Ins(210, 35, { Id::CbBody, 0, 0.0f });
    s.Jump(220, 2, 210, 0);
}

// NC ecldata7 sub 107
void CbBody(Ecl& s)
{
    s.Ins(0, 122, { 10 }); // NC 17: function 10 with its own overlay
    s.Ins(0, 133);
    s.Ins(0, 4, { -10012, 0 });
    s.Ins(0, 35, { Id::CbDeclare, 0, 0.0f });
    s.Ins(0, 35, { Id::CbAttack, 0, 0.0f });
}

// NC ecldata7 sub 108
void CbDeclare(Ecl& s)
{
    s.Ins(0, 135, { 0 });
    s.Declare(0, CardNames[1]);
    s.Ins(0, 76, { 0 });
    s.Ins(0, 96);
    s.Ins(0, 84, { -1 });
    s.Ins(0, 105, { 1 });
    s.Ins(0, 104, { 1 });
    s.Ins(0, 81, { 0.0f, 0.0f, 0.0f });
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 160, 166, 166
    s.Ins(0, 112, { 0 });
    s.Ins(120, 105, { 1 });
    s.Ins(120, 4, { -10009, 40 });
    s.Ins(120, 106, { 5 });
    s.Ins(120, 97, { 160 }); // NC 166
    s.Ins(120, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 166, 166, 166
    s.Label(0);
    s.Ins(120, 118, { 17, 6, 0xff8080ffu });
    s.Jump(122, 3, 120, 0, -10009);
    s.Ins(122, 84, { 7 });
    s.Ins(122, 36);
}

// NC ecldata7 sub 109
void CbAttack(Ecl& s)
{
    s.Ins(0, 4, { -10010, 300 });
    s.Label(0);
    s.Ins(0, 97, { 160 }); // NC 170
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 170, 166, 166
    s.Ins(0, 4, { -10009, 10 });
    s.Ins(0, 20, { -10007, -10021.0f, 0.0f });
    s.Label(1);
    SpawnChild(s, 0, Id::CbFan, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(0, 23, { -10008, 3.1415927f, 5.0f });
    s.Ins(0, 20, { -10007, -10007.0f, -10008.0f });
    s.Ins(0, 26, { -10007 });
    s.Jump(0, 3, 0, 1, -10009);
    s.Ins(0, 4, { -10009, -10010 });
    s.Label(2);
    s.Jump(1, 3, 0, 2, -10009);
    s.Ins(1, 27, { -10010, 100 });
    s.Jump(1, 30, 1, 3);
    s.Ins(1, 14, { -10010, -10010, 40 });
    s.Label(3);
    s.Ins(41, 8, { -10006, 384.0f });
    SpawnChild(s, 41, Id::CbRain, -10006.0f, 0.0f, 0.0f, H(1200, -2), 10);
    s.Ins(101, 8, { -10006, 384.0f });
    SpawnChild(s, 101, Id::CbRain, -10006.0f, 0.0f, 0.0f, H(1200, -2), 10);
    s.Ins(161, 8, { -10006, 384.0f });
    SpawnChild(s, 161, Id::CbRain, -10006.0f, 0.0f, 0.0f, H(1200, -2), 10);
    s.Ins(221, 8, { -10006, 384.0f });
    SpawnChild(s, 221, Id::CbRain, -10006.0f, 0.0f, 0.0f, H(1200, -2), 10);
    s.Ins(281, 8, { -10006, 384.0f });
    SpawnChild(s, 281, Id::CbRain, -10006.0f, 0.0f, 0.0f, H(1200, -2), 10);
    s.Ins(401, 4, { -10009, 40 });
    s.Ins(401, 106, { 5 });
    s.Ins(401, 97, { 160 }); // NC 166
    s.Ins(401, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 166, 166, 166
    s.Label(4);
    s.Ins(401, 118, { 17, 6, 0xff8080ffu });
    s.Jump(403, 3, 401, 4, -10009);
    s.Jump(403, 2, 0, 0);
    s.Ins(9403, 1, { 0 });
}

// NC ecldata7 sub 110
void CbRain(Ecl& s)
{
    s.Ins(0, 132, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 117, { 0 });
    s.Ins(0, 97, { 160 }); // NC 167
    s.Ins(0, 108, { Id::Empty });
    s.Ins(0, 106, { 22 });
    s.Ins(0, 45, { -10021.0f, 4.0f });
    s.Ins(0, 70, { H(9, 0), 1, 1, 4.0f, 0.0f, -10021.0f, 0.0f, 514 });
    s.Ins(0, 4, { -10010, 1000 });
    FloatOp(s, 0, 20, -10101, -10100.0f, 0.0f);
    s.Label(0);
    s.Ins(0, 8, { -10006, 48.0f });
    Polar(s, 0, -10100.0f, -10006.0f);
    s.Ins(0, 82, { 2000, -1, -1, -1, 0.003f, -999.0f, 0.0f, 0.0f });
    s.Ins(0, 6, { -10002, 1 });
    s.Ins(0, 13, { -10002, -10002, 1 });
    SwapSide(s, 0, -10005);
    s.Ins(0, 70, { H(3, -10002), 1, 1, 0.0f, 0.0f, -10005.0f, 0.0f, 530 });
    SwapSide(s, 0, -10005);
    s.Ins(0, 23, { -10007, 3.1415927f, 20.0f });
    FloatOp(s, 0, 20, -10101, -10101.0f, -10007.0f);
    FloatOp(s, 0, 26, -10101, 0.0f, 0.0f);
    s.Jump(3, 3, 0, 0, -10010);
}

// NC ecldata7 sub 111
void CbFan(Ecl& s)
{
    s.Ins(0, 132, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 117, { 0 });
    s.Ins(0, 97, { 160 }); // NC 167
    s.Ins(0, 108, { Id::Empty });
    s.Ins(0, 106, { 22 });
    s.Ins(0, 45, { -10007.0f, 3.0f });
    s.Ins(0, 70, { H(9, 0), 1, 1, 4.0f, 0.0f, -10007.0f, 0.0f, 514 });
    s.Ins(0, 4, { -10010, 1000 });
    FloatOp(s, 0, 20, -10101, -10100.0f, 0.0f);
    s.Label(0);
    s.Ins(0, 8, { -10006, 40.0f });
    Polar(s, 0, -10100.0f, -10006.0f);
    s.Ins(0, 82, { 2000, -1, -1, -1, 0.002f, -999.0f, 0.0f, 0.0f });
    s.Ins(0, 6, { -10002, 1 });
    s.Ins(0, 13, { -10002, -10002, 1 });
    SwapSide(s, 0, -10005);
    s.Ins(0, 70, { H(3, -10002), 1, 1, 0.0f, 0.0f, -10005.0f, 0.0f, 530 });
    SwapSide(s, 0, -10005);
    FloatOp(s, 0, 20, -10101, -10101.0f, -10100.0f);
    FloatOp(s, 0, 26, -10101, 0.0f, 0.0f);
    s.Jump(3, 3, 0, 0, -10010);
}

// NC ecldata7 sub 112
void DhMain(Ecl& s)
{
    s.Ins(0, 126, { 0 });
    s.Ins(0, 94);
    s.Ins(0, 111, { 6000 });
    s.Ins(0, 132, { 0 });
    s.Ins(0, 104, { 1 });
    s.Ins(0, 117, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 100, { 258 });
    s.Ins(0, 65, { 32.0f, 48.0f, 352.0f, 224.0f });
    s.Ins(0, 57, { 110, 192.0f, 170.0f, 0.0f });
    s.Ins(0, 122, { 6 });
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) });
    s.Ins(0, 96);
    s.Ins(0, 76, { 0 });
    s.Ins(0, 107, { 3 });
    s.Ins(0, 108, { Id::Defeat });
    s.Ins(0, 115, { 9000 });
    s.Ins(0, 116, { Id::Defeat });
    s.Ins(0, 113, { -1 });
    s.Ins(0, 114, { Id::Defeat });
    s.Ins(0, 135, { 0 });
    s.Ins(0, 81, { 0.0f, -12.0f, 0.0f });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 84, { 7 });
    s.Ins(0, 4, { -10012, 0 });
    s.Ins(30, 119, { 40 });
    s.Label(0);
    s.Ins(210, 35, { Id::DhBody, 0, 0.0f });
    s.Jump(220, 2, 210, 0);
}

// NC ecldata7 sub 113
void DhBody(Ecl& s)
{
    s.Ins(0, 133);
    s.Ins(0, 4, { -10012, 0 });
    s.Ins(0, 35, { Id::DhDeclare, 0, 0.0f });
    s.Ins(0, 35, { Id::DhAttack, 0, 0.0f });
}

// NC ecldata7 sub 114
void DhDeclare(Ecl& s)
{
    s.Ins(0, 135, { 0 });
    s.Declare(0, CardNames[2]);
    s.Ins(0, 76, { 0 });
    s.Ins(0, 96);
    s.Ins(0, 84, { -1 });
    s.Ins(0, 105, { 1 });
    s.Ins(0, 104, { 1 });
    s.Ins(0, 81, { 0.0f, 0.0f, 0.0f });
    s.Ins(0, 98, { H(160, 163), H(164, 161), H(162, 0) }); // NC 160, 166, 166
    s.Ins(0, 112, { 0 });
    s.Ins(60, 97, { 160 }); // NC 176
    s.Ins(120, 105, { 1 });
    s.Ins(120, 36);
}

// NC ecldata7 sub 115
void DhAttack(Ecl& s)
{
    s.Ins(0, 122, { 10 }); // NC 19: function 10 with its own overlay
    s.Ins(0, 4, { -10009, 40 });
    s.Ins(0, 106, { 5 });
    s.Label(0);
    s.Ins(0, 118, { 17, 6, 0xff8080ffu });
    s.Jump(2, 3, 0, 0, -10009);
    // ins_121(18): New Classic resets its renderer state; nothing to do here.
    s.Ins(2, 20, { -10007, -10016.0f, 32.0f });
    s.Ins(2, 5, { -10008, 0.0f });
    SpawnChild(s, 2, Id::DhLeft, -10015.0f, -10007.0f, 0.0f, H(1200, -2), 10);
    SpawnChild(s, 2, Id::DhRight, -10015.0f, -10007.0f, 0.0f, H(1200, -2), 10);
    s.Label(1);
    s.Ins(602, 4, { -10009, 30 });
    s.Ins(602, 106, { 5 });
    s.Label(2);
    s.Ins(602, 118, { 17, 6, 0xff8080ffu });
    s.Jump(604, 3, 602, 2, -10009);
    // ins_121(18): New Classic resets its renderer state; nothing to do here.
    s.Ins(604, 8, { -10006, 24.0f });
    s.Ins(604, 21, { -10006, -10006.0f, 12.0f });
    s.Ins(604, 8, { -10007, 24.0f });
    s.Ins(604, 21, { -10007, -10007.0f, 12.0f });
    s.Ins(604, 20, { -10006, -10006.0f, -10015.0f });
    s.Ins(604, 20, { -10007, -10007.0f, -10016.0f });
    s.Ins(604, 20, { -10007, -10007.0f, 32.0f });
    FloatOp(s, 604, 23, -10008, -10100.0f, 30.0f);
    SpawnChild(s, 604, Id::DhLeft, -10006.0f, -10007.0f, 0.0f, H(1200, -2), 10);
    SpawnChild(s, 604, Id::DhRight, -10006.0f, -10007.0f, 0.0f, H(1200, -2), 10);
    s.Ins(604, 14, { -10003, -10003, 60 });
    s.Label(3);
    s.Jump(605, 3, 604, 3, -10003);
    s.Jump(605, 2, 602, 1);
    s.Ins(9605, 1, { 0 });
}

// NC ecldata7 sub 116
void DhLeft(Ecl& s)
{
    s.Ins(0, 132, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 117, { 0 });
    s.Ins(0, 97, { 160 }); // NC 167
    s.Ins(0, 108, { Id::Empty });
    s.Ins(0, 21, { -10007, -10021.0f, 3.1415927f });
    s.Ins(0, 20, { -10006, -10021.0f, 0.0f });
    s.Ins(0, 20, { -10007, -10007.0f, -10008.0f });
    s.Ins(0, 20, { -10006, -10006.0f, -10008.0f });
    FloatOp(s, 0, 23, -10101, -3.1415927f, 14.0f);
    s.Ins(0, 4, { -10009, 6 });
    s.Label(0);
    SpawnChild(s, 0, Id::DhShot, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(0, 20, { -10007, -10007.0f, 0.6545f });
    s.Ins(0, 26, { -10007 });
    FloatOp(s, 0, 22, -10101, -10101.0f, 1.0f);
    s.Ins(0, 4, { -10003, -10002 });
    s.Label(1);
    s.Jump(1, 3, 0, 1, -10003);
    s.Jump(1, 3, 0, 0, -10009);
}

// NC ecldata7 sub 117
void DhRight(Ecl& s)
{
    s.Ins(0, 132, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 117, { 0 });
    s.Ins(0, 97, { 160 }); // NC 167
    s.Ins(0, 108, { Id::Empty });
    s.Ins(0, 21, { -10007, -10021.0f, 3.1415927f });
    s.Ins(0, 20, { -10006, -10021.0f, 0.0f });
    FloatOp(s, 0, 23, -10101, 3.1415927f, 14.0f);
    s.Ins(0, 20, { -10007, -10007.0f, -10008.0f });
    s.Ins(0, 20, { -10006, -10006.0f, -10008.0f });
    s.Ins(0, 4, { -10009, 6 });
    s.Label(0);
    SpawnChild(s, 0, Id::DhShot, -10015.0f, -10016.0f, 0.0f, H(1200, -2), 10);
    s.Ins(0, 21, { -10007, -10007.0f, 0.6545f });
    s.Ins(0, 26, { -10007 });
    FloatOp(s, 0, 22, -10101, -10101.0f, 1.0f);
    s.Ins(0, 4, { -10003, -10002 });
    s.Label(1);
    s.Jump(1, 3, 0, 1, -10003);
    s.Jump(1, 3, 0, 0, -10009);
}

// NC ecldata7 sub 118
void DhShot(Ecl& s)
{
    s.Ins(0, 132, { 1 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 117, { 0 });
    s.Ins(0, 97, { 160 }); // NC 167
    s.Ins(0, 108, { Id::Empty });
    s.Ins(0, 106, { 22 });
    s.Ins(0, 45, { -10007.0f, 1.0f });
    s.Ins(0, 70, { H(6, 1), 1, 1, 1.0f, 0.0f, -10007.0f, 0.0f, 514 });
    s.Ins(1, 84, { -1 });
    s.Ins(1, 4, { -10002, 2 });
    s.Label(0);
    Polar(s, 1, -10006.0f, 24.0f);
    FloatOp(s, 1, 23, -10007, -10100.0f, 100.0f);
    s.Ins(1, 20, { -10007, -10007.0f, -10006.0f });
    s.Ins(1, 82, { -10004, -1, -1, -1, -10005.0f, -999.0f, 0.0f, 0.0f });
    s.Ins(1, 23, { -10008, 3.1415927f, 8.0f });
    s.Ins(1, 68, { H(5, -10002), 1, 1, 0.0f, 1.0f, -10007.0f, -10008.0f, 530 });
    s.Ins(1, 14, { -10002, 5, -10002 });
    FloatOp(s, 1, 20, -10006, -10006.0f, -10101.0f);
    s.Ins(1, 26, { -10006 });
    s.Jump(7, 2, 1, 0);
}

// NC ecldata7 sub 119
void Defeat(Ecl& s)
{
    s.Ins(0, 117, { 1 });
    s.Ins(0, 47, { 0.0f });
    s.Ins(0, 104, { 0 });
    s.Ins(0, 105, { 0 });
    s.Ins(0, 50, { -3.1415927f, 3.1415927f });
    s.Ins(0, 47, { 0.6f });
    s.Ins(0, 61, { 60 });
    s.Ins(0, 115, { -1 });
    s.Ins(0, 113, { -1 });
    s.Ins(0, 122, { -1 });
    s.Ins(0, 4, { -10009, 6 });
    s.Label(0);
    s.Ins(2, 118, { 3, 2, 0xffffffffu });
    s.Ins(4, 118, { 3, 2, 0xffff8080u });
    s.Ins(6, 118, { 3, 2, 0xff80ff80u });
    s.Ins(8, 118, { 3, 2, 0xff8080ffu });
    s.Ins(10, 118, { 3, 2, 0xffffff80u });
    s.Ins(10, 106, { 7 });
    s.Jump(10, 3, 0, 0, -10009);
    s.Ins(10, 106, { 18 });
    s.Ins(10, 94);
    s.Ins(10, 108, { Id::Empty });
    s.Ins(10, 111, { 0 });
    s.Ins(10, 96);
    s.Ins(3010, 1, { 0 });
}

// The phantom starts with its variables at 0; Flandre's are cleared first.
void ClearVariables(Ecl& s)
{
    for (int var : { -10001, -10002, -10003, -10004, -10009, -10010, -10011, -10012 })
        s.Ins(0, 4, { var, 0 });
    for (int var : { -10005, -10006, -10007, -10008 })
        s.Ins(0, 5, { var, 0.0f });
}
void FwEntry(Ecl& s)
{
    ClearVariables(s);
    FwMain(s);
}
void CbEntry(Ecl& s)
{
    ClearVariables(s);
    CbMain(s);
}
void DhEntry(Ecl& s)
{
    ClearVariables(s);
    DhMain(s);
}

constexpr Builder Subs[SubCount] = {
    FwMain, FwBody, FwDeclare, FwAttack, FwShot,
    CbMain, CbBody, CbDeclare, CbAttack, CbRain, CbFan,
    DhMain, DhBody, DhDeclare, DhAttack, DhLeft, DhRight, DhShot,
    Defeat, Empty
};

bool Active();

// --- The extension function --------------------------------------------------
using ExInsn = void(__cdecl*)(Enemy*, EclRawInstr*);
ExInsn originalExt = nullptr;
// 1.02h: the ECL variable lookup (enemy, &id, &type) -> pointer, the float
// argument lookup (enemy, &value, &type) -> pointer, and EnemyManager::SpawnEnemy.
constexpr uintptr_t GET_VAR = 0x40afb0, GET_FLOAT = 0x40b380, SPAWN_ENEMY = 0x411390;
static_assert(offsetof(Enemy, currentContext) == 0x990 && offsetof(Enemy, shootOffset) == 0xca0);
static_assert(offsetof(EnemyEclContext, var0) == 0x14 && offsetof(EnemyEclContext, var7) == 0x40);

float& Side(Enemy* enemy) { return enemy->savedContextStack[7].float0; }
float RandomAngle() { return Random01() * 2.0f * Pi - Pi; }
float Read(Enemy* enemy, uint32_t bits)
{
    float value = std::bit_cast<float>(bits);
    if (value == float(RandomAngleVar))
        return RandomAngle();
    if (value == float(SideVar))
        return Side(enemy);
    return *asm_call<GET_FLOAT, Cdecl, float*>(enemy, &value, (int*)nullptr);
}
float* Var(Enemy* enemy, int32_t id)
{
    if (id == SideVar)
        return &Side(enemy);
    int type = 0;
    return asm_call<GET_VAR, Cdecl, float*>(enemy, &id, &type);
}
float NormalizeAngle(float angle)
{
    while (angle > Pi)
        angle -= 2.0f * Pi;
    while (angle < -Pi)
        angle += 2.0f * Pi;
    return angle;
}

// i0-i3, f0-f3 and i4-i7, contiguous in the context, and -10101.
struct Variables {
    int32_t words[12];
    float side;
};
Variables Get(Enemy* enemy)
{
    Variables v;
    std::memcpy(v.words, &enemy->currentContext.var0, sizeof(v.words));
    v.side = Side(enemy);
    return v;
}
void Set(Enemy* enemy, const Variables& v)
{
    std::memcpy(&enemy->currentContext.var0, v.words, sizeof(v.words));
    Side(enemy) = v.side;
}

void __cdecl Extension(Enemy* enemy, EclRawInstr* instr)
{
    auto args = (const uint32_t*)((const uint8_t*)instr + 12);
    if (instr->offsetToNext < 24 || args[1] != ExtMagic || !Active()) {
        if (originalExt)
            originalExt(enemy, instr);
        return;
    }
    switch (args[2]) {
    case ExtSpawn: {
        // Op 95, with the new enemy starting from this one's variables.
        Float3 pos { Read(enemy, args[4]), Read(enemy, args[5]), Read(enemy, args[6]) };
        Enemy* templ = &ENEMY_MANAGER->enemyTemplate;
        Variables saved = Get(templ);
        Set(templ, Get(enemy));
        asm_call<SPAWN_ENEMY, Thiscall>(ENEMY_MANAGER, int(args[3]), &pos, int(int16_t(args[7])), int(int16_t(args[7] >> 16)), int(args[8]));
        Set(templ, saved);
        break;
    }
    case ExtPolar: {
        float angle = Read(enemy, args[3]), radius = Read(enemy, args[4]);
        enemy->shootOffset = { std::cos(angle) * radius, std::sin(angle) * radius, 0.0f };
        break;
    }
    case ExtFloat: {
        int opcode = int(args[3]);
        float* dest = Var(enemy, int32_t(args[4]));
        float a = Read(enemy, args[5]), b = Read(enemy, args[6]);
        switch (opcode) {
        case 20: *dest = a + b; break;
        case 21: *dest = a - b; break;
        case 22: *dest = a * b; break;
        case 23: *dest = a / b; break;
        case 26: *dest = NormalizeAngle(*dest); break;
        default: break;
        }
        break;
    }
    case ExtSwap:
        std::swap(*Var(enemy, int32_t(args[3])), Side(enemy));
        break;
    default:
        break;
    }
}

// Put the extension in its ins_121 slot, once.
void Prepare()
{
    auto exTable = (ExInsn*)EX_INSN_TABLE;
    if (exTable[ExtSlot] != Extension) {
        originalExt = exTable[ExtSlot];
        exTable[ExtSlot] = Extension;
    }
}

const ScriptSet Cards { BaseSubs, Subs, Prepare };
const ScriptCard FragileWing { Cards, FwEntry };
const ScriptCard CreepingBloodstain { Cards, CbEntry };
const ScriptCard DanmakuHeart { Cards, DhEntry };

bool Active()
{
    auto spell = Current();
    return spell && spell->script && &spell->script->set == &Cards;
}

}
