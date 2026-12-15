# thprac-th06nc

**Grudge Bow Rage for th06/th06nc**

Based on [zxxsmart/thprac-th06nc](https://github.com/zxxsmart/thprac-th06nc).

[简体中文](README_CN.md) | [日本語](README_JP.md)

An **unofficial fork of [thprac](https://github.com/touhouworldcup/thprac)** with practice support for the Steam editions of **Touhou Koumakyou: New Classic** and **Touhou Koumakyou: Classic**.

**[Download the latest release](https://github.com/sbrik1111/thprac/releases/latest)** · [Report an issue](https://github.com/sbrik1111/thprac/issues)

Current source version: **1.5.0**. Based on thprac **2.3.1.1**, upstream commit `55e6ed1336621e3099e7df1138acc360cf0500fa`.

## Install and use

1. Download `thprac-th06nc.exe` from this fork's Releases. No additional DLL downloads are needed.
2. Run it, select the New Classic Steam instance, enable thprac, and launch.
3. In the game, select **Practice Start → difficulty, character, stage → practice settings → Z**.

If the game is already running, open **Tools → Apply thprac to a running game** in the launcher. After attaching, return to the game's main menu and enter Practice Start.

**Experimental low-latency display:** enable **Launch with low latency** before starting New Classic. This option is off by default and works independently of practice features. Use **Borderless** (recommended) or **Window**, with your preferred high refresh rate selected in Windows. It reduces display waiting and may cause tearing; game speed and replay rules are unchanged. Unsupported display modes, including exclusive Full Screen, use the original display path. Restart the game after changing the launcher option.

Implementation, high-refresh behavior and risks: [Low-latency mode](LOW_LATENCY.md#en).

Supported games (Windows x64). The exact executable SHA-256 is checked before injection:

```text
th06nc.exe (New Classic 1.03, build 27253772)  ef36252b990b9b4a402f7e1730758b3af0e924b7ed21f14c2df726987534c90d
th06c.exe  (Classic, build 25306839)           581f6c679100eebe2baf33cc786ad8c2d6306b86e0ee1b3cb945692320067ed6
```

**Classic:** select the "TH06C" entry in the launcher. Classic has the same practice features; it uses the original TH06 stages and spell names (no New Classic Extra spells), and the practice settings open when you press Z on its practice stage select. Its settings and clear rates are saved separately as th06c-options.txt / th06c-clears.txt.

**Original EoSD (東方紅魔郷 1.02h):** the original game's practice tools now include the same additions: retry on hit / on section clear, clear rates in the Tab tracker, replay takeover, "Back 5 seconds", "5 s before next miss", rewinding replays with Shot + Skip and AutoMiss replays (Shift on the replay screen). The Extra end boss and spell lists also offer the Grudge Bow port, with its full spell name. Its settings and clear rates are saved as th06-options.txt / th06-clears.txt. With vpatch or OpenInputLagPatch, the replay slow-motion and fast-forward keys become S and Q (instead of Shift and Ctrl) while playing live from a replay, and while Shot + Skip rewinds one.

**UFO (東方星蓮船 1.00b):** the th12 practice tools have the same additions: retry on hit / on section clear, clear rates in the Tab tracker, replay takeover, "Back 5 seconds", "5 s before next miss", rewinding replays with Shot + Skip and AutoMiss replays (Shift on the replay screen). Settings and clear rates are saved as th12-options.txt / th12-clears.txt. Replay seeking needs the game to be started from thprac (not attached afterwards).

Game updates may require a new adapter release. You must own and install the game separately.

## Practice features

- TH06-style stage portions and boss attacks: 74 boss selections and 40 stage portions, including the three new Extra spells and a practice-only port of UFO's Extra last spell, Grudge Bow "The Bow of Genzanmi Yorimasa" (phases P1–P4 and Rage).
- Normal stage-practice flow, with later attacks continuing after the selected spell.
- Starting resources, optional custom Rank, dialogue and supported attack phases. Rank defaults to the game's native fixed value.
- Esc: resume, exit, retry or edit settings. Backspace: compact keyboard-only F1–F7 status panel. F11: game speed. Tab: tracker (difficulty/shot, misses excluding deathbombs, bombs), as in upstream TH06. Practice sections also show no-miss/no-bomb clears/attempts for this session and in total (saved to %APPDATA%\thprac\th06nc-clears.txt). Pause-menu checkboxes toggle "Retry on hit" and "Retry on section clear". While watching a replay, pause and choose "Take over here" to continue playing live from that frame; "Retry from takeover" replays to the same point and hands control back there. "Back 5 seconds" in the replay pause menu jumps 5 seconds back and keeps playing; "5 s before next miss" jumps to 5 seconds before the next miss (normal and AutoMiss replays). While watching a replay, holding Shot and Skip (Ctrl) together rewinds it, 4x after 2 seconds ("Hold Shot + Skip to rewind (replays only)" in the replay pause menu); Skip alone still skips. Rewinding never works in live play or after taking over: live play is not recorded, so it has nothing to go back to. Losing the last life while taken over opens the pause menu instead of ending the replay. "Save replay on miss" saves the practice replay up to each miss to replay/thprac_automiss (newest 100 kept) and shows a notice on the right. On the replay screen, press Focus (Shift) to open the AutoMiss list with date, stage, starting section, difficulty and shot, and play one; press Right to select the delete button beside it, then Z twice to delete it. Taken-over play is not recorded in scores, spell records or replays.
- While editing numbers, Z applies the value and starts practice from the initial settings menu; Backspace only deletes text.
- Chinese, English and Japanese UI follows the launcher's language. New Classic's official English/Japanese spell names are used.
- Native replay-save confirmation after exiting or finishing practice. Keep both `.rpy` and `.rpy.thprac-nc`; NC replay metadata uses v7.

Other supported games use the upstream thprac modules.

## Updates

Updates are **manual**. The launcher opens this fork's Releases page in your browser. Download the new EXE, close the game and launcher, and replace your copy. There are no background version requests, automatic downloads or executable replacement.

The EXE embeds its native module, bridge, dependencies, documentation and licenses. When launching New Classic, it extracts verified files to `%LOCALAPPDATA%\thprac\th06nc\<content-hash>\`. Windows fonts are read locally at runtime.

## Source and build

Use Visual Studio 2022 with C++ tools, ClangCL and Windows SDK, CMake 3.24+, and Python 3.8+:

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -SingleFile -Python python
```

Output: `build/single/thprac-th06nc.exe`. The build includes both the Win32 launcher and x64 NC module. Extracted game files are not required to compile the adapter.

[Detailed usage/build notes](README_NC.md) · [Release notes](CHANGELOG.md)

## Attribution and licenses

Original thprac: Copyright (c) 2022 Ack and thprac contributors, [MIT License](LICENCE). Third-party components retain their own licenses; see [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt). This software is based in part on the work of the FreeType Team and uses FreeType under the FTL.

Touhou Project and the supported game belong to Team Shanghai Alice and their respective rights holders. This is an unofficial fan-made practice tool, not endorsed by the game developers, publisher, thprac maintainers or TWC. No game executable, archive, graphics, music or font files are distributed with the tool.

The NC adapter was developed with AI assistance. This fork has its own issue tracker and releases; upstream contribution policies remain documented in [the upstream contribution guide](docs/upstream/CONTRIBUTING.md).
