#pragma once
#include "practice_param.h"
#include "addresses.h"
#include "sections.h"
#include <Windows.h>
#include <vector>
namespace THPrac::TH06NC {
extern uintptr_t imageBase;
extern THPracParam thPracParam;
int MenuStage();
int MenuDifficulty();
int MenuShot();
int NativeRank(int difficulty);
int PracticeLanguage();
bool InstallOverlay(bool lowLatency = false);
void OpenPractice();
void ClosePractice();
bool PracticeIsOpen();
// Called on the game thread. 0 = pending, 1 = confirm, 2 = cancel.
int TakePracticeAction();
void DrawPractice();
bool ApplyEcl();
int EclFailureOffset();
bool EclNeedsBossAssets();
int NativeTimelineFrame(int stage,int oldTime);
// UFO's Extra last spell ported into the Extra boss (practice section 74).
bool InstallGenzanmiBow();
void UpdateGenzanmiBow(void* manager);
bool PracticeActive();
bool PauseAvailable();
// 0 = normal, 1 = fast-forwarding, 2 = playing live.
int ReplayTakeoverState();
uint32_t PracticeFlags();
void RequestPracticeRestart();
int PracticeFps();
void SetPracticeFps(int fps);
bool TrackerShown();
int TrackerMisses();
int TrackerBombs();
bool AutoRetry();
void SetAutoRetry(bool enabled);
bool RetryOnClear();
void SetRetryOnClear(bool enabled);
// Hold Skip to rewind, while watching a replay only.
bool ReplayRewind();
void SetReplayRewind(bool enabled);
int ReplayRewindState();
bool NoMoreMissNotice();
bool AutoSaveReplay();
void SetAutoSaveReplay(bool enabled);
// 0 = none, 1 = saved, 2 = save failed. Shown for a few seconds.
int ReplaySaveNotice();
// AutoMiss replays listed from the replay menu, newest first.
struct AutoMissInfo { int stage, section, difficulty, shot, frame; char date[24]; };
bool AutoMissHint();
bool AutoMissOpen();
// 0 = replay selected, 1 = delete button selected, 2 = confirming the delete.
int AutoMissDeleteState();
const std::vector<AutoMissInfo>& AutoMissEntries(int& selected);
// Session clears, session attempts, total clears, total attempts.
bool TrackerClearRate(uint32_t rate[4]);
void ToggleQuickMenu();
void ToggleAdvancedMenu();
// In a replay the menu offers takeover, or a retry from the takeover point once taken over.
void OpenPause(bool replay=false,bool takenOver=false);
void ClosePause();
int TakePauseAction();
}
