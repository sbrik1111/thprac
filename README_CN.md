# thprac-th06nc

**Grudge Bow Rage for th06/th06nc**

Based on [zxxsmart/thprac-th06nc](https://github.com/zxxsmart/thprac-th06nc).

[English](README.md) | [日本語](README_JP.md)

**[thprac](https://github.com/touhouworldcup/thprac) 的非官方分支**，加入 Steam《东方红魔乡：新典》和《东方红魔乡：Classic》的练习支持。

**[下载最新版](https://github.com/sbrik1111/thprac/releases/latest)** · [反馈问题](https://github.com/sbrik1111/thprac/issues)

当前源代码版本 **1.5.0**，基于 thprac **2.3.1.1**，上游基线 `55e6ed1336621e3099e7df1138acc360cf0500fa`。

## 使用

下载 Release 中的 `thprac-th06nc.exe`，运行后选择新典的 Steam 实例、勾选应用 thprac 并启动。无需另行下载 DLL。

游戏中选择 **Practice Start → 难度、机体、单面 → 练习选项 → Z 确认**。

已经启动游戏时，可在启动器中选择 **工具 → 应用 thprac 至正在运行的游戏**。应用完成后回到游戏主菜单，再进入 Practice Start。

**实验性低延迟显示：**启动前勾选“以低延迟模式启动”。默认关闭，可与练习功能独立使用。游戏画面设置建议选 **Borderless**，也支持 **Window**；高刷显示器请在 Windows 中设置所需刷新率。此功能减少显示等待，可能出现撕裂，不改变游戏速度和录像规则。不支持的显示模式（包括独占 Full Screen）回退到普通显示。更改启动器选项后需重新启动游戏。

机制、实现、高刷行为及风险见独立的[低延迟模式说明](LOW_LATENCY.md#zh)。

当前支持 **Windows x64、Steam th06nc 1.03（新典）与 th06c（Classic）**，启动时核对完整 EXE 哈希。

**Classic：** 在启动器中选择“TH06C”启动。练习功能与新典相同；关卡与符卡名称沿用原版 TH06，没有新典追加的 Extra 符卡。在 Classic 的练习选关界面按 Z 打开练习选项。设置与突破率另存为 th06c-options.txt / th06c-clears.txt。

**原版（东方红魔乡 1.02h）：** 原版的练习功能也加入了相同功能：被弹／突破选段后重开、Tab 跟踪表的突破率、录像接管、“后退 5 秒”“跳到下次被弹前 5 秒”、按住射击键＋跳过键倒带录像以及 AutoMiss 录像（录像界面按低速键）。Extra 的关底与符卡列表中也可选择 恨弓「源三位赖政之弓」 的移植版，并显示完整符卡名。设置与突破率保存在 th06-options.txt / th06-clears.txt。使用 vpatch 或 OpenInputLagPatch 时，接管录像期间以及按住射击键＋跳过键倒带时，录像慢放／快进键由 Shift／Ctrl 改为 S／Q。

**星莲船（东方星莲船 1.00b）：** th12 的练习功能也加入了相同功能：被弹／突破选段后重开、Tab 跟踪表的突破率、录像接管、“后退 5 秒”“跳到下次被弹前 5 秒”、按住射击键＋跳过键倒带录像以及 AutoMiss 录像（录像界面按低速键）。设置与突破率保存在 th12-options.txt / th12-clears.txt。录像跳转需要由 thprac 启动游戏（对已运行的游戏后附加时不可用）。

游戏更新后可能需要新的适配版本。游戏须自行购买和安装。

- 正常关卡练习流程；74 个 Boss 选段、40 个道中入口，包含三张新增 Extra 符卡，以及移植自星莲船 Extra 最后一符的练习专用符卡 恨弓「源三位赖政之弓」（可选 P1–P4 与狂暴阶段）。
- 初始资源可调，Rank 默认保持新典原生值，也可手动开启自定义 Rank。
- Esc 暂停；Backspace 显示紧凑的 F1–F7 状态面板，不显示鼠标指针；F11 调整速度；Tab 显示跟踪表（难度/机体、Miss（不含决死）、Bomb），与上游 TH06 相同。练习选段还会显示本次与累计的无Miss无Bomb突破数/挑战数（累计保存在 %APPDATA%\thprac\th06nc-clears.txt）。暂停菜单的复选框可切换“被弹后立即重开”和“突破选段后重开”。播放录像时暂停并选择“从此处接管操作”，即可从该帧起亲自操作；接管后暂停选择“从接管点重来”会重新播放录像、快进到同一位置后交还操作。录像暂停菜单中的“后退 5 秒”可回到 5 秒前继续播放；“跳到下次被弹前 5 秒”可跳到下一次被弹的 5 秒前（普通录像与 AutoMiss 录像均可）。观看录像时同时按住射击键与对话跳过键（Ctrl）可倒带，按住 2 秒后变为 4 倍速（录像暂停菜单中的“按住射击键＋对话跳过键倒带（仅录像）”）；只按对话跳过键仍为跳过。自己操作的游戏和接管之后都不能倒带：操作时的输入不会被记录，因此无处可退。接管时残机耗尽会打开暂停菜单而不结束录像。勾选“被弹时自动保存录像”后，练习中每次 Miss 都会把截至该时刻的录像保存到 replay\thprac_automiss（保留最新 100 个），并在右侧提示。在录像选择界面按低速键（Shift）可打开 AutoMiss 列表，查看日期、关卡、起始选段、难度与机体并播放；按 → 选中旁边的“删除”按钮，再按两次 Z 即可删除。接管期间不记录分数、符卡收取或录像。
- 开始前编辑数字时，按 Z 提交数值并进入练习；编辑数字期间，Backspace 只删除文字。
- 练习 UI 跟随启动器中英日语言，英日符卡名称使用新典官方文本。
- 退出或完成练习后使用游戏原生录像保存确认。`.rpy` 和同名 `.rpy.thprac-nc` 须一起保留；参数格式为 v7。

## 更新和构建

更新采用**手动下载**：点击“下载本分支更新”打开本仓库 Releases，下载新 EXE，关闭游戏和启动器后替换。没有后台版本检查、自动下载或自动替换。

启动新典时，内嵌依赖释放并校验到 `%LOCALAPPDATA%\thprac\th06nc\<内容摘要>\`。字体从本机 Windows 读取。

安装 Visual Studio 2022 C++、ClangCL、Windows SDK、CMake 3.24+、Python 3.8+ 后运行：

```powershell
powershell -ExecutionPolicy Bypass -File .\build.ps1 -SingleFile -Python python
```

产物：`build/single/thprac-th06nc.exe`。构建已有适配不需要游戏解包文件。

[详细说明](README_NC.md) · [版本记录](CHANGELOG.md)

## 来源与许可

原版 thprac 版权所有者为 Ack 和 thprac 贡献者，采用 [MIT 许可证](LICENCE)。第三方声明见 [THIRD_PARTY_NOTICES.txt](THIRD_PARTY_NOTICES.txt)。本软件部分基于 FreeType 团队的工作，按 FTL 使用 FreeType。

本工具是非官方同人练习工具，不代表游戏开发商、发行商、thprac 上游或 TWC，也不宣称获得比赛使用认可。东方 Project 及游戏相关权利归上海爱丽丝幻乐团等相应权利人所有。发行文件不包含游戏 EXE、资源包、图像、音乐或字体文件。

新典适配开发使用了 AI 辅助。问题请提交到本分支的 Issues；其他游戏模块保留上游实现。
