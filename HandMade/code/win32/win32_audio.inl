/* Day 007–009、012、019–020。平台决定写在哪里、写多少；DLL 只管生成样本。 */
enum
{
    SoundRate = 48000,
    SoundFrameBytes = 2 * sizeof(int16),
    SoundBufferBytes = SoundRate * SoundFrameBytes // 一秒容量，实际只提前写几帧
};

struct win32_audio_marker
{
    DWORD Play, Write, Start, Count;
    bool Resync;
};

struct win32_sound_output
{
    HMODULE Library;
    LPDIRECTSOUND Device;
    LPDIRECTSOUNDBUFFER Buffer;
    int16 *Samples;
    bool Playing;
    DWORD NextByte;
    win32_audio_marker Markers[12];
    uint32 MarkerIndex;
    uint32 ResyncCount;
};

internal void
Win32StopSound(win32_sound_output *Sound)
{
    if (Sound->Buffer && Sound->Playing) Sound->Buffer->Stop();
    Sound->Playing = false;
    Sound->NextByte = 0;
}

internal void
Win32CloseSound(win32_sound_output *Sound)
{
    Win32StopSound(Sound);
    if (Sound->Buffer) Sound->Buffer->Release();
    if (Sound->Device) Sound->Device->Release();
    if (Sound->Library) FreeLibrary(Sound->Library);
    if (Sound->Samples) VirtualFree(Sound->Samples, 0, MEM_RELEASE);
    *Sound = {};
}

