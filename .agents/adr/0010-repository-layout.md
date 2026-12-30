# 0010 — 按平台、游戏和测试组织源码

- **状态** 已采纳
- **日期** 2026-12-30
- **相关** [0003](0003-vs2022-single-build-source.md)、[0009](0009-win32-game-dll.md)、[README](../../README.md)

## 背景

Day 025 已有两个独立的编译入口。把窗口、声音、输入、回放和自动检查全部堆在同一个目录会让人难以判断某个文件会编进哪个目标。GitHub 上的项目还需要能在别的盘符或目录里重新构建。

## 决定

以 `HandMade.sln` 所在目录为 Git 根目录。保留 `HandMade/` 里的两个 VS 项目、共用属性表和批处理入口。新文件放入对应职责的目录，并在项目清单及同名 `.filters` 中同时登记。

| 目录或文件 | 归属 | 依赖边界 |
|---|---|---|
| [handmade.h](../../HandMade/code/handmade.h) | 两个模块共同编译 | 放调用签名和跨模块数据，保持平台无关 |
| [code/game/](../../HandMade/code/game/) | `HandMadeGame.dll` | 更新、绘制、采样和游戏状态，使用共享接口获取所需数据 |
| [code/win32/](../../HandMade/code/win32/) | `HandMade.exe` | 管理 Windows 资源和帧循环，按导出名调用游戏 |
| [code/tests/](../../HandMade/code/tests/) | 由平台编译单元包含 | 对真实平台路径和 DLL 进行无窗口自检，生成练习录制 |
| [tools/](../../tools/) | 可选的本地开发工具 | 从工程读取信息，生成本地索引，构建无需这些工具 |
| [explain/](../../explain/) | 学习资料和工作日志 | 旧日期的日志保留当时的文件名。当前入口见 README |

平台 `.inl` 仍由 `win32_handmade.cpp` 包含，避免为每个小文件增加一个编译单元。游戏侧不能直接依赖 `win32/`。将来扩展游戏逻辑时先放入 `game/`，当出现实际共享需求时再扩展 `handmade.h` 并复核版本号。

## 影响

- 继续通过 `HandMade\build.bat` 和 `HandMade\test.bat` 构建。构建目录、示例录制位置、热重载触发文件均保持不变。
- `compile_commands.json` 含机器相关的绝对工作目录。在新机器上运行 [生成脚本](../../tools/Update-CompileCommands.ps1)。源文件清单和 Debug 宏来自现有工程及公共属性表。
- Git 保存源码、工程、脚本、必要配置与学习资料。EXE、DLL、PDB、链接映射、回放、索引库和本机备份不进入版本库。`--make-demo` 能在空第 4 槽重建示例。
- 第 8 集时的版本仍在原有历史中。`c0465b3` 是第 25 集目录整理前的功能提交，`da74d2b` 记录文件的移动。用 `git log --follow -- HandMade/code/win32/win32_handmade.cpp` 可跨越重命名查看平台源文件历史。
