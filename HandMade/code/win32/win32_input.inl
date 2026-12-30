/* Day 006、013、017、024、025。游戏只读 game_input，平台快捷键不进入录制。 */
#define X_INPUT_GET_STATE(Name) DWORD WINAPI Name(DWORD Index, XINPUT_STATE *State)
#define X_INPUT_SET_STATE(Name) DWORD WINAPI Name(DWORD Index, XINPUT_VIBRATION *Vibration)
typedef X_INPUT_GET_STATE(x_input_get_state);
typedef X_INPUT_SET_STATE(x_input_set_state);
internal X_INPUT_GET_STATE(XInputGetStateStub) { return ERROR_DEVICE_NOT_CONNECTED; }
internal X_INPUT_SET_STATE(XInputSetStateStub) { return ERROR_DEVICE_NOT_CONNECTED; }

struct win32_xinput
{
    HMODULE Library;
    x_input_get_state *GetState;
    x_input_set_state *SetState;
    LONGLONG RetryAfter[XUSER_MAX_COUNT];
};

internal win32_xinput
Win32LoadXinput()
{
    win32_xinput Result = {};
    Result.GetState = XInputGetStateStub;
    Result.SetState = XInputSetStateStub;
    const wchar_t *Names[] = {L"xinput1_4.dll", L"xinput1_3.dll", L"xinput9_1_0.dll"};
    for (uint32 Index = 0; Index < ArrayCount(Names); ++Index)
    {
        HMODULE Library = LoadLibraryExW(Names[Index], 0, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!Library) continue;
        x_input_get_state *Get = (x_input_get_state *)GetProcAddress(Library, "XInputGetState");
        if (Get)
        {
            x_input_set_state *Set = (x_input_set_state *)GetProcAddress(Library, "XInputSetState");
            Result.Library = Library;
            Result.GetState = Get;
            if (Set) Result.SetState = Set;
            break;
        }
        FreeLibrary(Library);
    }
    return Result;
}

internal void
Win32Button(game_button_state *Button, bool Down)
{
    if (Button->EndedDown != (uint32)Down)
    {
        Button->EndedDown = Down;
        ++Button->HalfTransitionCount;
    }
}

internal void
Win32BeginInput(game_input *New, const game_input *Old, real32 dt)
{
    *New = {};
    New->dtForFrame = dt;
    New->Controllers[0].IsConnected = true;
    for (uint32 I = 0; I < ArrayCount(New->Controllers); ++I)
    {
        for (uint32 B = 0; B < ArrayCount(New->Controllers[I].Buttons); ++B)
            New->Controllers[I].Buttons[B].EndedDown = Old->Controllers[I].Buttons[B].EndedDown;
    }
    for (uint32 I = 0; I < ArrayCount(New->MouseButtons); ++I)
        New->MouseButtons[I].EndedDown = Old->MouseButtons[I].EndedDown;
    New->SwitchWave.EndedDown = Old->SwitchWave.EndedDown;
}

internal real32
Win32NormalizeStick(SHORT Value, int DeadZone)
{
    // SHORT 的负端多一个值，两个方向要分别归一化。
    if (Value < -DeadZone) return (real32)(Value + DeadZone) / (real32)(32768 - DeadZone);
    if (Value > DeadZone) return (real32)(Value - DeadZone) / (real32)(32767 - DeadZone);
    return 0.0f;
}

