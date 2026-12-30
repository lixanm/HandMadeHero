/* Win32 原型平台层，按 Day 025 的边界组织。
   这里负责系统资源和调用顺序。游戏侧只有 handmade.h 和 handmade.cpp。 */
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <imm.h>
#include <mmsystem.h>
#include <dsound.h>
#include <xinput.h>
#include <intrin.h>
#include <stdio.h>
#include <math.h>
#include "../handmade.h"

enum { BufferWidth = 1280, BufferHeight = 720, PermanentSize = Megabytes(1), TransientSize = Megabytes(8) };
global_variable bool GlobalRunning, GlobalActive, GlobalInputReset, GlobalClockReset;
global_variable LONGLONG GlobalFrequency;

internal LARGE_INTEGER
Win32Clock()
{
    LARGE_INTEGER Result;
    QueryPerformanceCounter(&Result);
    return Result;
}

internal real64
Win32Seconds(LONGLONG Ticks)
{
    return (real64)Ticks / (real64)GlobalFrequency;
}

struct win32_viewport
{
    int X, Y, Width, Height;
};

internal win32_viewport
Win32FitBuffer(int Width, int Height)
{
    win32_viewport Result = {};
    if (Width <= 0 || Height <= 0) return Result;
    Result.Width = Width;
    Result.Height = Height;
    if ((int64_t)Width * BufferHeight > (int64_t)Height * BufferWidth)
        Result.Width = MulDiv(Height, BufferWidth, BufferHeight);
    else
        Result.Height = MulDiv(Width, BufferHeight, BufferWidth);
    Result.X = (Width - Result.Width) / 2;
    Result.Y = (Height - Result.Height) / 2;
    return Result;
}

internal win32_viewport
Win32GetViewport(HWND Window)
{
    RECT Client = {};
    GetClientRect(Window, &Client);
    return Win32FitBuffer(Client.right, Client.bottom);
}

#include "win32_game_code.inl"
#include "win32_input.inl"
#include "win32_audio.inl"
#include "win32_replay.inl"

struct win32_app
{
    HWND Window;
    win32_path Directory;
    win32_game_code Game;
    win32_reload_result ReloadStatus;
    LONGLONG CheckDLLAt;
    win32_sound_output Sound;
    win32_replay Replay;
    win32_xinput XInput;
    game_memory Memory;
    thread_context Thread;
    game_input LastInput;
    bool Paused, Muted, ShowStats, CleanView;
    int MonitorHz;
    real32 dt;
    real64 FrameMS, MegaCycles;
    const wchar_t *Notice;
    LONGLONG NoticeUntil;
};

internal bool
Win32AllocateGameMemory(game_memory *Memory)
{
    // 只有平台申请和释放内存。永久区不能依赖 DLL 装载地址，也不保存平台函数指针。
    uint8 *Storage = (uint8 *)VirtualAlloc(0, PermanentSize + TransientSize,
                                         MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!Storage) return false;
    Memory->PermanentStorageSize = PermanentSize;
    Memory->PermanentStorage = Storage;
    Memory->TransientStorageSize = TransientSize;
    Memory->TransientStorage = Storage + PermanentSize;
#if HANDMADE_INTERNAL
    Memory->DEBUGPlatformReadEntireFile = DEBUGPlatformReadEntireFile;
    Memory->DEBUGPlatformFreeFileMemory = DEBUGPlatformFreeFileMemory;
    Memory->DEBUGPlatformWriteEntireFile = DEBUGPlatformWriteEntireFile;
#endif
    return true;
}

internal void
Win32Notify(win32_app *App, const wchar_t *Text)
{
    App->Notice = Text;
    App->NoticeUntil = Win32Clock().QuadPart + 2 * GlobalFrequency;
    OutputDebugStringW(Text);
    OutputDebugStringW(L"\n");
}

#include "win32_display.inl"

internal void
Win32UpdateGameCode(win32_app *App, LONGLONG Now)
{
    if (Now < App->CheckDLLAt) return;
    win32_reload_result Result = Win32CheckGameCode(&App->Directory, &App->Game);
    if (Result == Reload_Installed)
    {
        if (App->Game.Generation > 1) Win32Notify(App, L"已热重载 · 保留当前游戏状态");
        OutputDebugStringA("HandMadeGame: installed.\n");
    }
    else if (Result != App->ReloadStatus && Result != Reload_Unchanged)
    {
        OutputDebugStringA("HandMadeGame: update unavailable or rejected.\n");
    }
    App->ReloadStatus = Result;
    App->CheckDLLAt = Now + (Result == Reload_Invalid || Result == Reload_Incompatible ?
                             GlobalFrequency : GlobalFrequency / 10);
}

