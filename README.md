# HandMade · 从 Win32 窗口到游戏 DLL

这份练习从原有的 Day 008 方波程序继续，按 [Handmade Hero 课程目录](https://guide.handmadehero.org/code/) 推进到 [Day 025](https://guide.handmadehero.org/code/day025/)。现在可以在同一个窗口里录下一段跳跃，循环回放，重新编译游戏 DLL，直接比较手感。**代码进度和个人看课进度分开记。**

2026-12-29 起，平台、引擎和游戏部分都跟随课程，取消预设游戏类型。见 [ADR 0008](.agents/adr/0008-follow-tutorial.md)。本阶段保留软件渐变、方块和测试音作为调试材料，Day 026 起的游戏架构留到下一阶段。

## 先跑起来

Windows 10/11，Visual Studio 2022 的「使用 C++ 的桌面开发」工作负载，v143 和 Windows SDK。运行已编译的版本无需安装 VS。**把 EXE、同配置的 DLL 和录制文件放在同一个可写目录。** 正常启动会持续发出测试音，第一次建议静音。

首次获取代码时在 PowerShell 中执行以下两行。已有本地副本时可以直接进入 `HandMade.sln` 所在目录。

```powershell
git clone https://github.com/lixanm/HandMadeHero.git
Set-Location .\HandMadeHero
```

构建 x64 Debug 版，生成示例并静音启动。第 4 槽已有录制时保留原文件。

```powershell
.\HandMade\build.bat
if ($LASTEXITCODE) { throw "Build failed" }
if (!(Test-Path -LiteralPath .\x64\Debug\loop_4.hmi)) {
    .\x64\Debug\HandMade.exe --make-demo | Out-String
}
.\x64\Debug\HandMade.exe --mute
```

也可以打开 [HandMade.sln](HandMade.sln)，选择 `Debug | x64`，用 `HandMade` 作启动项目，`F7` 生成，`F5` 调试。生成 `Release | x64` 后，可直接运行 `x64\Release\HandMade.exe`。

**一分钟试完三项功能**

1. 按主键盘 `4`，再按 `K`，标题显示 `PLAY 04`。示例含 360 帧、4 次跳跃，每 6 秒循环一次。按 `L` 停止。示例由源码生成，Git 仓库不包含个人录制。
2. 按 `1`，按 `L` 开始录制。按住 `D`，点一下空格，再按 `L`。松开双手就能看到同一段运动循环播放。想继续操作时再按 `L`。下次启动时选择同一槽位，按 `K` 就能读回。
3. 保持窗口播放，把 [handmade.cpp](HandMade/code/game/handmade.cpp) 顶部的 `JumpSpeed` 从 `720.0f` 暂改为 `540.0f`，保存后在另一个终端运行 `.\HandMade\build.bat game`。等标题里的 `DLL #` 数字递增，观察下一次起跳。改回原值，再生成一次 DLL。运行 Release 时用 `.\HandMade\build.bat release game`。

> **保留录制**　`L` 从实时状态开始新录制。结束时会替换所选槽原有的文件，录制中正常退出也会保存。想看旧录制请用 `K`。推荐自己练习用第 1 至 3 槽，第 4 槽留给示例。不同构建目录各有自己的槽位。

## 操作速查

| 按键或设备 | 效果 |
|---|---|
| `A` / `D` 或 `←` / `→` | 左右移动方块和蓝色渐变 |
| 空格、`↑`、`↓` | 在地面起跳，长按只跳一次 |
| `W` / `S` 或 `E` / `Q` | 提高 / 降低音高，同时滚动绿色渐变 |
| 手柄左摇杆、十字键、`A` / `Y` / `Start` | 移动、变调、起跳。十字键优先，最多 4 个 XInput 手柄 |
| 鼠标 | 按住五个鼠标键可看到标记。滚轮增量、坐标见 `F1`，黑边不算游戏区域 |
| `1` 至 `4` | 实时状态下选择录制槽，默认 1 |
| `L` | 实时 LIVE → 录制 REC → 循环 PLAY → 实时 LIVE |
| `K` | 从实时状态直接回放，播放时停止，录制时结束并回放 |
| `P` / `M` | 暂停或继续 / 静音或恢复。暂停时仍能热重载 |
| `F1` / `F2` / `F3` | 平台调试面板 / 切换正弦与方波 / 隐藏或恢复提示 |
| `Alt+F4` 或窗口关闭按钮 | 正常退出。`Esc` 对应手柄 Back |

切到 VS 时后台静音，正在录制的帧数暂停增长，正在循环的回放继续。最小化会暂停推进。程序只在自己的窗口内关闭输入法上下文。

## 怎么构建和自检

| 在解决方案目录运行 | 结果 |
|---|---|
| `.\HandMade\build.bat` | `x64\Debug\HandMade.exe` 和 `HandMadeGame.dll` |
| `.\HandMade\build.bat release` | `x64\Release\` 下的同名文件 |
| `.\HandMade\build.bat x86` 或 `.\HandMade\build.bat release x86` | `Debug\` 或 `Release\` 下的 32 位版本 |
| 上述命令末尾加 `game` | 只编译对应配置的 DLL，适合运行中改 `handmade.cpp` |
| `.\HandMade\test.bat` | 依次构建并自检 Debug / Release × x64 / x86，失败时返回非零 |
| `.\debug.bat` | 可选，先设置指向 `raddbg.exe` 的 `RADDBG` 环境变量或把所在目录加入 `PATH` |

启动参数每次选一项。`--mute` 仍运行 DirectSound 并输出静音采样，`--no-audio` 跳过声音设备。`--self-test` 无窗口检查输入、声音、DLL 装载、回放和文件读写。`--make-demo` 生成示例，已有同名文件时返回 1 并保留原件。在 PowerShell 里查看无窗口命令的输出可用 `.\x64\Release\HandMade.exe --self-test | Out-String`，退出码见 `$LASTEXITCODE`。

## 项目结构

```text
HandMade.sln                         VS2022 解决方案，仓库根目录
HandMade/
├── HandMade.vcxproj                  平台主程序 HandMade.exe
├── HandMadeGame.vcxproj              游戏模块 HandMadeGame.dll
├── HandMade.Common.props             两个项目的公共编译和链接设置
├── code/
│   ├── handmade.h                    两个模块共用的数据结构和函数签名
│   ├── game/                         游戏更新、软件绘制、声音生成
│   ├── win32/                        Windows 入口、设备、热重载、回放
│   └── tests/                        无窗口自检和示例录制生成器
├── build.bat / test.bat              构建与测试入口
└── vs2022.bat / shell.bat            工具链环境
tools/                                可选开发工具脚本
explain/                              跟课笔记、操作指南和工作日志
.agents/adr/                          重要设计决策
```

两个项目都包含 `handmade.h`。`win32/` 下的代码管理系统资源、读写录制并调用游戏 DLL 的导出函数。录制文件本身保存在 EXE 旁边。游戏逻辑通过共享结构读取输入，写入像素和声音样本。

| 要改什么 | 从哪里开始 | 怎样验证 |
|---|---|---|
| 跳跃、渐变、波形 | `code/game/` | 回放同一段输入，`.\HandMade\build.bat game` 只编译游戏 DLL |
| 键鼠手柄、窗口、音频设备和文件 | `code/win32/` | 退出 EXE 后构建两端，检查 `F1` 面板 |
| 共享数据或导出约定 | `code/handmade.h` | 检查接口版本，重建两端，复核录制兼容性 |
| 回归用例与示例输入 | `code/tests/` | `.\HandMade\test.bat` |

表中 `code/` 相对于 `HandMade/`。当前只有两个独立编译的 `.cpp`，其余实现由它们包含。项目文件和 VS 筛选器保持一致。详见 [文件布局决策](.agents/adr/0010-repository-layout.md)。

## 代码从哪里读

| 入口 | 要找的东西 |
|---|---|
| [win32_handmade.cpp](HandMade/code/win32/win32_handmade.cpp) | 从 `WinMain` 到 `Win32Run`，窗口、内存、刷新率、帧循环和暂停 |
| [handmade.h](HandMade/code/handmade.h) | EXE / DLL 共用接口，输入、时间步长、缓冲和内存 |
| [handmade.cpp](HandMade/code/game/handmade.cpp) | 游戏 DLL，渐变、跳跃、`GameUpdateAndRender` 与 `GameGetSoundSamples` |
| [win32_input.inl](HandMade/code/win32/win32_input.inl) · [win32_display.inl](HandMade/code/win32/win32_display.inl) | 键鼠手柄、1280×720 等比显示、调试叠加层 |
| [win32_audio.inl](HandMade/code/win32/win32_audio.inl) | 48 kHz 双声道、环形缓冲的播放头与写头、安全余量 |
| [win32_game_code.inl](HandMade/code/win32/win32_game_code.inl) | Debug 文件服务、复制并验证 DLL、保留上一个可用版本 |
| [win32_replay.inl](HandMade/code/win32/win32_replay.inl) | 快照、逐帧输入、校验、循环起点 |
| [win32_tests.inl](HandMade/code/tests/win32_tests.inl) | 自检和 6 秒示例的构造方法 |

源码沿用 C 风格 C++，不使用 STL、RTTI、异常或第三方引擎。[公共属性表](HandMade/HandMade.Common.props) 保持 `/W4 /WX`、静态 CRT、UTF-8 和调试宏。两个 VS 项目各自定义目标类型和链接项，[构建脚本](HandMade/build.bat) 只包装 MSBuild。详见 [ADR 0009](.agents/adr/0009-win32-game-dll.md)。

### 常见问题

- **DLL 编译了却没变化。** 先看标题的 `DLL #`，确认正在运行的 EXE 和新 DLL 同目录、同架构、同配置。移动到可写目录可恢复复制加载。若改了共享接口或永久状态布局，请更新对应版本号，关闭程序后重建两端。旧录制的布局不兼容时会拒绝读取。
- **没有声音。** 看标题是 `MUTED` 还是 `NO AUDIO`。前者按 `M`，后者检查设备和启动参数后重启。声卡初始化失败时窗口、输入和回放仍可使用。
- **找不到录制。** `loop_1.hmi` 到 `loop_4.hmi` 跟随 EXE 路径，单个上限 256 MiB。临时写盘失败或录到零帧时保留旧文件。录制保存起始状态和输入，换游戏逻辑后画面会随之变化。
- **文件移动后。** 若 VS 仍显示旧文件，请从磁盘重新加载解决方案。使用 clangd、clang-tidy 或 Sourcetrail 时，在仓库根运行 [`.\tools\Update-CompileCommands.ps1`](tools/Update-CompileCommands.ps1) 生成本机 `compile_commands.json`。移动项目或修改源文件清单后再运行一次。VS 构建可直接使用。

## 学习文档（`explain/`）

从 [Day 009–025 的跟课地图与实验](explain/!HandmadeHeroExplain/Day%20009%20-%20Day%20025%20Win32%20原型平台.md) 开始，能按集数查课程时间点、源码入口和调试办法。也可以在 Obsidian 里打开 [学习笔记首页](explain/!HandmadeHeroExplain/首页.md)。

- [Day 001–004 术语表](explain/!HandmadeHeroExplain/Day%20001%20-%20Day%20004%20术语表.md) · [003 后备缓冲](explain/!HandmadeHeroExplain/Day%20003%20-%20Allocating%20a%20Backbuffer.md) · [004 动画](explain/!HandmadeHeroExplain/Day%20004%20-%20Animating%20the%20Backbuffer.md) · [005 图形回顾](explain/!HandmadeHeroExplain/Day%20005%20-%20Windows%20Graphics%20Review.md)
- [006 手柄和键盘](explain/!HandmadeHeroExplain/Day%20006%20-%20Gamepad%20and%20Keyboard%20Input.md) · [007 DirectSound](explain/!HandmadeHeroExplain/Day%20007%20-%20Initializing%20DirectSound.md) · [008 方波](explain/!HandmadeHeroExplain/Day%20008%20-%20Writing%20a%20Square%20Wave%20to%20DirectSound.md)
- [2026 年 9 月日志](explain/2026-9/) · [Day 025 实测和修复记录](explain/2026-12/2026-12-29.md) · [Git 与目录调整记录](explain/2026-12/2026-12-30.md) · [系列导航](explain/HANDMADE_HERO_终点与导航.md)
- [Win32 API 速查](explain/win32-api-guide.md) · [Sourcetrail](explain/Sourcetrail%20使用指南.md) · [RAD Debugger](explain/RAD%20Debugger%20使用手册%20%280.9.28-alpha%29.md)
- [工作约定](NOTES.md) · [决策记录](.agents/adr/README.md) · [项目词汇表](GLOSSARY.md) · [Handmade Hero 官网](https://handmadehero.org/) · [Windows API 索引](https://learn.microsoft.com/en-us/windows/win32/apiindex/windows-api-list)