internal void
Win32ProcessPad(game_controller_input *Pad, const XINPUT_GAMEPAD *Hardware)
{
    Pad->IsConnected = Hardware != 0;
    WORD Buttons = Hardware ? Hardware->wButtons : 0;
    real32 X = Hardware ? Win32NormalizeStick(Hardware->sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) : 0;
    real32 Y = Hardware ? Win32NormalizeStick(Hardware->sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE) : 0;
    Pad->IsAnalog = X != 0 || Y != 0;
    if (Buttons & (XINPUT_GAMEPAD_DPAD_LEFT | XINPUT_GAMEPAD_DPAD_RIGHT |
                   XINPUT_GAMEPAD_DPAD_UP | XINPUT_GAMEPAD_DPAD_DOWN))
    {
        X = ((Buttons & XINPUT_GAMEPAD_DPAD_RIGHT) ? 1.0f : 0) - ((Buttons & XINPUT_GAMEPAD_DPAD_LEFT) ? 1.0f : 0);
        Y = ((Buttons & XINPUT_GAMEPAD_DPAD_UP) ? 1.0f : 0) - ((Buttons & XINPUT_GAMEPAD_DPAD_DOWN) ? 1.0f : 0);
        Pad->IsAnalog = false;
    }
    Pad->StickAverageX = X;
    Pad->StickAverageY = Y;
    Win32Button(&Pad->MoveLeft, X < -0.5f);
    Win32Button(&Pad->MoveRight, X > 0.5f);
    Win32Button(&Pad->MoveDown, Y < -0.5f);
    Win32Button(&Pad->MoveUp, Y > 0.5f);
    Win32Button(&Pad->ActionDown, (Buttons & XINPUT_GAMEPAD_A) != 0);
    Win32Button(&Pad->ActionRight, (Buttons & XINPUT_GAMEPAD_B) != 0);
    Win32Button(&Pad->ActionLeft, (Buttons & XINPUT_GAMEPAD_X) != 0);
    Win32Button(&Pad->ActionUp, (Buttons & XINPUT_GAMEPAD_Y) != 0);
    Win32Button(&Pad->LeftShoulder, (Buttons & XINPUT_GAMEPAD_LEFT_SHOULDER) != 0);
    Win32Button(&Pad->RightShoulder, (Buttons & XINPUT_GAMEPAD_RIGHT_SHOULDER) != 0);
    Win32Button(&Pad->Back, (Buttons & XINPUT_GAMEPAD_BACK) != 0);
    Win32Button(&Pad->Start, (Buttons & XINPUT_GAMEPAD_START) != 0);
}

internal void
Win32PollPads(win32_xinput *XInput, game_input *Input, LONGLONG Now)
{
    static_assert(ArrayCount(Input->Controllers) == XUSER_MAX_COUNT + 1, "Keyboard needs its own slot");
    for (DWORD Index = 0; Index < XUSER_MAX_COUNT; ++Index)
    {
        // 已连接的手柄逐帧轮询，未连接的插槽每秒重试一次，避免每帧等设备枚举。
        if (Now < XInput->RetryAfter[Index]) continue;
        XINPUT_STATE State;
        bool Connected = XInput->GetState(Index, &State) == ERROR_SUCCESS;
        Win32ProcessPad(Input->Controllers + Index + 1, Connected ? &State.Gamepad : 0);
        if (!Connected) XInput->RetryAfter[Index] = Now + GlobalFrequency;
    }
}

struct win32_commands
{
    bool Pause, Mute, ShowStats, CleanView, CycleReplay, Play;
    uint32 Slot;
};

