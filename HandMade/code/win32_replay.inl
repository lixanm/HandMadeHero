/* Day 023–025：L 录制 → 循环 → 实时。只保存开头的状态和逐帧输入，不保存像素。
   快照通过文件映射读写，输入顺序追加。两段放在同一个文件，避免断电后错配两次录制。 */
enum win32_replay_mode { Replay_Live, Replay_Recording, Replay_Playing };

struct win32_replay_header
{
    uint32 Magic, FileVersion, APIVersion, InputSize;
    uint32 StateVersion, StateSize, SnapshotBytes, FrameCount;
    uint32 Checksum;
};

enum { ReplayMagic = 0x31494D48, ReplayVersion = 1, MaxReplayBytes = Megabytes(256) };

struct win32_replay
{
    win32_replay_mode Mode;
    uint32 Slot;
    win32_path Destination, Pending;
    win32_replay_header Header;
    HANDLE Writer;
    const uint8 *View;
    uint32 FrameIndex;
    uint32 LoopCount;
};

// 检查意外截断和内容损坏。累加每一帧，停止录制时不必再读完整文件。
internal uint32
Win32ReplayChecksum(uint32 Value, const void *Data, uint32 Count)
{
    const uint8 *Bytes = (const uint8 *)Data;
    while (Count--) Value = (Value ^ *Bytes++) * 16777619u;
    return Value;
}

internal bool
Win32ReplayPath(win32_path *Path, const win32_path *Directory, uint32 Slot)
{
    if (Slot < 1 || Slot > 4) return false;
    wchar_t Name[32];
    swprintf_s(Name, ArrayCount(Name), L"loop_%u.hmi", Slot);
    return Win32JoinPath(Path, Directory, Name);
}

internal void
Win32EndPlayback(win32_replay *Replay)
{
    if (Replay->View) UnmapViewOfFile(Replay->View);
    Replay->View = 0;
    Replay->Mode = Replay_Live;
}

internal bool
Win32EndRecording(win32_replay *Replay, bool Commit, bool ReplaceExisting = true)
{
    Assert(Replay->Mode == Replay_Recording);
    Replay->Mode = Replay_Live;
    LARGE_INTEGER Begin = {};
    bool Complete = Commit && Replay->Header.FrameCount &&
                    SetFilePointerEx(Replay->Writer, Begin, 0, FILE_BEGIN) &&
                    Win32WriteAll(Replay->Writer, &Replay->Header, sizeof(Replay->Header)) &&
                    FlushFileBuffers(Replay->Writer);
    CloseHandle(Replay->Writer);
    Replay->Writer = 0;
    DWORD Flags = MOVEFILE_WRITE_THROUGH;
    if (ReplaceExisting) Flags |= MOVEFILE_REPLACE_EXISTING;
    if (Complete && MoveFileExW(Replay->Pending.Text, Replay->Destination.Text, Flags))
        return true;

    // 文件来自本次 CREATE_NEW。零帧、写盘失败或取消时保留原来的可用录制。
    DeleteFileW(Replay->Pending.Text);
    return false;
}

internal bool
Win32BeginRecording(win32_replay *Replay, const win32_path *Directory,
                    const game_dll_info *Info, const game_memory *Memory)
{
    if (Replay->Mode != Replay_Live ||
        !Win32ReplayPath(&Replay->Destination, Directory, Replay->Slot)) return false;

    wchar_t Name[80];
    swprintf_s(Name, ArrayCount(Name), L"loop_%u_%lu_%lld.tmp", Replay->Slot,
               GetCurrentProcessId(), Win32Clock().QuadPart);
    if (!Win32JoinPath(&Replay->Pending, Directory, Name)) return false;
    HANDLE File = CreateFileW(Replay->Pending.Text, GENERIC_READ | GENERIC_WRITE, 0, 0,
                              CREATE_NEW, FILE_ATTRIBUTE_NORMAL, 0);
    if (File == INVALID_HANDLE_VALUE) return false;
    Replay->Writer = File;
    Replay->Mode = Replay_Recording;
    Replay->FrameIndex = Replay->LoopCount = 0;
    win32_replay_header *Header = &Replay->Header;
    *Header = {ReplayMagic, ReplayVersion, HandMadeAPIVersion, sizeof(game_input),
               Info->StateVersion, Info->StateSize, PermanentSize, 0, 0};

    // 先映射前缀。解除映射之后才扩展文件，避免每帧重建映射。
    DWORD Prefix = sizeof(*Header) + Header->SnapshotBytes;
    HANDLE Mapping = CreateFileMappingW(File, 0, PAGE_READWRITE, 0, Prefix, 0);
    bool Saved = false;
    if (Mapping)
    {
        uint8 *View = (uint8 *)MapViewOfFile(Mapping, FILE_MAP_WRITE, 0, 0, Prefix);
        if (View)
        {
            Header->Checksum = Win32ReplayChecksum(2166136261u, Memory->PermanentStorage, Header->SnapshotBytes);
            CopyMemory(View, Header, sizeof(*Header));
            CopyMemory(View + sizeof(*Header), Memory->PermanentStorage, Header->SnapshotBytes);
            Saved = UnmapViewOfFile(View) != 0;
        }
        CloseHandle(Mapping);
    }

    LARGE_INTEGER Offset;
    Offset.QuadPart = Prefix;
    if (Saved && SetFilePointerEx(File, Offset, 0, FILE_BEGIN)) return true;
    return Win32EndRecording(Replay, false);
}

