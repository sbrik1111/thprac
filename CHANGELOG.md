# Changelog

## 1.5.0 — 2026-12-15

- Original EoSD: practice ports of HSiFS's "Hidden Breezy Cherry Blossom" and "Hidden Perfect Summer Ice", ISC's "Fitful Nightmare" and New Classic's three Extra spells.
- New Classic: fix the Grudge Bow BGM option playing the wrong track.
- Rewind a replay by holding Shot + Skip. Replays only: not in live play or after taking over.
- vpatch / OpenInputLagPatch: the replay speed keys move to S (slow) and Q (fast) only while playing live from a replay or rewinding.

## 1.4.1 — 2026-12-11

- Support the 2026-12-10 New Classic update (build 27253772). Build 25306795 is no longer supported.
- Replays recorded before the update play as plain replays, without their practice settings, and are no longer listed as AutoMiss replays.

## 1.4.0 — 2026-12-08

- Add a practice port of UFO's Grudge Bow "The Bow of Genzanmi Yorimasa" (P1–P4, Rage) to New Classic and original EoSD.

## 1.3.0 — 2026-11-25

- Original EoSD and UFO: add the New Classic practice features (retry on hit / section clear, clear rates, replay takeover, "Back 5 seconds", "5 s before next miss", AutoMiss replays). UFO replay seeking needs the game started from thprac.
- vpatch / OpenInputLagPatch no longer slow down or speed up play taken over from a replay.
- Japanese UI: fix the AutoMiss list's arrow and stage column.

## 1.2.0 — 2026-11-22

- Support the Steam Classic edition (th06c.exe) with the same practice features as New Classic ("TH06C" in the launcher).
- Fix two launcher windows opening with "Run thprac as administrator".

## 1.1.1 — 2026-09-25

- Support the 2026-09-24 New Classic update (build 25306795).
- Pause menu: Retry first; "Retry on hit" and "Retry on section clear" options.
- Replays: "Take over here", "Retry from takeover", "Back 5 seconds" and "5 s before next miss".
- "Save replay on miss" and the AutoMiss list (Shift on the replay screen).
- Tab tracker with per-section clear rates.
- Overlay menus work with a controller.

## 1.1.0 — 2026-09-14

- Add optional experimental low-latency display for New Classic, independent of practice features; support Borderless/Window and retain native game speed and replay compatibility.
- Show New Classic launch settings on first selection, including existing configurations; wait for the Steam game loader before injection.
- Open the Steam installation directory and hide the unavailable custom.exe action.
- Pause and resume practice BGM using the game's native audio behavior.
- Document low-latency implementation, high-refresh behavior and tradeoffs in [LOW_LATENCY.md](LOW_LATENCY.md).

## 1.0.4 — 2026-09-13

- Fix numeric editing after starting practice or reopening menus.
- Allow Z to apply the current numeric edit and start practice from the initial settings menu.
- Keep Backspace from toggling the status panel while editing numbers.

## 1.0.3 — 2026-09-11

- Move the NC frame-rate panel to the lower-left margin and fit its width beside the centered pause menu.
- Change the NC frame-rate shortcut from F12 to F11 to avoid Steam's screenshot shortcut; show F11 on the panel and in all three language guides.

## 1.0.2 — 2026-09-11

- Support attaching to an already running New Classic game through the launcher's Tools page and `--attach PID`.
- Recognize native 64-bit NC processes without relying on the original games' mutexes or 32-bit memory layout.
- Wait for the bridge to finish attaching before reporting success. Reattaching reuses the loaded module and synchronizes the launcher language.

## 1.0.1 — 2026-09-11

- Fix incorrect Extra spell names and out-of-bounds access in stage-four midboss, boss, nonspell and spell menus for all four shot types.
- Separate menu label indices from practice/replay section IDs, preserving v1.0.0 replay compatibility.
- Reset and normalize section selections when changing stage, shot branch or difficulty, including returning from a longer Extra menu.

## 1.0.0 — 2026-09-11

First public release of the unofficial thprac-th06nc fork, based on upstream
thprac 2.3.1.1 (`55e6ed1336621e3099e7df1138acc360cf0500fa`).

- Add Steam th06nc 1.03 support through the existing launcher and in-game UI.
- Provide 73 boss selections and 40 stage portions, including three new Extra spells.
- Use normal stage-practice progression and native replay-save confirmation.
- Keep native Rank by default; support explicit custom Rank and current-value resource locks.
- Center pause controls, compact the keyboard-only Backspace panel, and show the cursor in editable menus.
- Follow launcher language and use official New Classic English/Japanese spell names.
- Ship one EXE with verified native-module extraction and bundled license notices.
- Use independent version numbering, fork project/issues links and manual Releases-page updates.
- Remove upstream update checks, downloads, replacement and legacy update commands.

NC replay metadata: v7. Local IPC: v10. Earlier unpublished development replay
formats are not supported. Game EXE SHA-256 is checked before injection.