internal bool
Win32Key(game_input *Input, win32_commands *Commands, WPARAM Key, LPARAM Flags)
{
    bool Down = (Flags & (1ULL << 31)) == 0;
    bool Repeat = Down && (Flags & (1ULL << 30)) != 0;
    if (Repeat) return true;
    game_controller_input *Keyboard = Input->Controllers;
    switch (Key)
    {
        case 'W': Win32Button(&Keyboard->MoveUp, Down); break;
        case 'S': Win32Button(&Keyboard->MoveDown, Down); break;
        case 'A': Win32Button(&Keyboard->MoveLeft, Down); break;
        case 'D': Win32Button(&Keyboard->MoveRight, Down); break;
        case 'Q': Win32Button(&Keyboard->LeftShoulder, Down); break;
        case 'E': Win32Button(&Keyboard->RightShoulder, Down); break;
        case VK_UP: Win32Button(&Keyboard->ActionUp, Down); break;
        case VK_DOWN: Win32Button(&Keyboard->ActionDown, Down); break;
        case VK_LEFT: Win32Button(&Keyboard->ActionLeft, Down); break;
        case VK_RIGHT: Win32Button(&Keyboard->ActionRight, Down); break;
        case VK_ESCAPE: Win32Button(&Keyboard->Back, Down); break;
        case VK_SPACE: Win32Button(&Keyboard->Start, Down); break;
        case VK_F2: Win32Button(&Input->SwitchWave, Down); break;

        case VK_F1: if (Down) Commands->ShowStats = !Commands->ShowStats; break;
        case VK_F3: if (Down) Commands->CleanView = !Commands->CleanView; break;
        case 'P': if (Down) Commands->Pause = !Commands->Pause; break;
        case 'M': if (Down) Commands->Mute = !Commands->Mute; break;
        case 'L': if (Down) Commands->CycleReplay = true; break;
        case 'K': if (Down) Commands->Play = true; break;
        case '1': case '2': case '3': case '4':
            if (Down) Commands->Slot = (uint32)(Key - '0');
            break;
        default: return false;
    }
    return true;
}

internal void
Win32ReadMousePosition(game_input *Input, win32_viewport View, int X, int Y)
{
    X -= View.X;
    Y -= View.Y;
    if (X >= 0 && Y >= 0 && X < View.Width && Y < View.Height)
    {
        Input->MouseInBuffer = true;
        Input->MouseX = X * BufferWidth / View.Width;
        Input->MouseY = Y * BufferHeight / View.Height;
    }
    else
    {
        Input->MouseInBuffer = false;
        Input->MouseX = Input->MouseY = 0;
    }
}

internal void
Win32ResetInputIfNeeded(game_input *Input)
{
    if (GlobalInputReset)
    {
        // Alt+Tab 后排不到旧窗口的抬键消息。先清旧按键，再处理恢复焦点后的第一次输入。
        real32 dt = Input->dtForFrame;
        *Input = {};
        Input->dtForFrame = dt;
        Input->Controllers[0].IsConnected = true;
        GlobalInputReset = false;
    }
}

internal void
Win32PumpMessages(HWND Window, game_input *Input, win32_commands *Commands)
{
    MSG Message;
    while (PeekMessageW(&Message, 0, 0, 0, PM_REMOVE))
    {
        Win32ResetInputIfNeeded(Input);
        if (Message.message == WM_QUIT)
        {
            GlobalRunning = false;
            break;
        }
        // 系统键（包括 Alt+F4）交还 DefWindowProcW。失焦后忽略队列里的旧按键。
        if (Message.message == WM_KEYDOWN || Message.message == WM_KEYUP)
        {
            if (!GlobalActive || Win32Key(Input, Commands, Message.wParam, Message.lParam)) continue;
        }
        if (Message.message == WM_MOUSEWHEEL)
        {
            Input->MouseZ += GET_WHEEL_DELTA_WPARAM(Message.wParam);
            continue;
        }
        TranslateMessage(&Message);
        DispatchMessageW(&Message);
    }
    Win32ResetInputIfNeeded(Input);
    if (!GlobalActive) return;

    POINT Mouse;
    if (GetCursorPos(&Mouse) && ScreenToClient(Window, &Mouse))
        Win32ReadMousePosition(Input, Win32GetViewport(Window), Mouse.x, Mouse.y);
    int Keys[] = {VK_LBUTTON, VK_MBUTTON, VK_RBUTTON, VK_XBUTTON1, VK_XBUTTON2};
    for (uint32 Index = 0; Index < ArrayCount(Keys); ++Index)
    {
        Win32Button(Input->MouseButtons + Index, Input->MouseInBuffer && (GetKeyState(Keys[Index]) & 0x8000) != 0);
    }
}
