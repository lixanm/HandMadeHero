/* 游戏渲染仍使用自己的 VirtualAlloc 后备缓冲。
   只在平台侧叠加快捷键和游标图，F3 可以直接显示未经标注的游戏像素。 */
struct win32_display
{
    game_offscreen_buffer Buffer;
    BITMAPINFO Info;
    HDC Overlay;
    HBITMAP Bitmap;
    HGDIOBJ OldBitmap;
    HFONT Label, Heading, Mono;
    void *Pixels;
    void *Presented;
    wchar_t Title[160];
};
global_variable win32_display GlobalDisplay;

internal HFONT
Win32Font(int Height, int Weight, const wchar_t *Name)
{
    return CreateFontW(-Height, 0, 0, 0, Weight, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
                       OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                       DEFAULT_PITCH, Name);
}

internal bool
Win32InitDisplay()
{
    win32_display *D = &GlobalDisplay;
    D->Buffer.Width = BufferWidth;
    D->Buffer.Height = BufferHeight;
    D->Buffer.Pitch = BufferWidth * sizeof(uint32);
    D->Buffer.Memory = VirtualAlloc(0, (SIZE_T)D->Buffer.Pitch * BufferHeight,
                                    MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
    if (!D->Buffer.Memory) return false;

    BITMAPINFOHEADER *Header = &D->Info.bmiHeader;
    Header->biSize = sizeof(*Header);
    Header->biWidth = BufferWidth;
    Header->biHeight = -BufferHeight; // top-down，和游戏坐标系一致
    Header->biPlanes = 1;
    Header->biBitCount = 32;
    Header->biCompression = BI_RGB;
    D->Presented = D->Buffer.Memory;
    D->Overlay = CreateCompatibleDC(0);
    D->Bitmap = CreateDIBSection(0, &D->Info, DIB_RGB_COLORS, &D->Pixels, 0, 0);
    if (!D->Overlay || !D->Bitmap) return false;
    D->OldBitmap = SelectObject(D->Overlay, D->Bitmap);
    D->Label = Win32Font(18, FW_NORMAL, L"Microsoft YaHei UI");
    D->Heading = Win32Font(23, FW_BOLD, L"Microsoft YaHei UI");
    D->Mono = Win32Font(19, FW_SEMIBOLD, L"Consolas");
    SetBkMode(D->Overlay, TRANSPARENT);
    return D->OldBitmap && D->Label && D->Heading && D->Mono;
}

internal void
Win32CloseDisplay()
{
    win32_display *D = &GlobalDisplay;
    if (D->OldBitmap) SelectObject(D->Overlay, D->OldBitmap);
    if (D->Overlay) DeleteDC(D->Overlay);
    if (D->Bitmap) DeleteObject(D->Bitmap);
    if (D->Label) DeleteObject(D->Label);
    if (D->Heading) DeleteObject(D->Heading);
    if (D->Mono) DeleteObject(D->Mono);
    if (D->Buffer.Memory) VirtualFree(D->Buffer.Memory, 0, MEM_RELEASE);
    *D = {};
}

internal void
Win32DisplayBufferInWindow(HWND Window, HDC DC)
{
    if (!GlobalDisplay.Presented || !DC) return;
    win32_viewport V = Win32GetViewport(Window);
    if (!V.Width || !V.Height) return;
    RECT Client = {};
    GetClientRect(Window, &Client);
    // 只擦除上下或左右的黑边，宽高为奇数时两侧可能相差一个像素。
    if (V.Y > 0) PatBlt(DC, 0, 0, Client.right, V.Y, BLACKNESS);
    if (V.X > 0) PatBlt(DC, 0, 0, V.X, Client.bottom, BLACKNESS);
    if (V.X + V.Width < Client.right)
        PatBlt(DC, V.X + V.Width, 0, Client.right - V.X - V.Width, Client.bottom, BLACKNESS);
    if (V.Y + V.Height < Client.bottom)
        PatBlt(DC, 0, V.Y + V.Height, Client.right, Client.bottom - V.Y - V.Height, BLACKNESS);

    SetStretchBltMode(DC, COLORONCOLOR);
    StretchDIBits(DC, V.X, V.Y, V.Width, V.Height, 0, 0, BufferWidth, BufferHeight,
                  GlobalDisplay.Presented, &GlobalDisplay.Info, DIB_RGB_COLORS, SRCCOPY);
}

internal void
Win32Present(HWND Window)
{
    HDC DC = GetDC(Window);
    if (DC)
    {
        Win32DisplayBufferInWindow(Window, DC);
        ReleaseDC(Window, DC);
    }
}

internal void
Win32Bar(int X, int Y, int W, int H, COLORREF Color)
{
    RECT R = {X, Y, X + W, Y + H};
    SetDCBrushColor(GlobalDisplay.Overlay, Color);
    FillRect(GlobalDisplay.Overlay, &R, (HBRUSH)GetStockObject(DC_BRUSH));
}

internal void
Win32Text(HFONT Font, int X, int Y, COLORREF Color, const wchar_t *Text)
{
    HDC DC = GlobalDisplay.Overlay;
    SelectObject(DC, Font);
    SetTextColor(DC, Color);
    TextOutW(DC, X, Y, Text, lstrlenW(Text));
}

internal const COLORREF Panel = RGB(12, 22, 36);
internal const COLORREF White = RGB(242, 248, 251);
internal const COLORREF Dim = RGB(173, 195, 212);
internal const COLORREF Cyan = RGB(72, 224, 213);
internal const COLORREF Amber = RGB(255, 198, 87);
internal const COLORREF Coral = RGB(255, 117, 106);

internal void
Win32CursorLine(DWORD ByteOffset, int Y, COLORREF Color)
{
    Assert(ByteOffset < SoundBufferBytes);
    int X = MulDiv((int)ByteOffset, 535, SoundBufferBytes);
    Win32Bar(60 + X, Y, 2, 5, Color);
}

internal void
Win32DrawStats(const win32_app *App)
{
    win32_display *D = &GlobalDisplay;
    const win32_sound_output *Sound = &App->Sound;
    const game_input *Input = &App->LastInput;
    wchar_t Line[144];
    Win32Bar(32, 32, 592, 432, Panel);
    Win32Bar(32, 32, 4, 432, Cyan);
    Win32Text(D->Heading, 60, 52, White, L"平台调试");
    Win32Text(D->Mono, 488, 56, Cyan, L"DAY 025");
    real64 FPS = App->FrameMS > 0 ? 1000.0 / App->FrameMS : 0;
    swprintf_s(Line, ArrayCount(Line), L"%3d Hz    %5.1f fps    %5.2f ms    %6.2f Mcycles",
               App->MonitorHz, FPS, App->FrameMS, App->MegaCycles);
    Win32Text(D->Mono, 60, 96, White, Line);
    swprintf_s(Line, ArrayCount(Line), L"Mouse  %4d, %3d    Wheel %4d    Pads  %u %u %u %u",
               Input->MouseX, Input->MouseY, Input->MouseZ, Input->Controllers[1].IsConnected,
               Input->Controllers[2].IsConnected, Input->Controllers[3].IsConnected,
               Input->Controllers[4].IsConnected);
    Win32Text(D->Mono, 60, 123, Dim, Line);
    Win32Bar(60, 158, 536, 1, RGB(46, 63, 82));

    Win32Text(D->Label, 60, 173, White, L"播放头");
    Win32Text(D->Label, 156, 173, Amber, L"声卡写头");
    Win32Text(D->Label, 270, 173, Cyan, L"本帧写入区间");
    Win32Bar(60, 210, 536, 72, RGB(28, 43, 61));
    if (Sound->Buffer)
    {
        // 横轴是环形缓冲的一圈。最近的帧在最下行，跨过末尾的区间画成两段。
        for (uint32 I = 0; I < ArrayCount(Sound->Markers); ++I)
        {
            const win32_audio_marker *M = Sound->Markers + ((Sound->MarkerIndex + I) % ArrayCount(Sound->Markers));
            int Y = 210 + 6 * (int)I;
            int Begin = MulDiv((int)M->Start, 536, SoundBufferBytes);
            int End = MulDiv((int)(M->Start + M->Count), 536, SoundBufferBytes);
            if (End > 536)
            {
                Win32Bar(60, Y, End - 536, 4, Cyan);
                End = 536;
            }
            if (End > Begin) Win32Bar(60 + Begin, Y, End - Begin, 4, Cyan);
            Win32CursorLine(M->Play, Y, White);
            Win32CursorLine(M->Write, Y, Amber);
        }
        swprintf_s(Line, ArrayCount(Line), L"48 kHz   PCM 16   resync %u   DLL #%u",
                   Sound->ResyncCount, App->Game.Generation);
    }
    else
    {
        swprintf_s(Line, ArrayCount(Line), L"Audio offline    DLL #%u", App->Game.Generation);
    }
    Win32Text(D->Mono, 60, 292, Dim, Line);
    Win32Text(D->Label, 60, 335, White, L"1–4  选择录制槽      L  录制 / 回放 / 停止      K  读取录制");
    Win32Text(D->Label, 60, 370, White, L"P  暂停或继续          M  静音                         F2  切换波形");
    Win32Text(D->Label, 60, 405, Dim, L"F1  收起面板            F3  隐藏提示                  Alt+F4  退出");
}

internal void
Win32ComposeFrame(win32_app *App)
{
    win32_display *D = &GlobalDisplay;
    win32_replay *R = &App->Replay;
    const wchar_t *Mode = R->Mode == Replay_Recording ? L"REC" :
                          R->Mode == Replay_Playing ? L"PLAY" : L"LIVE";
    COLORREF Accent = R->Mode == Replay_Recording ? Coral : R->Mode == Replay_Playing ? Amber : Cyan;
    wchar_t Line[160];
    const wchar_t *Warning = 0;
    if (!App->Game.DLL) Warning = L"等待有效的 HandMadeGame.dll，请在解决方案中生成游戏项目";
    else if (App->ReloadStatus == Reload_Incompatible) Warning = L"接口或状态布局已改变，当前仍使用旧 DLL，请重新构建并重启";
    else if (App->ReloadStatus == Reload_Invalid) Warning = L"新 DLL 无效，当前仍使用旧代码";
    else if (App->ReloadStatus == Reload_Unavailable) Warning = L"无法读取新 DLL，当前仍使用旧代码";
    else if (!App->Game.LiveDirectory.Text[0]) Warning = L"程序目录不可写，已关闭热重载";

    swprintf_s(Line, ArrayCount(Line), L"HandMade  /  Day 025    |    %s %02u    |    DLL #%u%s%s%s",
               Mode, R->Slot, App->Game.Generation, App->Paused ? L"    |    PAUSED" : L"",
               Warning ? L"    |    DLL WARNING" : L"",
               !App->Sound.Buffer ? L"    |    NO AUDIO" : (App->Muted ? L"    |    MUTED" : L""));
    if (lstrcmpW(Line, D->Title) != 0)
    {
        wcscpy_s(D->Title, ArrayCount(D->Title), Line);
        SetWindowTextW(App->Window, D->Title);
    }
    if (App->CleanView && !Warning && !App->Paused)
    {
        D->Presented = D->Buffer.Memory;
        return;
    }

    // 在离屏副本一次合成完，再贴到窗口。调试文字不会改动游戏的渲染结果。
    CopyMemory(D->Pixels, D->Buffer.Memory, (size_t)BufferHeight * D->Buffer.Pitch);
    Win32Bar(0, 646, 1280, 74, Panel);
    Win32Bar(28, 675, 12, 12, Accent);
    swprintf_s(Line, ArrayCount(Line), L"%-4s  %02u", Mode, R->Slot);
    Win32Text(D->Mono, 54, 670, Accent, Line);
    Win32Bar(167, 666, 1, 32, RGB(59, 78, 98));
    if (R->Mode == Replay_Playing)
    {
        swprintf_s(Line, ArrayCount(Line), L"循环 %u      第 %u / %u 帧        L  停止回放",
                   R->LoopCount + 1, R->FrameIndex, R->Header.FrameCount);
        Win32Bar(0, 642, (int)((uint64)1280 * R->FrameIndex / R->Header.FrameCount), 4, Accent);
    }
    else if (R->Mode == Replay_Recording)
        swprintf_s(Line, ArrayCount(Line), L"已录制 %u 帧        L  开始循环回放", R->FrameIndex);
    else
        wcscpy_s(Line, ArrayCount(Line), L"A D  移动      空格  跳跃      W S  音高      L  录制      P  暂停      F1  调试");
    Win32Text(D->Label, 196, 668, White, Line);
    Win32Text(D->Label, 990, 668, Dim, !App->Sound.Buffer ? L"无音频" : App->Muted ? L"M  已静音" : L"M  静音");
    swprintf_s(Line, ArrayCount(Line), L"DLL  #%02u", App->Game.Generation);
    Win32Text(D->Mono, 1142, 670, Dim, Line);
    if (App->ShowStats) Win32DrawStats(App);

    if (!Warning && App->Paused) Warning = L"已暂停   ·   按 P 继续";
    if (!Warning && Win32Clock().QuadPart < App->NoticeUntil) Warning = App->Notice;
    if (Warning)
    {
        Win32Bar(290, 480, 700, 54, Panel);
        Win32Text(D->Label, 314, 493, Amber, Warning);
    }
    GdiFlush();
    D->Presented = D->Pixels;
}
