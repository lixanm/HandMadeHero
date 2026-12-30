---
aliases:
  - Day 025
  - Win32 原型平台
  - DLL 热重载
  - 输入回放
tags:
  - handmade-hero
  - 主题/平台层
  - 主题/输入
  - 主题/音频
---

# Day 009–025 · Win32 原型平台

> 本篇是**跟课地图和本项目的实验记录**。时间点来自 [Handmade Hero 公开章节索引](https://guide.handmadehero.org/code/)，没有逐集观看或逐字转写。表格左侧供对照课程，右侧是这份工程的实现。键位、尺寸、单文件回放、容错策略等具体选择以本地源码为准。

## 一、先亲手改变一次跳跃

在解决方案目录运行 `.\HandMade\build.bat`。如果第 4 槽还没有示例，运行 `.\x64\Debug\HandMade.exe --make-demo | Out-String`。用 `.\x64\Debug\HandMade.exe --mute` 打开窗口，按 `4`、`K`。看到 `PLAY 04`、帧数到 360 后从头开始，就有了可重复的输入。

打开 [handmade.cpp](../../HandMade/code/game/handmade.cpp)，找到文件开头的 `JumpSpeed` 和 `Gravity`。先猜一猜，起跳速度从 720 降到 540，最高点会低四分之一吗？

在忽略离散采样误差时，竖直速度为 `v₀ − g t`，到顶点的时间为 `v₀ / g`，高度为 `v₀² / (2g)`。这里 `g = 1600 像素/秒²`。

| 初速度（像素/秒） | 到顶点 | 最高离地 | 落回地面 |
|---|---|---|---|
| 720 | 0.4500 秒 | 162 像素 | 0.900 秒 |
| 540 | 0.3375 秒 | 约 91 像素 | 0.675 秒 |

把 `720.0f` 改成 `540.0f`，保存，在第二个终端运行 `.\HandMade\build.bat game`。等 `DLL #` 加一，观察下一次起跳。高度降到原来的 56.25%。屏幕上的位置会取整，落地要等更新步长跨过零点。**已经腾空的方块会保留当前速度**，因为 `JumpSpeed` 只在起跳那一帧赋给 `VelocityY`。最后改回 720 再生成一次。

想看一个即时变化，可在同一文件暂改 `SquareColor`，在回放时生成 DLL。新颜色在下一次绘制时生效。若按了 `P` 暂停，DLL 代数仍能变化，画面要等继续后才重画。

## 二、每一集读哪段代码

代码都在 [HandMade/code](../../HandMade/code/)。`game/` 放游戏 DLL 的代码，`win32/` 放平台实现，`tests/` 放自检与示例生成器。`handmade.h` 是两边共用的接口。表中列的是文件名或函数名，`.inl` 由 `win32_handmade.cpp` 包含。

| 课程与定位 | 本地入口 | 建议观察 |
|---|---|---|
| [009](https://guide.handmadehero.org/code/day009/)　42:15、1:35:18 | `handmade.cpp → GameGetSoundSamples` | 相位连续，改变步长变调。`F2` 对比上一集的方波 |
| [010](https://guide.handmadehero.org/code/day010/)　07:40、50:10 | `Win32Clock`、`Win32Seconds`、`Win32Run` | `F1` 对照时钟毫秒和 `__rdtsc` 差值 |
| [011](https://guide.handmadehero.org/code/day011/)　44:31、51:30 | `handmade.h`、`GameUpdateAndRender` | 游戏拿到像素缓冲，不必知道窗口句柄 |
| [012](https://guide.handmadehero.org/code/day012/)　14:55、25:50 | `game_sound_output_buffer`、`Win32StreamSound` | 平台给采样帧数，游戏填交错的左右声道 |
| [013](https://guide.handmadehero.org/code/day013/)　37:51、53:16 | `Win32BeginInput`、`Win32Button` | 对照新旧输入，一帧内点按也能留下两次变化 |
| [014](https://guide.handmadehero.org/code/day014/)　17:25、40:28 | `Win32AllocateGameMemory`、`game_state`、`Assert` | 永久区由平台保管，改 DLL 后数值仍在 |
| [015](https://guide.handmadehero.org/code/day015/)　18:56、22:01 | `DEBUGPlatformReadEntireFile` 等三个回调 | Debug 开启整文件服务，读取方在使用后调用对应释放回调 |
| [016](https://guide.handmadehero.org/code/day016/)　22:20、39:32、41:25 | `HandMade.Common.props`、`HandMade/test.bat` | 比较 x86 和 x64 下的指针、静态运行库和链接映射文件 |
| [017](https://guide.handmadehero.org/code/day017/)　23:50、35:05、48:16 | `Win32NormalizeStick`、`Win32ProcessPad` | 死区内归零，十字键覆盖模拟量，键盘独占槽 0 |
| [018](https://guide.handmadehero.org/code/day018/)　49:05、53:20 | `Win32WaitUntil`、`Win32Run` | 距目标时刻较远时睡眠，末段再短等 |
| [019](https://guide.handmadehero.org/code/day019/)　06:40、53:00 | `win32_audio_marker`、`win32_display.inl` | `F1` 看声卡两个游标和应用写入区间 |
| [020](https://guide.handmadehero.org/code/day020/)　1:13:02、1:33:02、1:58:33 | `Win32PlanSound`、`GameGetSoundSamples` | 计算安全写入点，分开更新画面与生成声音，`P` 暂停 |
| [021](https://guide.handmadehero.org/code/day021/)　40:08、50:17、52:31 | `GameGetInfo`、`Win32CheckGameCode` | 导出入口，状态离开 DLL，加载副本 |
| [022](https://guide.handmadehero.org/code/day022/)　10:32、24:15、39:49 | `Win32GetEXEDirectory`、`Win32UpdateGameCode` | 调试符号跟随副本，检查写入时间，按 EXE 找资源 |
| [023](https://guide.handmadehero.org/code/day023/)　11:20、22:30、42:27 | `Win32HandleCommands`、`Win32BeginRecording` | 按 `L` 录一次跳跃，起始状态在首次更新前保存 |
| [024](https://guide.handmadehero.org/code/day024/)　20:57、25:00、42:45 | `Win32FitBuffer`、`Win32ReplayPath`、`Win32CheckGameCode` | 拉伸窗口，查槽位路径和文件属性，验证从别处启动 |
| [025](https://guide.handmadehero.org/code/day025/)　04:20、11:17、17:02、55:31、1:14:32 | `Win32RefreshTiming`、`thread_context`、`Win32ReadMousePosition`、`Win32BeginPlayback` | 刷新率、调用上下文、鼠标、文件映射与录制布局 |

## 三、一帧经过谁的手

```text
WinMain 初始化平台资源，Win32Run 重复执行
  ├─ 汇总真实键鼠输入，检查窗口状态和 DLL 有无变化
  ├─ 处理平台快捷键，轮询手柄，交换新旧输入
  ├─ Win32GameInput 选用实时输入、写入本帧或读取回放帧
  ├─ GameUpdateAndRender 更新永久区，把像素写进后备缓冲
  ├─ Win32StreamSound 计算所需的采样数，调用 GameGetSoundSamples
  └─ 合成调试提示，等待目标时刻，将画面贴到窗口，记录耗时
```

读 [handmade.h](../../HandMade/code/handmade.h) 时，先试着找出哪一个类型必须包含 `windows.h`。共享接口里没有。DLL 知道 `Pitch` 是跨行字节数、`SampleCount` 是双声道采样帧数，窗口句柄、COM 对象、映射视图和计时器都归 EXE 管理。这也允许自检用一块内存代替真实声卡。

`thread_context` 是预留给调用者的上下文，当前只有主线程。1 MiB 永久区保存位置、速度、渐变偏移、波形和相位等。8 MiB 临时区可随时丢弃，循环重置时清零。永久区不能存 DLL 里的函数指针、字符串地址或 Win32 句柄，否则新 DLL 或新进程恢复出来的地址没有意义。

### 为什么轻点也要计数

`EndedDown` 表示帧末是否按住，`HalfTransitionCount` 表示本帧发生几次边沿。键盘的重复消息不增加计数。

| 本帧行为 | 帧末按住 | 变化次数 | `WasPressed` | 水平移动 |
|---|---|---|---|---|
| 按下并保持 | 1 | 1 | 是 | 前进一步 |
| 接着保持 | 1 | 0 | 否 | 再走一步 |
| 仅松开 | 0 | 1 | 否 | 停止 |
| 一帧内按下又松开 | 0 | 2 | 是 | 前进一步 |

跳跃只看按下事件，移动同时看按住与按下。手柄由 XInput 逐帧轮询，鼠标键读每帧状态，两个采样点之间完整发生的硬件短按仍可能无法观测。录制以游戏当时真正收到的数据为准。

窗口保持 1280×720 的逻辑坐标。先用 `Win32FitBuffer` 在客户区居中，再从鼠标位置扣去黑边，按实际显示尺寸反算。`MouseInBuffer` 为假时没有点击标记。窗口失焦后清除旧按键，重新激活时不依赖先前的抬键消息。拼音输入法曾拦截字母快捷键，因此只对本窗口调用 [ImmAssociateContext](https://learn.microsoft.com/en-us/windows/win32/api/imm/nf-imm-immassociatecontext) 解除关联。

## 四、声音与画面为什么要分开

### 节奏

实时前台取显示器整数刷新率的一半，限制到 15–120 Hz。读不到有效刷新率就按 60 Hz 屏、30 Hz 更新处理。本机 165 Hz 屏的目标是 82 次更新/秒。录制写下每帧 `dtForFrame`，回放用这份时间步长，示例固定 1/60 秒。

`QueryPerformanceCounter` 度量经过的时间。`__rdtsc` 两次读数之差用于粗略观察整帧周期量，包含等待区间，不能直接当作游戏代码的工作量。`Win32WaitUntil` 配合 `Sleep` 做帧限速，进入和离开循环时成对调用 [timeBeginPeriod](https://learn.microsoft.com/en-us/windows/win32/api/timeapi/nf-timeapi-timebeginperiod) 与 `timeEndPeriod`。调试时长时间断住，继续后重定时，不追赶所有漏掉的帧。这里没有垂直同步，偶尔超过预算时实际播放会变慢。

### 在环上找一段可以写的地方

`48000 × 2 声道 × 2 字节 = 192000 字节/秒`。环形缓冲能装 1 秒，通常只提前写入几十毫秒。按 `F1` 观察三者。

- **播放头**指向声卡当前播放的位置。
- **声卡写头**给出设备认为可以开始写的位置。播放头到写头这段数据已经排队，不能随意改写。参见 [DirectSound 游标说明](https://learn.microsoft.com/en-us/previous-versions/windows/desktop/ee418744%28v%3Dvs.85%29)。
- **应用写点** `NextByte` 是上次写完后的第一个空字节。调试面板中的青色区间是这一帧实际补的部分。

假设播放头在 190000，写头已经回绕到 3760。直接相减得到负数，用 `Win32RingDistance` 换成距离就得到 `192000 − 190000 + 3760 = 5760` 字节，也就是 30 ms。代码把各个游标都换算到以播放头为零点的数轴上，再进行比较。

[win32_audio.inl](../../HandMade/code/win32/win32_audio.inl) 的 `Win32PlanSound` 先比较「写头加安全余量」和「预计显示时刻的播放位置」，取更远的一端再多留一帧。若已经写足就无需补写。若应用写点落后，重新对齐到声卡写头之后。一次生成连续的 PCM，`Lock` 跨越环尾时拆成两次复制，第二段沿用第一段结尾的相位。

**本机实测带来的调整**　游标常以 10 ms 为单位前进，82 Hz 的一帧约 12.2 ms，单帧可能跨过两次设备更新。安全余量取 `max(dt / 3, 14 ms)`，覆盖这类量化跳变。`resync` 在频繁断点后增加是可能的。普通运行中若持续快速增加，应先看游标和帧时，再改常量。

## 五、为什么能在运行中换 DLL

打开 [win32_game_code.inl](../../HandMade/code/win32/win32_game_code.inl)，按 `Win32CheckGameCode` 的执行顺序读。

1. 从 EXE 的目录找 `HandMadeGame.dll`，比较上次成功加载的时间戳与文件大小。正常每约 100 ms 检查一次。链接器尚在写入时，下次再试。
2. 在同目录创建当前进程独有的 `live_进程号_时间戳` 目录，复制 DLL，Debug 同时尝试复制符号。链接设置采用 [PDBALTPATH](https://learn.microsoft.com/en-us/cpp/build/reference/pdbaltpath-use-alternate-pdb-path?view=msvc-170)，使 DLL 记录符号文件名。原始构建路径可以继续写入。
3. 装载副本，查找三个导出。`GameGetInfo` 返回接口版本和大小，以及持久状态的版本和大小。平台复制描述信息，避免保留 DLL 内部地址。
4. 检查都通过后，释放旧模块，安装新入口并更新标题代数。失败则当前版本继续工作。首次启动还没有可用 DLL 时，窗口会显示等待提示并继续检查。

| 修改内容 | 应该怎么做 |
|---|---|
| 方块颜色、起跳初速度、绘制公式 | 只构建游戏 DLL。永久状态按原值继续 |
| `game_state` 字段布局或解释含义 | 递增 `StateVersion`，退出后重新生成并启动，重新录制 |
| 共享输入、回调签名或其他接口契约 | 递增 `HandMadeAPIVersion`，退出后重建 EXE 和 DLL，重新录制 |
| Win32 平台代码 | 关闭当前 EXE 后构建整个解决方案 |

版本检查要靠维护者在改契约时同步更新。它无法揪出一切大小相同、意义变化的字段。用这一版自检可以模拟缺少 DLL、文件被占用、文件损坏和状态版本不匹配。

## 六、回放的起点为什么不能少

假设录制开始时方块已经在空中。如果只把按键从第一帧重新送一遍，起点可能已经在地面。解决办法是在第一帧送给游戏之前把永久区一同保存。**每次读取第 0 帧之前都恢复这份永久区**，于是每轮都有相同的起点和相同的输入。

[win32_replay.inl](../../HandMade/code/win32/win32_replay.inl) 里每个 `loop_N.hmi` 的版本 1 按以下次序排列。这是本项目的文件格式。

| 偏移（字节） | 长度 | 内容 |
|---|---|---|
| 0 | 36 | 9 个 32 位字段。魔数 HMI1、文件版本、接口版本、输入大小、状态版本、状态大小、快照字节数、帧数、校验值 |
| 36 | 1,048,576 | 起始永久区的完整副本 |
| 1,048,612 | 帧数 × 628 | 连续的 `game_input`，含时间步长、键盘、4 个手柄、鼠标和波形切换 |

第 4 槽示例大小为 `36 + 1,048,576 + 360 × 628 = 1,274,692` 字节。录制开头通过 [MapViewOfFile](https://learn.microsoft.com/en-us/windows/win32/api/memoryapi/nf-memoryapi-mapviewoffile) 映射固定前缀，解除映射后顺序追加输入。结束时回写帧数和校验值，刷新文件，再用本次临时文件替换目标。录到上限会保留已经完整写入的帧并回到实时状态。

课程在 [Day 025 的 1:14:32](https://guide.handmadehero.org/code/day025/) 讨论分开输出。这里把两个区段存在同一文件，方便复制、验证和整体替换。读取时先检查版本、长度和校验值，再逐帧检查时间步长与鼠标坐标。校验用途是发现意外损坏。不要把它当成通用存档格式。

平台一直独立读取真实设备。按 `L`、`K`、`P`、`M`、`F1` 或 `F3` 影响当前调试会话，这些指令不会自己反复触发。`F2` 是游戏输入，会被记录。停止回放后从眼前的状态继续操作。

## 七、验证与边界

`.\HandMade\test.bat` 会构建四种配置，分别运行 [Win32RunTests](../../HandMade/code/tests/win32_tests.inl)。测试在独立目录里创建 DLL 副本和录制，不需要借用自己的四个槽位。

- **回放实验**　记录 36 帧，每轮从快照重新开始，循环三轮。逐帧比较游戏状态、每隔 8 行抽取的一条扫描线和固定 1600 个采样帧的 PCM 校验值。
- **声音实验**　同一段 1600 帧采样拆成 733 和 867 两次生成，逐样本比对。另检查音高、立体声、静音、游标回绕、长帧和重复写入。
- **故障实验**　检查无设备返回、旧版 DLL 保留、零帧不覆盖、损坏回放拒读、达到容量上限后保存完整帧。Debug 还检查包含中文的路径和二进制数据。

实际播放时由声卡游标决定每次请求多少采样，切到后台还会停声。输入回放可以比较同一操作下的运动，无法保证不同设备的实时音频输出逐字节相同。实体手柄、扬声器听感还需在对应硬件上确认。具体观察记录见 [2026-12-29 工作日志](../2026-12/2026-12-29.md)。
