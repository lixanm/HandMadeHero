/* Day 011–025：EXE 和 DLL 共同编译的接口。这里不包含任何 Windows 头文件。 */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define internal static
#define global_variable static
#define ArrayCount(A) (sizeof(A) / sizeof((A)[0]))
#define Megabytes(N) ((N) * 1024u * 1024u)

typedef int16_t int16;
typedef int32_t int32;
typedef uint8_t uint8;
typedef uint32_t uint32;
typedef uint64_t uint64;
typedef float real32;
typedef double real64;

#if HANDMADE_SLOW
#include <assert.h>
#define Assert(Expression) assert(Expression)
#else
#define Assert(Expression) ((void)0)
#endif

// Day 025 先把调用上下文传过边界。此阶段只有一个主线程。
struct thread_context
{
    uint32 ThreadIndex;
};

// 第 0 行在最上面，像素为 0x00RRGGBB。Pitch 是跨一整行的字节数。
struct game_offscreen_buffer
{
    void *Memory;
    int Width, Height, Pitch;
};

struct game_sound_output_buffer
{
    int SamplesPerSecond;
    int SampleCount; // 采样帧数。每一帧依次写左声道和右声道。
    int16 *Samples;
    bool Muted;
};

struct game_button_state
{
    uint32 HalfTransitionCount;
    uint32 EndedDown;
};

inline bool
WasPressed(game_button_state Button)
{
    // 同一帧按下又松开，此时 EndedDown 为 0，但仍然要响应一次。
    return Button.HalfTransitionCount > 1 ||
           (Button.HalfTransitionCount == 1 && Button.EndedDown);
}

struct game_controller_input
{
    uint32 IsConnected;
    uint32 IsAnalog;
    real32 StickAverageX, StickAverageY;
    union
    {
        game_button_state Buttons[12];
        struct
        {
            game_button_state MoveUp, MoveDown, MoveLeft, MoveRight;
            game_button_state ActionUp, ActionDown, ActionLeft, ActionRight;
            game_button_state LeftShoulder, RightShoulder;
            game_button_state Back, Start;
        };
    };
};

// 会按帧写入回放。只存定宽的值，不放指针、设备句柄或平台热键。
struct game_input
{
    real32 dtForFrame;
    game_controller_input Controllers[5]; // 0 是键盘，1–4 对应四个手柄
    game_button_state MouseButtons[5];
    int32 MouseX, MouseY, MouseZ;          // 后备缓冲坐标、本帧滚轮增量
    uint32 MouseInBuffer;
    game_button_state SwitchWave;
};
static_assert(sizeof(game_controller_input) == 16 + 12 * sizeof(game_button_state),
              "Keep the controller button array in sync with its named fields");

#if HANDMADE_INTERNAL
struct debug_read_file_result
{
    uint32 ContentsSize;
    void *Contents;
};
typedef debug_read_file_result debug_read_entire_file(thread_context *, const char *);
typedef void debug_free_file_memory(thread_context *, void *);
typedef bool debug_write_entire_file(thread_context *, const char *, uint32, const void *);
#endif

struct game_memory
{
    uint64 PermanentStorageSize;
    void *PermanentStorage; // 进程持有，跨 DLL 重载保留，回放时恢复
    uint64 TransientStorageSize;
    void *TransientStorage; // 每帧可丢弃的临时数据
#if HANDMADE_INTERNAL
    debug_read_entire_file *DEBUGPlatformReadEntireFile;
    debug_free_file_memory *DEBUGPlatformFreeFileMemory;
    debug_write_entire_file *DEBUGPlatformWriteEntireFile;
#endif
};

// 改接口时递增版本并重建两端。相同大小但含义变化的字段也算接口变更。
internal const uint32 HandMadeAPIVersion = 1;
struct game_dll_info
{
    uint32 APIVersion, MemorySize, InputSize;
    uint32 StateVersion, StateSize;
};

// 一个签名只有一份定义。__cdecl 在 Win32 与 x64 上都用 C 导出名称。
#define GAME_GET_INFO(Name) const game_dll_info *Name(void)
#define GAME_UPDATE_AND_RENDER(Name) void Name(thread_context *Thread, game_memory *Memory, \
    const game_input *Input, game_offscreen_buffer *Buffer)
#define GAME_GET_SOUND_SAMPLES(Name) void Name(thread_context *Thread, game_memory *Memory, \
    game_sound_output_buffer *SoundBuffer)
typedef GAME_GET_INFO(game_get_info);
typedef GAME_UPDATE_AND_RENDER(game_update_and_render);
typedef GAME_GET_SOUND_SAMPLES(game_get_sound_samples);
