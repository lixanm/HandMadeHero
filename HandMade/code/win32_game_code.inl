/* Day 015 / 021–024。编入 win32_handmade.cpp，只有平台层能看见这些文件和模块句柄。 */
struct win32_path
{
    wchar_t Text[MAX_PATH];
};

internal bool
Win32GetEXEDirectory(win32_path *Directory)
{
    DWORD Count = GetModuleFileNameW(0, Directory->Text, ArrayCount(Directory->Text));
    if (!Count || Count >= ArrayCount(Directory->Text)) return false;
    while (Count && Directory->Text[Count - 1] != L'\\') --Count;
    if (!Count) return false;
    Directory->Text[Count - 1] = 0;
    return true;
}

internal bool
Win32JoinPath(win32_path *Result, const win32_path *Directory, const wchar_t *Name)
{
    int Prefix = lstrlenW(Directory->Text);
    int Suffix = lstrlenW(Name);
    if (Prefix + Suffix + 2 > (int)ArrayCount(Result->Text)) return false;
    CopyMemory(Result->Text, Directory->Text, Prefix * sizeof(wchar_t));
    Result->Text[Prefix] = L'\\';
    CopyMemory(Result->Text + Prefix + 1, Name, (Suffix + 1) * sizeof(wchar_t));
    return true;
}

internal bool
Win32WriteAll(HANDLE File, const void *Data, DWORD Size)
{
    DWORD Written = 0;
    return WriteFile(File, Data, Size, &Written, 0) && Written == Size;
}

#if HANDMADE_INTERNAL
internal void
DEBUGPlatformFreeFileMemory(thread_context *Thread, void *Memory)
{
    if (Memory) VirtualFree(Memory, 0, MEM_RELEASE);
}

internal debug_read_file_result
DEBUGPlatformReadEntireFile(thread_context *Thread, const char *FileName)
{
    debug_read_file_result Result = {};
    win32_path Path;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, FileName, -1, Path.Text, MAX_PATH))
        return Result;

    HANDLE File = CreateFileW(Path.Text, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (File != INVALID_HANDLE_VALUE)
    {
        LARGE_INTEGER Size;
        if (GetFileSizeEx(File, &Size) && Size.QuadPart >= 0 && Size.QuadPart <= MAXDWORD)
        {
            // 空文件也给一个有效地址，便于与打开失败（空指针）区分。
            DWORD Count = (DWORD)Size.QuadPart;
            void *Contents = VirtualAlloc(0, Count ? Count : 1, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
            if (Contents)
            {
                DWORD BytesRead = 0;
                if (ReadFile(File, Contents, Count, &BytesRead, 0) && BytesRead == Count)
                {
                    Result.Contents = Contents;
                    Result.ContentsSize = Count;
                }
                else DEBUGPlatformFreeFileMemory(Thread, Contents);
            }
        }
        CloseHandle(File);
    }
    return Result;
}

internal bool
DEBUGPlatformWriteEntireFile(thread_context *Thread, const char *FileName, uint32 Size, const void *Contents)
{
    win32_path Path;
    if (!MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, FileName, -1, Path.Text, MAX_PATH))
        return false;
    HANDLE File = CreateFileW(Path.Text, GENERIC_WRITE, 0, 0, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, 0);
    if (File == INVALID_HANDLE_VALUE) return false;
    bool Result = Win32WriteAll(File, Contents, Size);
    CloseHandle(File);
    return Result;
}
#endif

struct win32_game_code
{
    HMODULE DLL;
    FILETIME LastWriteTime;
    DWORD FileSize;
    uint32 Generation;
    win32_path LiveDirectory;
    game_dll_info Info;
    game_update_and_render *UpdateAndRender;
    game_get_sound_samples *GetSoundSamples;
};

internal void
Win32UnloadGameCode(win32_game_code *Game)
{
    if (Game->DLL) FreeLibrary(Game->DLL);
    // 只清理本进程本次创建的两个副本，不枚举目录、不碰构建输出。
    if (Game->LiveDirectory.Text[0])
    {
        win32_path Path;
        if (Win32JoinPath(&Path, &Game->LiveDirectory, L"HandMadeGame.dll")) DeleteFileW(Path.Text);
        if (Win32JoinPath(&Path, &Game->LiveDirectory, L"HandMadeGame.pdb")) DeleteFileW(Path.Text);
        RemoveDirectoryW(Game->LiveDirectory.Text);
    }
    *Game = {};
}

