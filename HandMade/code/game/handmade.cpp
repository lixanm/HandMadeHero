/* 游戏 DLL。Day 023 的练习：边回放边改 JumpSpeed，观察同一段输入的效果。
   保持此文件可以单独编译。窗口、手柄、声卡、读盘的细节都在平台层。 */
#include "../handmade.h"
#include <math.h>

// 热重载练习只改这里的数值，保存后执行 HandMade\build.bat game。
internal const real32 JumpSpeed = 720.0f;    // 像素/秒
internal const real32 Gravity = 1600.0f;    // 像素/秒²
internal const uint32 SquareColor = 0x00FFF4DC;

// 快照只含值。不要把 DLL 中的函数/字符串地址留在这个结构里。
// 布局或字段含义变动时修改 StateVersion，退出再重启，避免用新布局解释旧内存。
internal const uint32 StateVersion = 1;
struct game_state
{
    uint32 Initialized;
    real32 BlueOffset, GreenOffset;
    real32 PlayerX, Height, VelocityY;
    real32 ToneHz, Phase, Gain;
    uint32 SquareWave;
};

extern "C" __declspec(dllexport) GAME_GET_INFO(GameGetInfo)
{
    static const game_dll_info Info =
    {
        HandMadeAPIVersion, sizeof(game_memory), sizeof(game_input),
        StateVersion, sizeof(game_state)
    };
    return &Info;
}

internal real32
DigitalAxis(game_button_state Negative, game_button_state Positive)
{
    // 同一帧内按下又抬起也移动一步。只有抬起的那一帧不多走一步。
    bool Minus = Negative.EndedDown || WasPressed(Negative);
    bool Plus = Positive.EndedDown || WasPressed(Positive);
    return (Plus ? 1.0f : 0.0f) - (Minus ? 1.0f : 0.0f);
}

internal real32
Clamp(real32 Low, real32 Value, real32 High)
{
    return Value < Low ? Low : (Value > High ? High : Value);
}

// 原来 Day 004 的渐变仍按行写入。每行用 Pitch 找起点，不能假定没有填充。
internal void
RenderWeirdGradient(game_offscreen_buffer *Buffer, int BlueOffset, int GreenOffset)
{
    uint8 *Row = (uint8 *)Buffer->Memory;
    for (int Y = 0; Y < Buffer->Height; ++Y)
    {
        uint32 *Pixel = (uint32 *)Row;
        uint32 Green = (uint32)(uint8)(Y + GreenOffset) << 8;
        for (int X = 0; X < Buffer->Width; ++X)
        {
            *Pixel++ = Green | (uint8)(X + BlueOffset);
        }
        Row += Buffer->Pitch;
    }
}

internal void
DrawRectangle(game_offscreen_buffer *Buffer, int Left, int Top, int Right, int Bottom, uint32 Color)
{
    if (Left < 0) Left = 0;
    if (Top < 0) Top = 0;
    if (Right > Buffer->Width) Right = Buffer->Width;
    if (Bottom > Buffer->Height) Bottom = Buffer->Height;
    if (Left >= Right || Top >= Bottom) return;

    uint8 *Row = (uint8 *)Buffer->Memory + (size_t)Top * Buffer->Pitch;
    for (int Y = Top; Y < Bottom; ++Y)
    {
        uint32 *Pixel = (uint32 *)Row + Left;
        for (int X = Left; X < Right; ++X) *Pixel++ = Color;
        Row += Buffer->Pitch;
    }
}