internal bool
Win32RecordInput(win32_replay *Replay, const game_input *Input, uint32 Limit = MaxReplayBytes)
{
    win32_replay_header *Header = &Replay->Header;
    uint64 NewSize = sizeof(*Header) + Header->SnapshotBytes +
                     ((uint64)Header->FrameCount + 1) * sizeof(*Input);
    if (NewSize > Limit) return Win32EndRecording(Replay, true);
    if (!Win32WriteAll(Replay->Writer, Input, sizeof(*Input)))
        return Win32EndRecording(Replay, false);

    Header->Checksum = Win32ReplayChecksum(Header->Checksum, Input, sizeof(*Input));
    Replay->FrameIndex = ++Header->FrameCount;
    return true;
}

internal bool
Win32ValidateReplay(const uint8 *View, uint32 Size, const game_dll_info *Info)
{
    if (Size < sizeof(win32_replay_header) || Size > MaxReplayBytes) return false;
    const win32_replay_header *Header = (const win32_replay_header *)View;
    if (Header->Magic != ReplayMagic || Header->FileVersion != ReplayVersion ||
        Header->APIVersion != HandMadeAPIVersion || Header->InputSize != sizeof(game_input) ||
        Header->StateVersion != Info->StateVersion || Header->StateSize != Info->StateSize ||
        Header->SnapshotBytes != PermanentSize || !Header->FrameCount) return false;
    uint64 Expected = sizeof(*Header) + Header->SnapshotBytes + (uint64)Header->FrameCount * sizeof(game_input);
    if (Expected != Size) return false;
    return Header->Checksum == Win32ReplayChecksum(2166136261u, View + sizeof(*Header),
                                                  Size - (uint32)sizeof(*Header));
}

internal bool
Win32BeginPlayback(win32_replay *Replay, const win32_path *Directory, const game_dll_info *Info)
{
    if (Replay->Mode != Replay_Live ||
        !Win32ReplayPath(&Replay->Destination, Directory, Replay->Slot)) return false;

    HANDLE File = CreateFileW(Replay->Destination.Text, GENERIC_READ, FILE_SHARE_READ, 0,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, 0);
    if (File == INVALID_HANDLE_VALUE) return false;
    LARGE_INTEGER Size;
    if (GetFileSizeEx(File, &Size) && Size.QuadPart >= (int64_t)sizeof(win32_replay_header) &&
        Size.QuadPart <= MaxReplayBytes)
    {
        HANDLE Mapping = CreateFileMappingW(File, 0, PAGE_READONLY, 0, 0, 0);
        if (Mapping)
        {
            const uint8 *View = (const uint8 *)MapViewOfFile(Mapping, FILE_MAP_READ, 0, 0, 0);
            if (View)
            {
                if (Win32ValidateReplay(View, (uint32)Size.QuadPart, Info))
                {
                    Replay->Header = *(const win32_replay_header *)View;
                    Replay->FrameIndex = Replay->LoopCount = 0;
                    Replay->View = View;
                    Replay->Mode = Replay_Playing;
                }
                else UnmapViewOfFile(View);
            }
            CloseHandle(Mapping);
        }
    }
    CloseHandle(File);
    return Replay->Mode == Replay_Playing;
}

internal bool
Win32PlaybackInput(win32_replay *Replay, game_memory *Memory, game_input *Input)
{
    if (Replay->FrameIndex == Replay->Header.FrameCount)
    {
        Replay->FrameIndex = 0;
        ++Replay->LoopCount;
    }
    const uint8 *Snapshot = Replay->View + sizeof(win32_replay_header);
    const uint8 *Frames = Snapshot + Replay->Header.SnapshotBytes;
    game_input Frame;
    CopyMemory(&Frame, Frames + Replay->FrameIndex * sizeof(Frame), sizeof(Frame));
    if (!(Frame.dtForFrame >= 1.0f / 240 && Frame.dtForFrame <= 0.1f) ||
        Frame.MouseX < 0 || Frame.MouseX >= BufferWidth || Frame.MouseY < 0 || Frame.MouseY >= BufferHeight)
    {
        Win32EndPlayback(Replay);
        return false;
    }

    if (!Replay->FrameIndex)
    {
        // 第一次进入回放和每次跨过末帧，恢复同一份起点，再消费第 0 帧。
        CopyMemory(Memory->PermanentStorage, Snapshot, Replay->Header.SnapshotBytes);
        ZeroMemory(Memory->TransientStorage, (SIZE_T)Memory->TransientStorageSize);
    }
    *Input = Frame;
    ++Replay->FrameIndex;
    return true;
}