internal bool
Win32CompatibleGame(const game_dll_info *Info, const win32_game_code *Current)
{
    if (!Info || Info->APIVersion != HandMadeAPIVersion ||
        Info->MemorySize != sizeof(game_memory) || Info->InputSize != sizeof(game_input) ||
        !Info->StateSize || Info->StateSize > PermanentSize) return false;

    return !Current->DLL || (Info->StateVersion == Current->Info.StateVersion &&
                              Info->StateSize == Current->Info.StateSize);
}

enum win32_reload_result
{
    Reload_Unchanged, Reload_Installed, Reload_Unavailable, Reload_Invalid, Reload_Incompatible
};

internal win32_reload_result
Win32CheckGameCode(const win32_path *Directory, win32_game_code *Game)
{
    win32_path Source;
    WIN32_FILE_ATTRIBUTE_DATA Attr;
    if (!Win32JoinPath(&Source, Directory, L"HandMadeGame.dll") ||
        !GetFileAttributesExW(Source.Text, GetFileExInfoStandard, &Attr))
    {
        return Reload_Unavailable;
    }
    if (Game->DLL && CompareFileTime(&Game->LastWriteTime, &Attr.ftLastWriteTime) == 0 &&
        Game->FileSize == Attr.nFileSizeLow) return Reload_Unchanged;

    // 链接器还在写时打开会失败，留到下一次检查。复制期间禁止改写或替换源文件。
    HANDLE SourceHandle = CreateFileW(Source.Text, GENERIC_READ, FILE_SHARE_READ, 0, OPEN_EXISTING, 0, 0);
    if (SourceHandle == INVALID_HANDLE_VALUE) return Reload_Unavailable;

    win32_game_code Next = {};
    Next.Generation = Game->Generation + 1;
    Next.FileSize = GetFileSize(SourceHandle, 0);
    GetFileTime(SourceHandle, 0, 0, &Next.LastWriteTime);

    wchar_t Name[80];
    LARGE_INTEGER Stamp = Win32Clock();
    swprintf_s(Name, ArrayCount(Name), L"live_%lu_%lld", GetCurrentProcessId(), Stamp.QuadPart);
    win32_path Folder, LoadPath;
    bool Copied = false;
    if (Win32JoinPath(&Folder, Directory, Name) && Win32JoinPath(&LoadPath, &Folder, L"HandMadeGame.dll") &&
        CreateDirectoryW(Folder.Text, 0))
    {
        Next.LiveDirectory = Folder;
        Copied = CopyFileW(Source.Text, LoadPath.Text, TRUE) != 0;
    }
    else if (!Game->DLL)
    {
        // 只读目录仍可运行。此时加载原文件，无法在运行时替换它。
        LoadPath = Source;
        Copied = true;
    }
    CloseHandle(SourceHandle);
    if (!Copied)
    {
        Win32UnloadGameCode(&Next);
        return Reload_Unavailable;
    }

#if HANDMADE_INTERNAL
    if (Next.LiveDirectory.Text[0])
    {
        win32_path Symbols, LiveSymbols;
        if (Win32JoinPath(&Symbols, Directory, L"HandMadeGame.pdb") &&
            Win32JoinPath(&LiveSymbols, &Folder, L"HandMadeGame.pdb"))
        {
            CopyFileW(Symbols.Text, LiveSymbols.Text, TRUE); // 没有 PDB 也能运行
        }
    }
#endif

    win32_reload_result Result = Reload_Invalid;
    Next.DLL = LoadLibraryExW(LoadPath.Text, 0, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (Next.DLL)
    {
        game_get_info *GetInfo = (game_get_info *)GetProcAddress(Next.DLL, "GameGetInfo");
        Next.UpdateAndRender = (game_update_and_render *)GetProcAddress(Next.DLL, "GameUpdateAndRender");
        Next.GetSoundSamples = (game_get_sound_samples *)GetProcAddress(Next.DLL, "GameGetSoundSamples");
        if (GetInfo && Next.UpdateAndRender && Next.GetSoundSamples)
        {
            const game_dll_info *Info = GetInfo();
            if (Win32CompatibleGame(Info, Game))
            {
                Next.Info = *Info;
                // 只在帧与帧之间切换。先验收新版，再卸载旧版，游戏内存始终属于 EXE。
                Win32UnloadGameCode(Game);
                *Game = Next;
                return Reload_Installed;
            }
            Result = Reload_Incompatible;
        }
    }
    Win32UnloadGameCode(&Next);
    return Result;
}