internal void
Win32HandleCommands(win32_app *App, win32_commands Commands)
{
    if (Commands.Pause) App->Paused = !App->Paused;
    if (Commands.Mute) App->Muted = !App->Muted;
    if (Commands.ShowStats)
    {
        App->ShowStats = !App->ShowStats;
        App->CleanView = false;
    }
    if (Commands.CleanView) App->CleanView = !App->CleanView;
    if (!App->Game.DLL) return;

    win32_replay *Replay = &App->Replay;
    if (Commands.Slot)
    {
        if (Replay->Mode == Replay_Live) Replay->Slot = Commands.Slot;
        else Win32Notify(App, L"请先按 L 回到实时操作，再切换录制槽");
    }
    if (!Commands.CycleReplay && !Commands.Play) return;

    if (Replay->Mode == Replay_Playing)
    {
        Win32EndPlayback(Replay);
        Win32Notify(App, L"已回到实时操作");
    }
    else if (Replay->Mode == Replay_Live && Commands.CycleReplay)
    {
        if (!Win32BeginRecording(Replay, &App->Directory, &App->Game.Info, &App->Memory))
            Win32Notify(App, L"无法录制，请检查程序目录写入权限和可用空间");
    }
    else
    {
        if (Replay->Mode == Replay_Recording && !Win32EndRecording(Replay, true))
        {
            Win32Notify(App, L"没有录到完整输入，已保留原文件");
            return;
        }
        if (!Win32BeginPlayback(Replay, &App->Directory, &App->Game.Info))
            Win32Notify(App, L"录制不存在、损坏或与当前版本不兼容");
    }
}

// 物理输入单独双缓冲。回放只覆盖传给游戏的副本，停止时没有“粘住”的方向键。
internal game_input
Win32GameInput(win32_app *App, const game_input *Live)
{
    game_input Input = *Live;
    win32_replay *Replay = &App->Replay;
    if (Replay->Mode == Replay_Recording)
    {
        if (!Win32RecordInput(Replay, Live))
            Win32Notify(App, L"录制写入失败，已保留原文件");
        else if (Replay->Mode == Replay_Live)
            Win32Notify(App, L"录制达到大小上限，已保存完整帧并停止录制");
    }
    else if (Replay->Mode == Replay_Playing && !Win32PlaybackInput(Replay, &App->Memory, &Input))
        Win32Notify(App, L"录制帧无效，已停止回放");
    return Input;
}

internal void
Win32RefreshTiming(HWND Window, win32_app *App)
{
    HDC DC = GetDC(Window);
    int Hz = DC ? GetDeviceCaps(DC, VREFRESH) : 0;
    if (DC) ReleaseDC(Window, DC);
    MONITORINFOEXW Monitor = {};
    Monitor.cbSize = sizeof(Monitor);
    DEVMODEW Mode = {};
    Mode.dmSize = sizeof(Mode);
    if (GetMonitorInfoW(MonitorFromWindow(Window, MONITOR_DEFAULTTONEAREST), &Monitor) &&
        EnumDisplaySettingsW(Monitor.szDevice, ENUM_CURRENT_SETTINGS, &Mode) && Mode.dmDisplayFrequency > 1)
    {
        Hz = (int)Mode.dmDisplayFrequency;
    }
    // 沿用课程里的半刷新率。驱动未报告时按 60 Hz；限制异常值，给音频留出安全余量。
    App->MonitorHz = Hz > 1 ? Hz : 60;
    int TargetHz = App->MonitorHz / 2;
    if (TargetHz < 15) TargetHz = 15;
    if (TargetHz > 120) TargetHz = 120;
    App->dt = 1.0f / (real32)TargetHz;
}

internal void
Win32WaitUntil(LONGLONG Deadline)
{
    for (;;)
    {
        real64 RemainingMS = Win32Seconds(Deadline - Win32Clock().QuadPart) * 1000.0;
        if (RemainingMS <= 0) break;
        if (RemainingMS >= 1.5) Sleep((DWORD)(RemainingMS - 0.5));
        else if (RemainingMS >= 0.6) Sleep(1);
        else YieldProcessor();
    }
}

global_variable win32_app GlobalApp;

