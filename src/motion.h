#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

enum class Look : uint8_t { Mist, Cream, Prism, Paper, Cat, Whale, DragonGirl, Dragon, Count };
constexpr int humanLookCount=int(Look::Cat);
constexpr int lookCount=int(Look::Count);
constexpr const wchar_t* lookNames[lookCount]={L"柔光插畫",L"奶霜公仔",L"星彩動畫",L"平塗貼紙",L"星萌貓",L"大肥魚",
    L"白龍・人形",L"白龍・龍形"};
constexpr bool isDragon(Look look) { return look==Look::DragonGirl || look==Look::Dragon; }
constexpr bool isFlat(Look look) { return look==Look::Whale || look==Look::DragonGirl; }
constexpr bool isQuadruped(Look look) { return look==Look::Cat || look==Look::Dragon; }

// Model/clip order in the artist export and the native renderer.
enum class Clip : uint8_t {
    Idle, Walk, Run, Sit, Doze, Sleep, Wake, Left, Right, Both, Drag, Wait, Scroll, Meow, Spin, Tumble, Count
};
constexpr int clipCount = int(Clip::Count);
struct ClipInfo { const wchar_t *name; float seconds, poster; };
inline constexpr ClipInfo clips[clipCount] = {
    {L"待機", 4.f, .14f},
    {L"散步", .8f, .23f},
    {L"快跑", .5f, .20f},
    {L"坐下", 3.f, .55f},
    {L"打盹", 2.f, .31f},
    {L"熟睡", 4.f, .55f},
    {L"伸懶腰", 1.5f, .58f},
    {L"摘星", .6f, .36f},
    {L"眨眼", .6f, .45f},
    {L"雙手拍", .7f, .45f},
    {L"追星", 1.f, .24f},
    {L"等待", 2.f, .28f},
    {L"翻滾", .8f, .49f},
    {L"喵嗚", 1.2f, .45f},
    {L"轉圈", 1.8f, .22f},
    {L"暈頭轉向", 2.4f, .75f}
};
constexpr const ClipInfo& info(Clip c) { return clips[static_cast<int>(c)]; }

constexpr bool isStrike(Clip c) { return c==Clip::Left || c==Clip::Right || c==Clip::Both; }
constexpr bool tracksPress(Look look) { return isQuadruped(look) || isFlat(look); }
constexpr bool aimedStrike(Look look,Clip clip) {
    return tracksPress(look) && isStrike(clip) && (isQuadruped(look) || clip!=Clip::Both);
}
inline constexpr double strikeWindup=.022, strikeImpact=4./60, strikeHold=.10, strikeRelease=.24;
constexpr const wchar_t* clipName(Clip c,Look look) {
    if(isQuadruped(look) && isStrike(c))
        return c==Clip::Left ? L"左爪拍" : c==Clip::Right ? L"右爪拍" : L"雙爪撲";
    if(isDragon(look)) {
        switch(c) {
        case Clip::Left:return L"星光拍";
        case Clip::Right:return L"眨眼重拍";
        case Clip::Both:return L"展翼躍起";
        case Clip::Drag:return L"追星";
        case Clip::Wait:return L"歪頭等候";
        case Clip::Meow:return L"歡呼";
        case Clip::Tumble:return L"暈乎乎";
        default:break;
        }
    }
    if(look==Look::Whale) {
        switch(c) {
        case Clip::Left:return L"水花拍";
        case Clip::Right:return L"眨眼重拍";
        case Clip::Both:return L"最強";
        case Clip::Drag:return L"追泡泡";
        case Clip::Wait:return L"想一想";
        case Clip::Meow:return L"歡呼";
        case Clip::Tumble:return L"暈乎乎";
        default:break;
        }
    }
    return info(c).name;
}
// Reserve the beginning of the 2D rest clips for sitting down and nodding
// off. The desktop can hold the remaining animation for several cycles.
constexpr float restIntro(Clip c) {
    return c==Clip::Sit?.18f:c==Clip::Doze?.20f:0.f;
}
constexpr float poster(Clip c,Look look) {
    if(isFlat(look) && c==Clip::Spin) return isDragon(look)?.30f:.15f;
    return aimedStrike(look,c) ? .08f/info(c).seconds : info(c).poster;
}

// Travel directions for the 2D characters' walk and run. Standalone clips travel left.
enum class Facing : uint8_t { Front, LeftQuarter, Left, Back, Right, RightQuarter };

// Rates are in seconds, angles in radians. x faces screen-right. A phase of 1 is the last frame.
struct Pose {
    Clip clip=Clip::Idle, previous=Clip::Idle;
    float phase=0, previousPhase=0, blend=1;
    float yaw=0, pitch=0, gazeX=0, gazeY=0;
    float lean=0; // Normalized lateral momentum [-1,1]
    float direction=1; // +1 / -1 for wheel rotation
    Facing facing=Facing::Left;
    // Use the hand nearest the click. Zero selects the clip's default for standalone playback.
    int strikeSide=0, previousStrikeSide=0;
    bool sunny=false; // 大肥魚's open smile and raised hands
};
struct Region { float left=0,top=0,right=0,bottom=0; };
struct Pointer {
    float x=0,y=0;
    bool left=false, right=false, middle=false; // currently held
    bool pressLeft=false, pressRight=false, pressMiddle=false; // edge since last tick
    int wheel=0; // signed, non-zero on scroll
    bool busy=false;
    bool rawButtons=false, hasPressPoint=false;
    float pressX=0,pressY=0;
};
struct Companion {
    Pose pose;
    float x=0, y=0; // center of model, physical screen coordinates
    int fps=60;
    float strikeX=0,strikeY=0,strikeWeight=0;
    // Ease off the old pad when another strike interrupts its recovery.
    float previousX=0,previousY=0,previousWeight=0;
    bool entered=false; // transitioned this frame
};
