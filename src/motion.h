#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

enum class Look : uint8_t { Mist, Cream, Prism, Paper, Count };
constexpr int lookCount=int(Look::Count);
constexpr const wchar_t* lookNames[lookCount]={L"柔光插畫",L"奶霜公仔",L"星彩動畫",L"平塗貼紙"};

// Model/clip order in the artist export and the native renderer.
enum class Clip : uint8_t {
    Idle, Walk, Run, Sit, Doze, Sleep, Wake, Left, Right, Both, Drag, Wait, Scroll, Meow, Spin, Tumble, Count
};
constexpr int clipCount = int(Clip::Count);
struct ClipInfo { const wchar_t *name, *hint; float seconds, poster; };
inline constexpr ClipInfo clips[clipCount] = {
    {L"待機", L"暫停移動", 4.f, .14f},
    {L"散步", L"緩慢移動滑鼠", .8f, .23f},
    {L"快跑", L"快速移動滑鼠", .5f, .20f},
    {L"坐下", L"讓滑鼠靜止一會兒", 3.f, .55f},
    {L"打盹", L"繼續保持靜止", 2.f, .31f},
    {L"熟睡", L"靜置滑鼠，讓她入睡", 4.f, .55f},
    {L"伸懶腰", L"在睡夢中移動滑鼠", 1.5f, .58f},
    {L"摘星", L"按下滑鼠左鍵", .6f, .36f},
    {L"眨眼", L"按下滑鼠右鍵", .6f, .45f},
    {L"雙手拍", L"按下滑鼠中鍵", .7f, .45f},
    {L"追星", L"按住左鍵拖曳", 1.f, .24f},
    {L"等待", L"系統顯示忙碌游標", 2.f, .28f},
    {L"翻滾", L"捲動滑鼠滾輪", .8f, .49f},
    {L"喵嗚", L"快速按兩下左鍵", 1.2f, .45f},
    {L"轉圈", L"輕輕來回晃動滑鼠", 1.8f, .22f},
    {L"暈頭轉向", L"快速大幅甩動滑鼠", 2.4f, .75f}
};
constexpr const ClipInfo& info(Clip c) { return clips[static_cast<int>(c)]; }

// Rates are in seconds, angles in radians. x faces screen-right. A phase of 1 is the last frame.
struct Pose {
    Clip clip=Clip::Idle, previous=Clip::Idle;
    float phase=0, previousPhase=0, blend=1;
    float yaw=0, pitch=0, gazeX=0, gazeY=0;
    float lean=0; // Normalized lateral momentum [-1,1]
    float direction=1; // +1 / -1 for wheel rotation
};
struct Region { float left=0,top=0,right=0,bottom=0; };
struct Pointer {
    float x=0,y=0;
    bool left=false, right=false, middle=false; // currently held
    bool pressLeft=false, pressRight=false, pressMiddle=false; // edge since last tick
    int wheel=0; // signed, non-zero on scroll
    bool busy=false;
};
struct Companion {
    Pose pose;
    float x=0, y=0; // center of model, physical screen coordinates
    int fps=60;
    bool entered=false; // transitioned this frame
};
