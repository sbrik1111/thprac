#pragma once
#include <cstddef>
#include <cstdint>
// One module serves both Steam x64 builds: New Classic (th06nc.exe) and
// Classic (th06c.exe). The bridge and the module check the full EXE SHA-256,
// then the module selects the matching address profile below.
namespace THPrac::TH06NC {
enum class Variant : int { NewClassic = 0, Classic = 1 };
inline Variant gameVariant = Variant::NewClassic;
inline bool IsClassic() { return gameVariant == Variant::Classic; }
}
// All addresses are RVAs. Defaults: th06nc 1.03 (Steam build 27253772, 2026-12-10 patch).
// That build keeps a second copy of the game logic ("sim_v10F") for replays
// recorded before it; thprac hooks the current one ("sim_current").
// An RVA of 0 marks something the running build does not have.
namespace THPrac::TH06NC::Rva {
inline uintptr_t GameInit=0x767c0;
inline uintptr_t GameUpdate=0x75cd0;
// Classic only: GameManager's deleted callback, used to keep the BGM across a retry.
inline uintptr_t GameDeleted=0;
inline uintptr_t PlayerUpdate=0x846d0;
inline uintptr_t EnemyUpdate=0x81020;
inline uintptr_t EclUpdate=0x87d80;
inline uintptr_t FinalSpellRage=0x99ce0;
inline uintptr_t MenuUpdate=0x2bff0;
// NC only: practice stage select -> confirm screen. Classic starts from its stage select.
inline uintptr_t MenuTransition=0x324a0;
// Classic only: the native "start game" used by its menus (sets lives/bombs, next state 2).
inline uintptr_t StartGame=0;
inline uintptr_t PlayBgm=0x5dad0;
inline uintptr_t StopSound=0x119bc0;
inline uintptr_t PlaySound=0x114e80;
inline uintptr_t BgmHandle=0x48db8c;
inline uintptr_t BgmLoop=0x48db9d;
inline uintptr_t WriteFile=0x1f880;
inline uintptr_t SupervisorUpdate=0x5ae50;
inline uintptr_t LoadAnm=0x70a40;
// Result screen added callback. Both builds skip the replay-save question after practice.
inline uintptr_t ResultInit=0x56960;
// Replay playback calc callback: overwrites the low 10 input bits with recorded input.
inline uintptr_t ReplayInput=0x4dc70;
// imm8 of "cmp <reg>,7" in the calc loop (extra replay frames per rendered frame),
// followed by its "jl" back to the loop head: rel8 (ReplaySkipBack) or, with
// ReplaySkipLong, rel32 (ReplaySkipBack is its low byte).
inline uintptr_t ReplaySkipLimit=0x2a104;
inline uint8_t ReplaySkipRegister=0xff, ReplaySkipBack=0x55;
inline bool ReplaySkipLong=true;
// ReplayManager::SaveReplay(unused, path, name[, keepManager]). Classic has no keep flag.
inline uintptr_t SaveReplay=0x4ea10;
// Classic only: the game's CRT malloc/free (replay blocks it frees itself).
inline uintptr_t Malloc=0, Free=0;
// NC only. The menus (e.g. the native replay start, 0x320f0) fill the launch
// parameters; the supervisor copies them into the GameManager at every game
// start and replay retry, so writes to the GameManager fields before that are lost.
inline uintptr_t LaunchParams=0xc159d0;
// The simulation version recorded into new replays (the one thprac hooks).
inline uint16_t ReplaySimulation=0x110;
// The screen fader object, its brightness level and its state.
inline uintptr_t Fader=0xf785f8;
inline size_t FaderLevel=0x24, FaderState=0x2c;
inline uintptr_t ExtendScores=0x39db88;
inline uintptr_t NativeRanks=0x39dba0;
inline uintptr_t NativeRankStride=4;
inline uintptr_t WaitFactor=0x3a4378;
inline uintptr_t Misses=0x48f2f0;
inline uintptr_t BombsUsed=0x48f2f4;
inline uintptr_t Character=0x48f310;
inline uintptr_t Shot=0x48f311;
inline uintptr_t Stage=0x48f314;
inline uintptr_t Power=0x48f318;
inline uintptr_t Replay=0x48f31a;
// Scores are 64-bit on NC, 32-bit on Classic.
inline uintptr_t DisplayScore=0x48f320;
inline uintptr_t Score=0x48f328;
inline bool Score32=false;
inline uintptr_t Paused=0x48f340;
inline uintptr_t GameOver=0x48f341;
inline uintptr_t Practice=0x48f344;
inline uintptr_t SpellPractice=0x48f345;
// Classic only: title demo playback (also gates the BGM in GameInit/GameDeleted).
inline uintptr_t Demo=0;
inline uintptr_t StagePoint=0x48f34a;
inline uintptr_t Point=0x48f34c;
inline uintptr_t Difficulty=0x48f350;
inline uintptr_t StageGraze=0x48f35c;
inline uintptr_t Graze=0x48f360;
inline uintptr_t Lives=0x48f37c;
inline uintptr_t Bombs=0x48f37d;
inline uintptr_t Extends=0x48f37e;
inline uintptr_t ReplayPath=0x48f37f;
inline uintptr_t Rank=0x48f498;
// Classic only: rank clamps; a custom rank fixes both to the chosen value.
inline uintptr_t MaxRank=0, MinRank=0;
inline uintptr_t StageData=0x48f0f8;
inline uintptr_t ReplayManager=0xc15b20;
inline uintptr_t RandomCount=0xc15c80;
inline uintptr_t RandomSeed=0xc15c84;
inline uintptr_t InputRepeat=0xc15b28;
inline uintptr_t Input=0xc15b40;
inline uintptr_t PreviousInput=0xc15b44;
// Frames the current input has been held, next to InputRepeat.
inline uintptr_t InputHeld=0xc15b3c;
inline uintptr_t KeepBgm=0xc455bf;
inline uintptr_t TimelineFrame=0xd5365c;
inline uintptr_t NextState=0x48e1a0;
inline uintptr_t CurrentState=0x48e19c;
inline uintptr_t CounterFrequency=0xf78308;
inline uintptr_t FramePeriod=0xf78310;
inline uintptr_t Fps=0xf78318;
inline uintptr_t HalfWait=0xf78328;
inline uintptr_t ResetFrameTimer=0xf78330;
inline uintptr_t EclFile=0xc15d00;
// NC only, for the ported Extra spell: the ECL sub pointer table (one pointer
// per sub id), BulletManager and its 64 lasers, SpawnBulletPattern(manager,
// shooter), SpawnLaserPattern(manager, shooter) -> Laser*, the
// bullets-to-points cancel (manager, items), the current spell card bonus and
// the SE mute flag checked before queueing a sound.
inline uintptr_t EclSubTable=0xc15d08;
inline uintptr_t BulletManager=0x48f620, Lasers=0x584638;
inline uintptr_t SpawnBullets=0x7cfa0, SpawnLaser=0x7dd10, CancelBullets=0x7c790;
inline uintptr_t SpellBonus=0xd53680, SeMute=0x48dbb4;
inline uintptr_t Gui=0xc15cd8;
inline uintptr_t Player=0x594840;
// Replay snapshots: the game's own state (managers, bullets, enemies, items, player,
// RNG, input). DXLib, the sound player, menus and the supervisor stay live,
// as do the tutorial state (0x48e250), the main menu (0xc2a270) and the
// legacy replay simulation's copy of the game state (0x59eb00, 0xddfab0).
inline uintptr_t RewindBlocks[4][2]={{0x47af40,0x48ddc0},{0x48ef90,0x59eb00},{0xc15850,0xc2a290},{0xc455be,0xddfab0}};
// BGM/SE handles and the SE queue.
inline uintptr_t SoundLo=0x48db80, SoundHi=0x48ddc0;
inline uintptr_t CalcChainHead=0x48d230, DrawChainHead=0x48d1f0;
// NC: SoundPlayer::PlaySounds plays the SE queued during a calc. Classic
// inlines it into the calc chain, so its DXLib PlaySoundMem is muted instead.
inline uintptr_t PlaySounds=0x5ab30, SeQueue=0x48db90;
inline uintptr_t PlaySoundMem=0;
// DXLib D3D11 display state, mapped from NC's original resize path.
inline uintptr_t CalcChain=0x26730;
inline uintptr_t SetRenderTarget=0x294d60;
inline uintptr_t ReleaseBackbuffer=0x2a5b30;
inline uintptr_t SwapChain=0xaec2c0;
inline uintptr_t SwapChainDesc=0xaec2c8;
inline uintptr_t Output=0xaec320;
inline uintptr_t Output1=0xaec328;
inline uintptr_t Backbuffer=0xaec388;
inline uintptr_t BackbufferDesc=0xaec390;
inline uintptr_t BackbufferSource=0xaec3c0;
inline uintptr_t BackbufferTarget=0xaec3c8;
inline uintptr_t CachedRenderTargets=0xb2ce78;
inline uintptr_t AlternatePresent1=0x7116f4;
inline uintptr_t AlternatePresent2=0x7116f8;
}
// NC launch parameters (Rva::LaunchParams): the menus select into them and the
// game copies them into the GameManager when it starts. Ints unless noted.
namespace THPrac::TH06NC::LaunchParam {
inline constexpr size_t Difficulty=0x04, Character=0x08, Shot=0x0c, Stage=0x10, Lives=0x14, Bombs=0x18;
inline constexpr size_t Replay=0x1c, UnlimitedLives=0x20, Practice=0x28, SpellPractice=0x2c;
inline constexpr size_t ReplayStartStage=0x34;
// Replay path (char[0xff]) and the replay's simulation version (uint16).
inline constexpr size_t Path=0x38, PathSize=0xff, Simulation=0x138;
}
// Structure offsets and native state numbers that differ between the builds.
namespace THPrac::TH06NC::Off {
inline size_t SupervisorState=0x1dc, SupervisorNext=0x1e0;
inline size_t MenuState=0x174c4, MenuTimer=0x9db8;
// NC only: menu flags checked when the practice stage select is confirmed
// (practice mode, spell practice), the practice confirm screen state, and
// the state that enters the game after the fade-out.
inline size_t MenuPracticeFlag=0x174f1, MenuSpellFlag=0x174f3;
inline int MenuPracticeConfirm=0x19, MenuEnterGame=0x1b;
// NC only: replay manager (recording) fields: header pointer, first stage end
// pointer, and the header's first stage data pointer.
inline size_t ReplayHeader=0x68, ReplayStageEnds=0x30, ReplayHeaderStages=0x60;
// Classic: the stage cursor of its practice stage select.
inline size_t MenuCursor=0x28;
inline int MenuMain=3, MenuReplayList=0x12, MenuReplayStages=0x13;
// Classic only: practice stage select, and the frame from which it accepts input.
inline int MenuPracticeStages=-1, MenuPracticeReady=0x1e;
inline size_t PlayerState=0x7898, PlayerInvulnerable=0x7858, PlayerTimer=0x7854, PlayerDeathTimer=0x773c;
inline size_t PlayerFlags=0x798c, PlayerColor=0x79b4, PlayerScaleX=0x79ac, PlayerScaleY=0x79b0;
inline size_t EnemyStride=0x10b0, EnemyFlags=0xbc, EnemyFlags2=0xbd;
inline size_t EnemyLifeCallback=0xa0, EnemyLifeSub=0xa4, EnemyTimerCallback=0xc54, EnemyTimerSub=0xc58;
inline size_t EnemyPosition=0xb0, EnemyLife=0x234, EnemyAnm=0x80;
// Stage-name VM in the GUI implementation object.
inline size_t GuiTitle=0x960;
// Result screen: state, its frame counter, and the replay name (8 chars + NUL).
inline size_t ResultState=0x9e94, ResultTimer=0x4450, ResultName=0x9e88;
}
namespace THPrac::TH06NC {
// Steam Classic (th06c.exe, build 25306839, 2026-09-24).
inline void UseClassic() {
    gameVariant=Variant::Classic;
    namespace R=Rva;
    R::GameInit=0x242d0; R::GameUpdate=0x23950; R::GameDeleted=0x254d0;
    R::PlayerUpdate=0x4a4b0; R::EnemyUpdate=0x20780; R::EclUpdate=0xff30; R::FinalSpellRage=0x1ef60;
    R::MenuUpdate=0x2ccf0; R::MenuTransition=0; R::StartGame=0x2cc00;
    R::PlayBgm=0x59c40; R::StopSound=0xacb70; R::PlaySound=0xa7e60;
    R::BgmHandle=0x3eea3c; R::BgmLoop=0x3eea4d; R::WriteFile=0x226f0; R::SupervisorUpdate=0x58330;
    R::LoadAnm=0x1f10; R::ResultInit=0x544a0; R::ReplayInput=0x4d8c0;
    R::ReplaySkipLimit=0x25957; R::ReplaySkipRegister=0xfb; R::ReplaySkipBack=0xa6; R::ReplaySkipLong=false;
    R::SaveReplay=0x4dc70; R::Malloc=0x28f790; R::Free=0x28f780;
    R::LaunchParams=0; R::ReplaySimulation=0; R::Fader=0;
    R::ExtendScores=0x30a130; R::NativeRanks=0x3e0010; R::NativeRankStride=12; R::WaitFactor=0x30dfe8;
    R::Misses=0x3ed010; R::BombsUsed=0x3ed014; R::Character=0x3ed02c; R::Shot=0x3ed02d;
    R::Stage=0x3ed030; R::Power=0x3ed034; R::Replay=0x3ed7b8;
    R::DisplayScore=0x3ed7bc; R::Score=0x3ed7c0; R::Score32=true;
    R::Paused=0x3ed7cc; R::GameOver=0x3ed7cd; R::Practice=0x3ed7d0; R::SpellPractice=0; R::Demo=0x3ed7d1;
    R::StagePoint=0x3ed7d4; R::Point=0x3ed7d6; R::Difficulty=0x3ed7d8;
    R::StageGraze=0x3ee7e0; R::Graze=0x3ee7e4; R::Lives=0x3ee804; R::Bombs=0x3ee805; R::Extends=0x3ee806;
    R::ReplayPath=0x3ee86c; R::Rank=0x3ee980; R::MaxRank=0x3ee984; R::MinRank=0x3ee988;
    R::StageData=0x3eefd8; R::ReplayManager=0x955380; R::RandomCount=0x955388; R::RandomSeed=0x95538c;
    R::Input=0x955390; R::PreviousInput=0x955394; R::InputRepeat=0x955398; R::InputHeld=0x9553ac;
    R::KeepBgm=0; R::TimelineFrame=0xb7c1bc;
    R::CurrentState=0xbc28a8; R::NextState=0xbc28ac;
    R::CounterFrequency=0xbc2a98; R::FramePeriod=0xbc2aa0; R::Fps=0xbc2aa8; R::HalfWait=0xbc2ab8; R::ResetFrameTimer=0xbc2ac0;
    R::EclFile=0x955300; R::Gui=0x955358; R::Player=0xbb89f0;
    R::EclSubTable=0; R::BulletManager=0; R::Lasers=0;
    R::SpawnBullets=0; R::SpawnLaser=0; R::CancelBullets=0; R::SpellBonus=0; R::SeMute=0;
    // Game state blocks, leaving out the async file writer (0xb7d200), the
    // main menu object (0xba73c0) and the supervisor (0xbc2580).
    const uintptr_t blocks[4][2]={{0x3dfc20,0x3ef550},{0x955180,0xb7d200},{0xb7d260,0xba73c0},{0xbb89e8,0xbc2580}};
    for(int i=0;i<4;++i){R::RewindBlocks[i][0]=blocks[i][0];R::RewindBlocks[i][1]=blocks[i][1];}
    R::SoundLo=0x3eea30; R::SoundHi=0x3eee70; R::CalcChainHead=0x3ec5f0; R::DrawChainHead=0x3ec5b0;
    R::PlaySounds=0; R::SeQueue=0x3eea40; R::PlaySoundMem=0xa7e60;
    R::CalcChain=0x256b0; R::SetRenderTarget=0x222f20; R::ReleaseBackbuffer=0x235310;
    R::SwapChain=0x7e38b0; R::SwapChainDesc=0x7e38b8; R::Output=0x7e3900; R::Output1=0x7e3908;
    R::Backbuffer=0x7e3968; R::BackbufferDesc=0x7e3970; R::BackbufferSource=0x7e39a0; R::BackbufferTarget=0x7e39a8;
    R::CachedRenderTargets=0x823460; R::AlternatePresent1=0x451fd4; R::AlternatePresent2=0x451fd8;
    namespace O=Off;
    O::SupervisorState=0x328; O::SupervisorNext=0x32c;
    O::MenuState=0x11608; O::MenuTimer=0x9450; O::MenuCursor=0x28;
    O::MenuMain=2; O::MenuReplayList=15; O::MenuReplayStages=-1; O::MenuPracticeStages=19; O::MenuPracticeReady=0x1e;
    O::PlayerState=0x73b8; O::PlayerInvulnerable=0x7378; O::PlayerTimer=0x7374; O::PlayerDeathTimer=0x7254;
    O::PlayerFlags=0x74a4; O::PlayerColor=0x74cc; O::PlayerScaleX=0x74c4; O::PlayerScaleY=0x74c8;
    O::EnemyStride=0xfd0; O::EnemyFlags=0xb4; O::EnemyFlags2=0xb5;
    O::EnemyLifeCallback=0x98; O::EnemyLifeSub=0x9c; O::EnemyTimerCallback=0xbb4; O::EnemyTimerSub=0xbb8;
    O::EnemyPosition=0xa8; O::EnemyLife=0x21c; O::EnemyAnm=0x78;
    O::GuiTitle=0x390;
    O::ResultState=0x5194; O::ResultTimer=0x3998; O::ResultName=0x5188;
}
}