extern "C" __declspec(dllexport) GAME_UPDATE_AND_RENDER(GameUpdateAndRender)
{
    Assert(Memory->PermanentStorageSize >= sizeof(game_state));
    game_state *State = (game_state *)Memory->PermanentStorage;
    if (!State->Initialized)
    {
        State->PlayerX = 0.5f * (real32)Buffer->Width;
        State->ToneHz = 256.0f;
        State->Initialized = true;
    }

    real32 MoveX = 0, MoveY = 0;
    bool Jump = false;
    for (uint32 Index = 0; Index < ArrayCount(Input->Controllers); ++Index)
    {
        const game_controller_input *Pad = Input->Controllers + Index;
        if (!Pad->IsConnected) continue;

        if (Pad->IsAnalog)
        {
            MoveX += Pad->StickAverageX;
            MoveY += Pad->StickAverageY;
        }
        else
        {
            MoveX += DigitalAxis(Pad->MoveLeft, Pad->MoveRight);
            MoveY += DigitalAxis(Pad->MoveDown, Pad->MoveUp);
        }
        MoveX += DigitalAxis(Pad->ActionLeft, Pad->ActionRight);
        MoveY += DigitalAxis(Pad->LeftShoulder, Pad->RightShoulder);
        Jump |= WasPressed(Pad->Start) || WasPressed(Pad->ActionDown) || WasPressed(Pad->ActionUp);
    }

    MoveX = Clamp(-1, MoveX, 1);
    MoveY = Clamp(-1, MoveY, 1);
    real32 dt = Input->dtForFrame;
    // 控制在一个颜色周期内，即使连续跑几天也不会丢掉小数步进或整数溢出。
    State->BlueOffset = fmodf(State->BlueOffset + MoveX * 120.0f * dt + 256.0f, 256.0f);
    State->GreenOffset = fmodf(State->GreenOffset + MoveY * 120.0f * dt + 256.0f, 256.0f);

    const int Radius = 26;
    const int Ground = Buffer->Height * 4 / 5;
    State->PlayerX = Clamp((real32)Radius, State->PlayerX + MoveX * 360.0f * dt,
                           (real32)(Buffer->Width - Radius));
    if (Jump && State->Height == 0.0f)
    {
        State->VelocityY = JumpSpeed;
    }
    State->Height += State->VelocityY * dt - 0.5f * Gravity * dt * dt;
    State->VelocityY -= Gravity * dt;
    if (State->Height <= 0)
    {
        State->Height = 0;
        State->VelocityY = 0;
    }

    State->ToneHz = 256.0f + MoveY * 128.0f + State->Height * 0.75f;
    if (WasPressed(Input->SwitchWave)) State->SquareWave = !State->SquareWave;

    RenderWeirdGradient(Buffer, (int)State->BlueOffset, (int)State->GreenOffset);

    // 画一条基线和投影，调试腾空高度时可以清楚地看到起落点。
    int X = (int)roundf(State->PlayerX);
    int Y = Ground - (int)roundf(State->Height);
    int Shadow = Radius + 6 - (int)Clamp(0, State->Height * 0.10f, 22);
    uint32 Ink = 0x00132135;
    DrawRectangle(Buffer, 0, Ground, Buffer->Width, Ground + 3, Ink);
    DrawRectangle(Buffer, X - Shadow, Ground - 2, X + Shadow, Ground + 6, Ink);
    DrawRectangle(Buffer, X - Radius, Y - 2 * Radius, X + Radius, Y, Ink);
    DrawRectangle(Buffer, X - Radius + 4, Y - 2 * Radius + 4, X + Radius - 4, Y - 4, SquareColor);

    // Day 025：画出已录制的鼠标位置与 5 个键。黑边里的鼠标不参与绘制。
    if (Input->MouseInBuffer)
    {
        for (uint32 Index = 0; Index < ArrayCount(Input->MouseButtons); ++Index)
        {
            if (Input->MouseButtons[Index].EndedDown)
            {
                int Left = Input->MouseX + 12 * (int)Index;
                DrawRectangle(Buffer, Left, Input->MouseY, Left + 10, Input->MouseY + 10, Ink);
                DrawRectangle(Buffer, Left + 2, Input->MouseY + 2, Left + 8, Input->MouseY + 8, SquareColor);
            }
        }
    }
}

extern "C" __declspec(dllexport) GAME_GET_SOUND_SAMPLES(GameGetSoundSamples)
{
    game_state *State = (game_state *)Memory->PermanentStorage;
    const real32 Tau = 6.28318530718f;
    real32 Step = Tau * State->ToneHz / (real32)SoundBuffer->SamplesPerSecond;
    // 静音是实时选择。即使刚从有声录制恢复了 Gain，也不能漏出一个短音。
    if (SoundBuffer->Muted) State->Gain = 0.0f;
    real32 GainTarget = SoundBuffer->Muted ? 0.0f : 1.0f;
    int16 *Out = SoundBuffer->Samples;
    for (int I = 0; I < SoundBuffer->SampleCount; ++I)
    {
        // 改频率只改下一步的步长，不能用新频率重新解释此前的全部采样。
        real32 Wave = State->SquareWave ? (State->Phase < 0.5f * Tau ? 0.65f : -0.65f)
                                        : sinf(State->Phase);
        State->Gain += Clamp(-0.004f, GainTarget - State->Gain, 0.004f);
        int16 Value = (int16)(Wave * State->Gain * 1250.0f);
        *Out++ = Value;
        *Out++ = Value;
        State->Phase += Step;
        if (State->Phase >= Tau) State->Phase -= Tau;
    }
}
