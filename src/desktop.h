#pragma once
#include "motion.h"
#include <windows.h>
#include <functional>

inline constexpr wchar_t desktopClass[]=L"GeminiCursor.Desktop";
inline constexpr int openStudioCommand=1001;
inline constexpr const wchar_t* whaleExpressions[]={L"自信叉腰",L"開心笑臉"};

constexpr const wchar_t* categoryName(Look look) {
    return isDragon(look)?L"白龍":lookNames[int(look)];
}

struct Preferences {
    int height=128; // DIPs, available sizes 80, 104, 128, 160, 200
    Look look=Look::Cat;
    bool visible=true, sound=false, hideFullscreen=true;
    bool sunny=false;
    Look dragonLook=Look::Dragon;

    Look categoryLook(Look category) const {
        return isDragon(category)?dragonLook:category;
    }
};

struct DesktopServices {
    // Render top-down premultiplied BGRA8 directly into dst (side x side, row pitch = side * 4).
    // Pixels outside dirty are assumed already zero; dirty is updated to the written sub-rect.
    // Draw may adjust the companion's screen position using the projected joints.
    std::function<bool(Companion&,int side,int height,Region bounds,uint8_t* dst,RECT& dirty)> draw;
    std::function<void()> showStudio;
    std::function<bool()> inStudio; // true while using the studio
    std::function<void(Clip)> cue;
    std::function<void()> changed; // preferences changed, redraw studio and save
    std::function<void()> onExit;
    std::function<bool()> software; // optional: true when using WARP software rendering
};

// Run on main UI thread. Message loop, instance ownership and persistence live in main.cpp.
class Desktop {
public:
    bool start(HINSTANCE instance, HICON icon, Preferences& prefs, DesktopServices services);
    void refresh(); // settings changed externally
    void wake(); // wake from studio/hidden pause without saving settings
    void stop();
    HWND window() const; // for testing/shutdown; visible overlay HWND
private:
    struct State;
    State* state=nullptr;
};