internal bool
Win32InitSound(HWND Window, win32_sound_output *Sound)
{
    Sound->Library = LoadLibraryExW(L"dsound.dll", 0, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!Sound->Library) return false;

    typedef HRESULT WINAPI direct_sound_create(LPCGUID, LPDIRECTSOUND *, LPUNKNOWN);
    direct_sound_create *Create = (direct_sound_create *)GetProcAddress(Sound->Library, "DirectSoundCreate");
    if (!Create || FAILED(Create(0, &Sound->Device, 0))) return false;

    WAVEFORMATEX Format = {};
    Format.wFormatTag = WAVE_FORMAT_PCM;
    Format.nChannels = 2;
    Format.nSamplesPerSec = SoundRate;
    Format.wBitsPerSample = 16;
    Format.nBlockAlign = SoundFrameBytes;
    Format.nAvgBytesPerSec = Format.nSamplesPerSec * Format.nBlockAlign;

    if (SUCCEEDED(Sound->Device->SetCooperativeLevel(Window, DSSCL_PRIORITY)))
    {
        DSBUFFERDESC Desc = {};
        Desc.dwSize = sizeof(Desc);
        Desc.dwFlags = DSBCAPS_PRIMARYBUFFER;
        LPDIRECTSOUNDBUFFER Primary = 0;
        if (SUCCEEDED(Sound->Device->CreateSoundBuffer(&Desc, &Primary, 0)))
        {
            if (FAILED(Primary->SetFormat(&Format)))
                OutputDebugStringA("DirectSound: using the default primary format.\n");
            Primary->Release();
        }
    }
    else if (FAILED(Sound->Device->SetCooperativeLevel(Window, DSSCL_NORMAL))) return false;

    DSBUFFERDESC Desc = {};
    Desc.dwSize = sizeof(Desc);
    Desc.dwFlags = DSBCAPS_GETCURRENTPOSITION2;
    Desc.dwBufferBytes = SoundBufferBytes;
    Desc.lpwfxFormat = &Format;
    if (FAILED(Sound->Device->CreateSoundBuffer(&Desc, &Sound->Buffer, 0))) return false;
    Sound->Samples = (int16 *)VirtualAlloc(0, SoundBufferBytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    return Sound->Samples != 0;
}

// 把环上的点换算成“从播放头向前走几字节”。跨环时也能在同一条数轴上比较。
internal DWORD
Win32RingDistance(DWORD From, DWORD To)
{
    return (To + SoundBufferBytes - From) % SoundBufferBytes;
}

internal DWORD
Win32SoundBytes(real32 Seconds)
{
    return (DWORD)ceilf(Seconds * SoundRate) * SoundFrameBytes;
}

internal win32_audio_marker
Win32PlanSound(DWORD PlayCursor, DWORD WriteCursor, DWORD NextByte,
               real32 SecondsPerFrame, real32 SecondsToFlip)
{
    win32_audio_marker Plan = {};
    Plan.Play = PlayCursor - PlayCursor % SoundFrameBytes;
    Plan.Write = WriteCursor;
    DWORD FrameBytes = Win32SoundBytes(SecondsPerFrame);
    DWORD WriteLead = Win32RingDistance(Plan.Play, WriteCursor);
    // 本机游标以 10 ms 为单位推进。高刷屏上帧间隔可能只有 8–12 ms，
    // 只留一帧的 1/3 不足以覆盖跨两次设备更新的情况。给取整和调度留余量。
    real32 SafetySeconds = SecondsPerFrame / 3.0f;
    if (SafetySeconds < 0.014f) SafetySeconds = 0.014f;
    DWORD Safety = Win32SoundBytes(SafetySeconds);
    DWORD SafeLead = (WriteLead + Safety + SoundFrameBytes - 1) / SoundFrameBytes * SoundFrameBytes;

    // 低延迟设备按下一次显示时刻推算；高延迟设备优先保证不碰已经提交的声音。
    if (SecondsToFlip < 0) SecondsToFlip = 0;
    if (SecondsToFlip > SecondsPerFrame) SecondsToFlip = SecondsPerFrame;
    DWORD FlipLead = Win32SoundBytes(SecondsToFlip);
    DWORD Target = (SafeLead > FlipLead ? SafeLead : FlipLead) + FrameBytes;
    if (Target >= SoundBufferBytes) return Plan;

    DWORD Start = Win32RingDistance(Plan.Play, NextByte);
    if (Start < WriteLead + Win32SoundBytes(0.001f) || Start > SoundBufferBytes / 2)
    {
        // 调试断点或长帧后，把已经落在播放头后面的写点移回安全区。
        Start = (WriteLead + Win32SoundBytes(0.002f) + SoundFrameBytes - 1) /
                SoundFrameBytes * SoundFrameBytes;
        Plan.Resync = true;
    }
    Plan.Start = (Plan.Play + Start) % SoundBufferBytes;
    if (Start < Target) Plan.Count = Target - Start;
    return Plan;
}

internal HRESULT
Win32CopySound(LPDIRECTSOUNDBUFFER Buffer, DWORD Start, DWORD Count, const void *Source)
{
    void *First = 0, *Second = 0;
    DWORD FirstSize = 0, SecondSize = 0;
    HRESULT Result = Buffer->Lock(Start, Count, &First, &FirstSize, &Second, &SecondSize, 0);
    if (FAILED(Result)) return Result;

    bool Valid = FirstSize + SecondSize == Count &&
                 FirstSize % SoundFrameBytes == 0 && SecondSize % SoundFrameBytes == 0;
    Assert(Valid);
    if (Valid)
    {
        // 同一次生成的音频分两段拷贝。跨过次缓冲末端时相位不会跳变。
        if (FirstSize) CopyMemory(First, Source, FirstSize);
        if (SecondSize) CopyMemory(Second, (const uint8 *)Source + FirstSize, SecondSize);
    }
    Result = Buffer->Unlock(First, FirstSize, Second, SecondSize);
    return Valid ? Result : E_FAIL;
}

internal HRESULT
Win32StreamSound(win32_sound_output *Sound, thread_context *Thread, game_memory *Memory,
                 game_get_sound_samples *Generate, real32 dt, real32 SecondsToFlip, bool Muted)
{
    if (!Sound->Buffer || !Generate) return S_FALSE;
    win32_audio_marker Plan = {};
    if (!Sound->Playing)
    {
        HRESULT Result = Sound->Buffer->SetCurrentPosition(0);
        if (FAILED(Result)) return Result;
        ZeroMemory(Sound->Samples, SoundBufferBytes);
        Result = Win32CopySound(Sound->Buffer, 0, SoundBufferBytes, Sound->Samples);
        if (FAILED(Result)) return Result;
        Plan.Count = Win32SoundBytes(2 * dt > 0.060f ? 2 * dt : 0.060f);
    }
    else
    {
        DWORD Play, Write;
        HRESULT Result = Sound->Buffer->GetCurrentPosition(&Play, &Write);
        if (FAILED(Result)) return Result;
        Plan = Win32PlanSound(Play, Write, Sound->NextByte, dt, SecondsToFlip);
    }

    Sound->Markers[Sound->MarkerIndex++ % ArrayCount(Sound->Markers)] = Plan;
    if (!Plan.Count) return S_OK;
    if (Plan.Resync) ++Sound->ResyncCount;
    Assert(Plan.Count <= SoundBufferBytes && Plan.Count % SoundFrameBytes == 0);

    game_sound_output_buffer Output = {};
    Output.SamplesPerSecond = SoundRate;
    Output.SampleCount = (int)(Plan.Count / SoundFrameBytes);
    Output.Samples = Sound->Samples;
    Output.Muted = Muted;
    Generate(Thread, Memory, &Output);

    HRESULT Result = Win32CopySound(Sound->Buffer, Plan.Start, Plan.Count, Sound->Samples);
    if (FAILED(Result)) return Result;
    Sound->NextByte = (Plan.Start + Plan.Count) % SoundBufferBytes;
    if (!Sound->Playing)
    {
        Result = Sound->Buffer->Play(0, 0, DSBPLAY_LOOPING);
        Sound->Playing = SUCCEEDED(Result);
    }
    return Result;
}

internal void
Win32HandleAudioFailure(win32_sound_output *Sound, HRESULT Error)
{
    Win32StopSound(Sound);
    // Restore 之后的内容不能复用。Playing 为 false，下一帧会重新清零、预填和播放。
    if (Error == DSERR_BUFFERLOST && SUCCEEDED(Sound->Buffer->Restore())) return;
    OutputDebugStringA("DirectSound: streaming failed; continuing without sound.\n");
    Win32CloseSound(Sound);
}
