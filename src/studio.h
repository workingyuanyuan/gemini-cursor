#pragma once
#include "desktop.h"
#include "renderer.h"
#include <memory>
class Studio {
public:
    Studio();
    ~Studio();
    bool init(HINSTANCE instance,HICON icon,Renderer& gpu,Preferences& prefs,
              std::function<void()> changed,std::function<void(Clip)> sound,
              std::function<void()> onLeave={});
    void show();
    void update();
    void close();
    bool containsPointer() const;
    HWND window() const;
#ifdef GEMINI_TEST
    bool snapshot(const wchar_t* file, int mode, int clip, float phase, int scale, Look look=Look::Count);
#endif
private:
    struct State;
    std::unique_ptr<State> state;
};