internal LRESULT CALLBACK
WindowMainWindowCallback(HWND Window, UINT Message, WPARAM WParam, LPARAM LParam)
{
    switch (Message)
    {
        case WM_CLOSE:
        case WM_DESTROY:
        {
            GlobalRunning = false;
            if (Message == WM_DESTROY) PostQuitMessage(0);
            return 0;
        }
        case WM_ACTIVATEAPP:
        {
            GlobalActive = WParam != 0;
            GlobalInputReset = GlobalClockReset = true;
            if (!GlobalActive) Win32StopSound(&GlobalApp.Sound);
        } break;
        case WM_ENTERSIZEMOVE:
        case WM_ENTERMENULOOP:
        {
            Win32StopSound(&GlobalApp.Sound);
            GlobalInputReset = true;
        } break;
        case WM_SIZE:
        case WM_EXITSIZEMOVE:
        case WM_EXITMENULOOP:
        case WM_DISPLAYCHANGE:
        {
            GlobalClockReset = true;
        } break;
        case WM_ERASEBKGND: return 1;
        case WM_PAINT:
        {
            PAINTSTRUCT Paint;
            HDC DC = BeginPaint(Window, &Paint);
            Win32DisplayBufferInWindow(Window, DC);
            EndPaint(Window, &Paint);
            return 0;
        }
        default: break; // 未处理的消息交还系统，包括 Alt+F4
    }
    return DefWindowProcW(Window, Message, WParam, LParam);
}

internal HWND
Win32CreateWindow(HINSTANCE Instance)
{
    WNDCLASSW Class = {};
    Class.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    Class.lpfnWndProc = WindowMainWindowCallback;
    Class.hInstance = Instance;
    Class.hCursor = LoadCursorW(0, MAKEINTRESOURCEW(32512));
    Class.lpszClassName = L"HandmadeHeroWindowClass";
    if (!RegisterClassW(&Class)) return 0;
    RECT Work = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &Work, 0);
    RECT Size = {0, 0, BufferWidth, BufferHeight};
    AdjustWindowRectEx(&Size, WS_OVERLAPPEDWINDOW, FALSE, 0);
    int Width = Size.right - Size.left, Height = Size.bottom - Size.top;
    if (Width > Work.right - Work.left || Height > Work.bottom - Work.top)
    {
        win32_viewport Fit = Win32FitBuffer((Work.right - Work.left) * 9 / 10,
                                            (Work.bottom - Work.top) * 9 / 10);
        Width = Width - BufferWidth + Fit.Width;
        Height = Height - BufferHeight + Fit.Height;
    }
    return CreateWindowExW(0, Class.lpszClassName, L"HandMade  /  Day 025",
                           WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, Width, Height,
                           0, 0, Instance, 0);
}

