/* HandMade.exe --self-test。使用与游戏相同的代码路径，不需要声卡、手柄或可见窗口。 */
internal void
Win32TestLog(const char *Line)
{
    OutputDebugStringA(Line);
    HANDLE Out = GetStdHandle(STD_OUTPUT_HANDLE);
    if (Out && Out != INVALID_HANDLE_VALUE) Win32WriteAll(Out, Line, (DWORD)lstrlenA(Line));
}

#define Check(Expr) do { if (!(Expr)) { \
    Win32TestLog("[FAIL] " #Expr "\n"); return false; } } while (0)

internal bool
Win32TestInput()
{
    game_input Old = {}, Live;
    win32_commands Commands = {};
    Win32BeginInput(&Live, &Old, 1.0f / 30);
    Win32Key(&Live, &Commands, 'D', 0);
    Win32Key(&Live, &Commands, 'D', 1UL << 30);
    Check(Live.Controllers[0].MoveRight.HalfTransitionCount == 1);
    Win32Key(&Live, &Commands, VK_SPACE, 0);
    Win32Key(&Live, &Commands, VK_SPACE, (LPARAM)0xC0000000u);
    Check(WasPressed(Live.Controllers[0].Start) && !Live.Controllers[0].Start.EndedDown);
    Old = Live;
    Win32BeginInput(&Live, &Old, Old.dtForFrame);
    Check(Live.Controllers[0].MoveRight.EndedDown && !WasPressed(Live.Controllers[0].MoveRight));
    Check(!WasPressed(Live.Controllers[0].Start));
    Win32Key(&Live, &Commands, 'L', 1UL << 30);
    Check(!Commands.CycleReplay);

    XINPUT_GAMEPAD Hardware = {};
    game_controller_input *Pad = Live.Controllers + 4;
    Hardware.sThumbLX = XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE;
    Win32ProcessPad(Pad, &Hardware);
    Check(Pad->IsConnected && !Pad->IsAnalog && Pad->StickAverageX == 0);
    Hardware.sThumbLX = -32768;
    Hardware.sThumbLY = 32767;
    Win32ProcessPad(Pad, &Hardware);
    Check(Pad->IsAnalog && Pad->StickAverageX == -1 && Pad->StickAverageY == 1);
    Hardware.wButtons = XINPUT_GAMEPAD_A | XINPUT_GAMEPAD_DPAD_RIGHT;
    Win32ProcessPad(Pad, &Hardware);
    Check(!Pad->IsAnalog && Pad->MoveRight.EndedDown && !Pad->MoveLeft.EndedDown);
    Check(WasPressed(Pad->ActionDown));
    Win32ProcessPad(Pad, 0);
    Check(!Pad->IsConnected && !Pad->ActionDown.EndedDown && !Pad->MoveRight.EndedDown);
    Check(XInputGetStateStub(0, 0) == ERROR_DEVICE_NOT_CONNECTED);

    win32_viewport V = Win32FitBuffer(1000, 1000);
    Check(V.Width == 1000 && V.Height == 563 && V.Y == 218);
    Win32ReadMousePosition(&Live, V, 500, V.Y - 1);
    Check(!Live.MouseInBuffer);
    V = Win32FitBuffer(1920, 720);
    Check(V.Width == 1280 && V.X == 320);
    Win32ReadMousePosition(&Live, V, 960, 360);
    Check(Live.MouseInBuffer && Live.MouseX == 640 && Live.MouseY == 360);
    Win32ReadMousePosition(&Live, V, 1600, 360);
    Check(!Live.MouseInBuffer);
    Check(Win32FitBuffer(0, 500).Width == 0);
    Win32TestLog("[OK] keyboard, XInput, mouse and letterbox\n");
    return true;
}

internal bool
Win32TestSound()
{
    win32_sound_output Empty = {};
    Check(Win32StreamSound(&Empty, 0, 0, 0, 1.0f / 30, 0, false) == S_FALSE);
    Win32CloseSound(&Empty);

    for (int Hz = 15; Hz <= 120; Hz += 15)
    {
        real32 dt = 1.0f / (real32)Hz;
        for (DWORD P = 0; P < SoundBufferBytes; P += 1031)
        {
            for (DWORD Lead = 0; Lead <= 24000; Lead += 1200)
            {
                DWORD W = (P + Lead) % SoundBufferBytes;
                win32_audio_marker M = Win32PlanSound(P, W, 0, dt, dt);
                Check(M.Start < SoundBufferBytes && M.Count < SoundBufferBytes);
                Check(M.Start % SoundFrameBytes == 0 && M.Count % SoundFrameBytes == 0);
                if (M.Count)
                {
                    DWORD Ahead = Win32RingDistance(M.Play, M.Start);
                    Check(Ahead >= Win32RingDistance(M.Play, W));
                    Check(Ahead + M.Count < SoundBufferBytes);
                    DWORD End = (M.Start + M.Count) % SoundBufferBytes;
                    Check(Win32PlanSound(P, W, End, dt, dt).Count == 0);
                }
            }
        }
    }
    win32_audio_marker Wrap = Win32PlanSound(187000, 188000, 191000, 1.0f / 30, 1.0f / 30);
    Check(Wrap.Start + Wrap.Count > SoundBufferBytes);
    Check(Win32PlanSound(8000, 10000, 4000, 1.0f / 30, 0).Resync);
    // 本机 165 Hz、每秒 82 次更新。声卡每次前进 10 或 20 ms，写头领先 30 ms。
    DWORD Next = 0;
    for (DWORD I = 0; I < 820; ++I)
    {
        DWORD Play = ((I * 100 / 82) % 100) * 1920;
        DWORD Write = (Play + 5760) % SoundBufferBytes;
        win32_audio_marker M = Win32PlanSound(Play, Write, Next, 1.0f / 82, 0.01f);
        Check(!I || !M.Resync);
        if (M.Count) Next = (M.Start + M.Count) % SoundBufferBytes;
    }
    Win32TestLog("[OK] offline audio, cursor safety, wrap, late frame and no duplicate write\n");
    return true;
}

internal bool
Win32TestDLL(win32_app *App, const win32_path *Source, const win32_path *Copy)
{
    win32_game_code *Game = &App->Game;
    Check(Win32CheckGameCode(&App->Directory, Game) == Reload_Unavailable);
    Check(CopyFileW(Source->Text, Copy->Text, TRUE));
    Check(Win32CheckGameCode(&App->Directory, Game) == Reload_Installed);
    Check(Game->Generation == 1 && Game->LiveDirectory.Text[0]);
    Check(Win32CheckGameCode(&App->Directory, Game) == Reload_Unchanged);

    game_dll_info Wrong = Game->Info;
    ++Wrong.StateVersion;
    Check(!Win32CompatibleGame(&Wrong, Game));
    Wrong = Game->Info;
    ++Wrong.InputSize;
    Check(!Win32CompatibleGame(&Wrong, Game));

    game_input Input = {};
    Input.dtForFrame = 1.0f / 30;
    Game->UpdateAndRender(&App->Thread, &App->Memory, &Input, &GlobalDisplay.Buffer);
    uint32 Before = Win32ReplayChecksum(0, App->Memory.PermanentStorage, Game->Info.StateSize);
    // 模拟链接只写了一部分，当前入口和状态必须可继续使用。
    HMODULE Original = Game->DLL;
    HANDLE Broken = CreateFileW(Copy->Text, GENERIC_WRITE, 0, 0, TRUNCATE_EXISTING, 0, 0);
    Check(Broken != INVALID_HANDLE_VALUE);
    win32_reload_result Busy = Win32CheckGameCode(&App->Directory, Game);
    CloseHandle(Broken);
    Check(Busy == Reload_Unavailable || Busy == Reload_Unchanged);
    Check(Win32CheckGameCode(&App->Directory, Game) == Reload_Invalid);
    Check(Game->DLL == Original && Game->Generation == 1);
    Game->UpdateAndRender(&App->Thread, &App->Memory, &Input, &GlobalDisplay.Buffer);
    Check(CopyFileW(Source->Text, Copy->Text, FALSE));
    // 构建文件内容相同，但文件时间变化，也必须真的重新加载。
    Game->LastWriteTime = {};
    Check(Win32CheckGameCode(&App->Directory, Game) == Reload_Installed);
    Check(Game->DLL != Original && Game->Generation == 2);
    Check(Win32ReplayChecksum(0, App->Memory.PermanentStorage, Game->Info.StateSize) == Before);
    // 在一帧中轻点 D，按下/抬起各一次。渐变蓝通道必须向前移动。
    Input.Controllers[0].IsConnected = true;
    Input.Controllers[0].MoveRight = {2, 0};
    uint32 *Pixel = (uint32 *)GlobalDisplay.Buffer.Memory;
    uint32 Previous = *Pixel;
    Game->UpdateAndRender(&App->Thread, &App->Memory, &Input, &GlobalDisplay.Buffer);
    Check(*Pixel != Previous);
    Input.Controllers[0].MoveRight = {1, 0};
    Previous = *Pixel;
    Game->UpdateAndRender(&App->Thread, &App->Memory, &Input, &GlobalDisplay.Buffer);
    Check(*Pixel == Previous);
    Win32TestLog("[OK] DLL exports, missing/busy/broken candidate, version guard and state retention\n");
    return true;
}

internal bool
Win32TestSamples(win32_app *App)
{
    int16 PCM[2 * 1600];
    game_sound_output_buffer Sound = {SoundRate, 1600, PCM, false};
    int Crossings = 0;
    int16 Last = 0;
    for (int I = 0; I < 30; ++I)
    {
        App->Game.GetSoundSamples(&App->Thread, &App->Memory, &Sound);
        for (size_t S = 0; S < ArrayCount(PCM) / 2; ++S)
        {
            int16 Sample = PCM[2 * S];
            Check(Sample == PCM[2 * S + 1]);
            if (Sample > 0 && Last <= 0) ++Crossings;
            Last = Sample;
        }
    }
    Check(Crossings >= 255 && Crossings <= 257);
    // 连续写和分段写应该逐样本相等。第二段从非整数周期起步。
    int16 SplitPCM[2 * 1600];
    CopyMemory(App->Memory.TransientStorage, App->Memory.PermanentStorage, PermanentSize);
    App->Game.GetSoundSamples(&App->Thread, &App->Memory, &Sound);
    CopyMemory(App->Memory.PermanentStorage, App->Memory.TransientStorage, PermanentSize);
    game_sound_output_buffer Part = {SoundRate, 733, SplitPCM, false};
    App->Game.GetSoundSamples(&App->Thread, &App->Memory, &Part);
    Part.Samples += 2u * (size_t)Part.SampleCount;
    Part.SampleCount = 1600 - Part.SampleCount;
    App->Game.GetSoundSamples(&App->Thread, &App->Memory, &Part);
    Check(memcmp(PCM, SplitPCM, sizeof(PCM)) == 0);

    game_input Pitch = {};
    Pitch.dtForFrame = 1.0f / 30;
    Pitch.Controllers[0].IsConnected = true;
    Pitch.Controllers[0].MoveUp.EndedDown = true;
    Pitch.SwitchWave = {2, 0};
    App->Game.UpdateAndRender(&App->Thread, &App->Memory, &Pitch, &GlobalDisplay.Buffer);
    App->Game.GetSoundSamples(&App->Thread, &App->Memory, &Sound);
    int Changes = 0;
    for (size_t I = 1; I < ArrayCount(PCM) / 2; ++I)
    {
        Check(PCM[2 * I] == PCM[0] || PCM[2 * I] == -PCM[0]);
        if (PCM[2 * I] != PCM[2 * I - 2]) ++Changes;
    }
    Check(Changes == 25 || Changes == 26); // 384 Hz × 2 次翻转 × 1600 / 48000
    Sound.Muted = true;
    App->Game.GetSoundSamples(&App->Thread, &App->Memory, &Sound);
    for (uint32 Index = 0; Index < ArrayCount(PCM); ++Index) Check(PCM[Index] == 0);
    Win32TestLog("[OK] 256 Hz sine, 384 Hz square, split PCM, stereo and mute\n");
    return true;
}

internal uint32
Win32TestFrame(win32_app *App, const game_input *Input)
{
    game_offscreen_buffer *Buffer = &GlobalDisplay.Buffer;
    App->Game.UpdateAndRender(&App->Thread, &App->Memory, Input, Buffer);
    int16 PCM[2 * 1600];
    game_sound_output_buffer Sound = {SoundRate, 1600, PCM, false};
    App->Game.GetSoundSamples(&App->Thread, &App->Memory, &Sound);
    uint32 Hash = Win32ReplayChecksum(0, App->Memory.PermanentStorage, App->Game.Info.StateSize);
    Hash = Win32ReplayChecksum(Hash, PCM, sizeof(PCM));
    // 每隔 8 行取一条扫描线，包含渐变和方块，避免调试版重复校验几百 MB。
    for (int Y = 0; Y < Buffer->Height; Y += 8)
        Hash = Win32ReplayChecksum(Hash, (uint8 *)Buffer->Memory + (size_t)Y * Buffer->Pitch, Buffer->Width * 4);
    return Hash;
}

internal bool
Win32TestReplay(win32_app *App)
{
    win32_replay *Replay = &App->Replay;
    game_memory *Memory = &App->Memory;
    const game_dll_info *Info = &App->Game.Info;
    Replay->Slot = 4;
    Check(!Win32BeginPlayback(Replay, &App->Directory, Info));
    Check(Win32BeginRecording(Replay, &App->Directory, Info, Memory));
    game_input Live = {};
    Live.dtForFrame = 1.0f / 30;
    Live.Controllers[0].IsConnected = true;
    uint32 Expected[36];
    for (uint32 I = 0; I < ArrayCount(Expected); ++I)
    {
        Live.Controllers[0].MoveRight.EndedDown = I < 15;
        Live.Controllers[0].MoveUp.EndedDown = I > 16;
        Live.Controllers[0].Start = {I == 1 ? 2u : 0u, 0};
        Live.SwitchWave = {I == 20 ? 2u : 0u, 0};
        Live.MouseX = 11 * (int32)I;
        Live.MouseY = 80;
        Live.MouseInBuffer = true;
        Live.MouseButtons[0].EndedDown = I >= 10;
        Check(Win32RecordInput(Replay, &Live));
        Expected[I] = Win32TestFrame(App, &Live);
    }
    Check(Win32EndRecording(Replay, true));
    Check(Expected[0] != Expected[10]);
    Check(Win32BeginRecording(Replay, &App->Directory, Info, Memory));
    Check(!Win32EndRecording(Replay, true)); // 零帧不能覆盖刚写好的录制
    game_dll_info Wrong = *Info;
    ++Wrong.StateVersion;
    Check(!Win32BeginPlayback(Replay, &App->Directory, &Wrong));
    Check(Win32BeginPlayback(Replay, &App->Directory, Info));
    Check(Replay->Header.FrameCount == ArrayCount(Expected));

    for (int Pass = 0; Pass < 3; ++Pass)
    {
        ZeroMemory(Memory->PermanentStorage, PermanentSize);
        for (uint32 I = 0; I < ArrayCount(Expected); ++I)
        {
            game_input Frame;
            Check(Win32PlaybackInput(Replay, Memory, &Frame));
            Check(Win32TestFrame(App, &Frame) == Expected[I]);
        }
    }
    Check(Replay->LoopCount == 2);
    Win32EndPlayback(Replay);
    HANDLE File = CreateFileW(Replay->Destination.Text, GENERIC_WRITE, 0, 0, OPEN_EXISTING, 0, 0);
    Check(File != INVALID_HANDLE_VALUE);
    LARGE_INTEGER Offset;
    Offset.QuadPart = sizeof(win32_replay_header) + PermanentSize;
    bool Damaged = SetFilePointerEx(File, Offset, 0, FILE_BEGIN) && Win32WriteAll(File, "bad!", 4);
    CloseHandle(File);
    Check(Damaged && !Win32BeginPlayback(Replay, &App->Directory, Info));
    Check(!Win32ValidateReplay(0, 0, Info));
    // 用两帧上限复现长录制到头的边界，避免为了测试真的写 256 MB。
    uint32 Limit = sizeof(win32_replay_header) + PermanentSize + 2 * sizeof(game_input);
    Check(Win32BeginRecording(Replay, &App->Directory, Info, Memory));
    for (int I = 0; I < 3; ++I) Check(Win32RecordInput(Replay, &Live, Limit));
    Check(Replay->Mode == Replay_Live && Win32BeginPlayback(Replay, &App->Directory, Info));
    Check(Replay->Header.FrameCount == 2);
    Win32EndPlayback(Replay);
    Win32TestLog("[OK] 36 recorded frames x 3 loops: state, pixels and PCM match; bad data rejected\n");
    return true;
}

#if HANDMADE_INTERNAL
internal bool
Win32TestFiles(win32_app *App)
{
    win32_path Path;
    Check(Win32JoinPath(&Path, &App->Directory, L"读写.bin"));
    char Name[MAX_PATH * 4];
    Check(WideCharToMultiByte(CP_UTF8, 0, Path.Text, -1, Name, sizeof(Name), 0, 0));
    const char Data[] = "test\0data";
    thread_context *Thread = &App->Thread;
    game_memory *Memory = &App->Memory;
    Check(!Memory->DEBUGPlatformReadEntireFile(Thread, Name).Contents);
    Check(Memory->DEBUGPlatformWriteEntireFile(Thread, Name, sizeof(Data), Data));
    debug_read_file_result Read = Memory->DEBUGPlatformReadEntireFile(Thread, Name);
    bool Same = Read.Contents && Read.ContentsSize == sizeof(Data) &&
                memcmp(Read.Contents, Data, sizeof(Data)) == 0;
    Memory->DEBUGPlatformFreeFileMemory(Thread, Read.Contents);
    Check(DeleteFileW(Path.Text));
    Check(Same);
    Win32TestLog("[OK] debug file callbacks, UTF-8 path and embedded NUL\n");
    return true;
}
#endif

internal int
Win32RunTests(const win32_path *Directory)
{
    win32_app Test = {};
    win32_path Source = {}, Copy = {};
    wchar_t Name[64];
    swprintf_s(Name, ArrayCount(Name), L"test_%lu_%lld", GetCurrentProcessId(), Win32Clock().QuadPart);
    if (!Win32JoinPath(&Test.Directory, Directory, Name) ||
        !Win32JoinPath(&Source, Directory, L"HandMadeGame.dll") ||
        !Win32JoinPath(&Copy, &Test.Directory, L"HandMadeGame.dll") ||
        !CreateDirectoryW(Test.Directory.Text, 0))
    {
        Win32TestLog("[FAIL] Cannot create a private test directory.\n");
        return 1;
    }
    bool Passed = Win32TestInput() && Win32TestSound() && Win32InitDisplay() &&
                  Win32AllocateGameMemory(&Test.Memory) &&
                  Win32TestDLL(&Test, &Source, &Copy) && Win32TestSamples(&Test) &&
                  Win32TestReplay(&Test);
#if HANDMADE_INTERNAL
    if (Passed) Passed = Win32TestFiles(&Test);
#endif
    if (Test.Replay.Mode == Replay_Recording) Win32EndRecording(&Test.Replay, false);
    if (Test.Replay.Mode == Replay_Playing) Win32EndPlayback(&Test.Replay);
    if (Test.Replay.Destination.Text[0]) DeleteFileW(Test.Replay.Destination.Text);
    Win32UnloadGameCode(&Test.Game);
    DeleteFileW(Copy.Text);
    if (!RemoveDirectoryW(Test.Directory.Text)) Passed = false;
    if (Test.Memory.PermanentStorage) VirtualFree(Test.Memory.PermanentStorage, 0, MEM_RELEASE);
    Win32CloseDisplay();
    Win32TestLog(Passed ? "[PASS] HandMade self-test\n" : "[FAIL] HandMade self-test\n");
    return Passed ? 0 : 1;
}
#undef Check

// 用真实的录制接口生成练习素材，无需手柄。端点的水平位置和渐变偏移相同。
// --make-demo 只写空的第 4 槽。MoveFileExW 也禁止覆盖，避免两进程同时生成时误写。
internal int
Win32MakeDemo(const win32_path *Directory)
{
    win32_replay Replay = {};
    Replay.Slot = 4;
    win32_game_code Game = {};
    game_memory Memory = {};
    bool Saved = false;
    if (Win32CheckGameCode(Directory, &Game) == Reload_Installed &&
        Win32AllocateGameMemory(&Memory) &&
        Win32BeginRecording(&Replay, Directory, &Game.Info, &Memory))
    {
        game_input Previous = {};
        for (int Frame = 0; Frame < 360; ++Frame)
        {
            game_input Input;
            Win32BeginInput(&Input, &Previous, 1.0f / 60);
            game_controller_input *Keys = Input.Controllers;
            Win32Button(&Keys->MoveRight, (Frame >= 30 && Frame < 105) || Frame >= 285);
            Win32Button(&Keys->MoveLeft, Frame >= 135 && Frame < 285);
            Win32Button(&Keys->MoveUp, Frame >= 105 && Frame < 135);
            Win32Button(&Keys->MoveDown, Frame >= 255 && Frame < 285);
            Win32Button(&Keys->Start, Frame == 42 || Frame == 146 || Frame == 218 || Frame == 290);
            if (!Win32RecordInput(&Replay, &Input)) break;
            Previous = Input;
        }
        if (Replay.Mode == Replay_Recording)
            Saved = Win32EndRecording(&Replay, Replay.FrameIndex == 360, false);
    }
    if (Memory.PermanentStorage) VirtualFree(Memory.PermanentStorage, 0, MEM_RELEASE);
    Win32UnloadGameCode(&Game);
    Win32TestLog(Saved ? "[OK] loop_4.hmi: 360 frames. Press 4 then K.\n" :
                        "[SKIP] Demo not written. Check slot 4, the DLL and directory permissions.\n");
    return Saved ? 0 : 1;
}