internal void
Win32Run(HWND Window, win32_app *App)
{
    game_input Inputs[2] = {};
    game_input *Old = Inputs, *New = Inputs + 1;
    LONGLONG LastFlip = Win32Clock().QuadPart, Deadline = LastFlip;
    uint64 LastCycles = __rdtsc();
    bool TimerActive = timeBeginPeriod(1) == TIMERR_NOERROR;
    GlobalClockReset = true;

    while (GlobalRunning)
    {
        win32_commands Commands = {};
        Win32BeginInput(New, Old, App->dt);
        Win32PumpMessages(Window, New, &Commands);
        if (!GlobalRunning) break;

        LONGLONG Now = Win32Clock().QuadPart;
        if (GlobalClockReset)
        {
            Win32RefreshTiming(Window, App);
            LastFlip = Deadline = Now;
            LastCycles = __rdtsc();
            GlobalClockReset = false;
        }
        New->dtForFrame = App->dt;
        if (IsIconic(Window))
        {
            Win32StopSound(&App->Sound);
            // 最小化时不渲染、不推进录制，等系统唤醒。
            MsgWaitForMultipleObjectsEx(0, 0, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            GlobalClockReset = true;
            continue;
        }
        Win32UpdateGameCode(App, Now);
        if (GlobalActive)
        {
            Win32HandleCommands(App, Commands);
            Win32PollPads(&App->XInput, New, Now);
        }
        else
        {
            // 在 VS 里改 DLL 时仍能看到循环播放。后台不读手柄、不发声、不记录空帧。
            // 实时演示没有操作时降到 15 Hz，回放会用录下来的 dt 覆盖这个值。
            *New = {};
            New->dtForFrame = 1.0f / 15;
            Win32StopSound(&App->Sound);
        }
        game_input *Live = New;
        New = Old;
        Old = Live;

        if (App->Paused || !App->Game.DLL || (!GlobalActive && App->Replay.Mode == Replay_Recording))
        {
            Win32StopSound(&App->Sound);
            Win32ComposeFrame(App);
            Win32Present(Window);
            MsgWaitForMultipleObjectsEx(0, 0, 100, QS_ALLINPUT, MWMO_INPUTAVAILABLE);
            LastFlip = Deadline = Win32Clock().QuadPart;
            LastCycles = __rdtsc();
            continue;
        }

        App->LastInput = Win32GameInput(App, Live);
        real32 dt = App->LastInput.dtForFrame;
        LONGLONG Period = llround((real64)dt * (real64)GlobalFrequency);
        if (Now - Deadline > Period) Deadline = Now; // 断点之后不补一串过期帧
        Deadline += Period;

        App->Game.UpdateAndRender(&App->Thread, &App->Memory, &App->LastInput, &GlobalDisplay.Buffer);
        if (GlobalActive)
        {
            LONGLONG AudioTime = Win32Clock().QuadPart;
            if (Win32Seconds(AudioTime - LastFlip) > 0.25) Win32StopSound(&App->Sound);
            HRESULT AudioResult = Win32StreamSound(&App->Sound, &App->Thread, &App->Memory,
                                                  App->Game.GetSoundSamples, dt,
                                                  (real32)Win32Seconds(Deadline - AudioTime), App->Muted);
            if (FAILED(AudioResult)) Win32HandleAudioFailure(&App->Sound, AudioResult);
        }
        Win32ComposeFrame(App);
        Win32WaitUntil(Deadline);
        Win32Present(Window);

        LONGLONG Flip = Win32Clock().QuadPart;
        uint64 Cycles = __rdtsc();
        App->FrameMS = 1000.0 * Win32Seconds(Flip - LastFlip);
        App->MegaCycles = (real64)(Cycles - LastCycles) / 1000000.0;
        LastFlip = Flip;
        LastCycles = Cycles;
    }

    if (App->Replay.Mode == Replay_Recording) Win32EndRecording(&App->Replay, true);
    if (App->Replay.Mode == Replay_Playing) Win32EndPlayback(&App->Replay);
    if (TimerActive) timeEndPeriod(1);
}

#include "../tests/win32_tests.inl"

int WINAPI
WinMain(HINSTANCE Instance, HINSTANCE, LPSTR CommandLine, int Show)
{
    SetProcessDPIAware();
    LARGE_INTEGER Frequency;
    if (!QueryPerformanceFrequency(&Frequency)) return 1;
    GlobalFrequency = Frequency.QuadPart;
    win32_app *App = &GlobalApp;
    if (!Win32GetEXEDirectory(&App->Directory)) return 1;
    if (lstrcmpiA(CommandLine, "--self-test") == 0) return Win32RunTests(&App->Directory);
    if (lstrcmpiA(CommandLine, "--make-demo") == 0) return Win32MakeDemo(&App->Directory);

    HWND Window = Win32CreateWindow(Instance);
    App->Window = Window;
    if (!Window || !Win32InitDisplay() || !Win32AllocateGameMemory(&App->Memory))
    {
        MessageBoxW(Window, L"无法创建窗口或分配游戏内存。", L"HandMade", MB_OK | MB_ICONERROR);
        Win32CloseDisplay();
        if (Window) DestroyWindow(Window);
        return 1;
    }
    App->XInput = Win32LoadXinput();
    // 本窗口没有文本输入。仅解除这个 HWND 的输入法上下文，避免拼音候选截走 WASD / L。
    ImmAssociateContext(Window, 0);
    App->Replay.Slot = 1;
    App->Muted = lstrcmpiA(CommandLine, "--mute") == 0;
    if (lstrcmpiA(CommandLine, "--no-audio") != 0 && !Win32InitSound(Window, &App->Sound))
    {
        OutputDebugStringA("DirectSound: initialization failed; continuing without sound.\n");
        Win32CloseSound(&App->Sound);
    }
    Win32UpdateGameCode(App, Win32Clock().QuadPart);
    GlobalRunning = true;
    ShowWindow(Window, Show);
    GlobalActive = GetForegroundWindow() == Window;
    Win32Run(Window, App);

    Win32CloseSound(&App->Sound);
    Win32UnloadGameCode(&App->Game);
    if (App->XInput.Library) FreeLibrary(App->XInput.Library);
    VirtualFree(App->Memory.PermanentStorage, 0, MEM_RELEASE);
    Win32CloseDisplay();
    if (IsWindow(Window)) DestroyWindow(Window);
    return 0;
}
