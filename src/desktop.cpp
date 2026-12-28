#include "desktop.h"
#include "follow.h"
#include <windowsx.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <wtsapi32.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <string>
#include <utility>

#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "shell32")
#pragma comment(lib, "shcore")
#pragma comment(lib, "wtsapi32")

namespace {
constexpr UINT trayMessage = WM_APP + 80;
constexpr UINT wakeMessage = WM_APP + 81;
constexpr UINT_PTR frameTimer = 1;
constexpr UINT activeMs = 15;
constexpr UINT softwareActiveMs = 32;
constexpr UINT settledIdleMs = 200;
constexpr int sizes[] = {80, 104, 128, 160, 200};

bool poseEqual(const Pose& a, const Pose& b) {
    auto same = [](float u, float v) { return std::abs(u - v) <= 5e-5f; };
    if (a.clip != b.clip || a.facing != b.facing || a.sunny != b.sunny ||
        a.strikeSide != b.strikeSide || a.previousStrikeSide != b.previousStrikeSide ||
        !same(a.phase, b.phase) || !same(a.blend, b.blend) ||
        !same(a.yaw, b.yaw) || !same(a.pitch, b.pitch) ||
        !same(a.gazeX, b.gazeX) || !same(a.gazeY, b.gazeY) ||
        !same(a.lean, b.lean) || !same(a.direction, b.direction))
        return false;
    if (a.blend < 1.f || b.blend < 1.f) {
        if (a.previous != b.previous || !same(a.previousPhase, b.previousPhase))
            return false;
    }
    return true;
}
enum Command : int {
    studio = openStudioCommand, visibility, sound, fullscreen, quit, otherLooks,
    confidentWhale, sunnyWhale, styleBase = 1010, sizeBase = 1000
};
static_assert(sunnyWhale < styleBase && styleBase + lookCount <= sizeBase + sizes[0]);

double seconds() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}

bool coversScreen(const RECT& screen) {
    HWND foreground = GetForegroundWindow();
    if (!foreground || foreground == GetShellWindow() || foreground == GetDesktopWindow())
        return false;
    wchar_t name[64]{};
    GetClassNameW(foreground, name, ARRAYSIZE(name));
    if (!lstrcmpW(name, L"WorkerW") || !lstrcmpW(name, L"Progman") ||
        !lstrcmpW(name, L"Shell_TrayWnd") || !lstrcmpW(name, L"Shell_SecondaryTrayWnd"))
        return false;
    // Use the client bounds so an ordinary maximized window's frame doesn't qualify.
    RECT client{};
    POINT origin{};
    return GetClientRect(foreground, &client) && ClientToScreen(foreground, &origin) &&
           origin.x <= screen.left && origin.y <= screen.top &&
           origin.x + client.right >= screen.right && origin.y + client.bottom >= screen.bottom;
}

struct Surface {
    HDC dc = nullptr;
    HBITMAP bitmap = nullptr;
    HGDIOBJ original = nullptr;
    void* pixels = nullptr;
    RECT dirty{};
    int side = 0;

    void clear() {
        if (original) SelectObject(dc, original);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        original = nullptr;
        bitmap = nullptr;
        dc = nullptr;
        pixels = nullptr;
        dirty = {};
        side = 0;
    }

    ~Surface() { clear(); }

    bool resize(int extent) {
        if (side == extent) return true;
        clear();
        dc = CreateCompatibleDC(nullptr);
        if (!dc) return false;
        BITMAPINFO data{};
        data.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
        data.bmiHeader.biWidth = extent;
        data.bmiHeader.biHeight = -extent;
        data.bmiHeader.biPlanes = 1;
        data.bmiHeader.biBitCount = 32;
        data.bmiHeader.biCompression = BI_RGB;
        bitmap = CreateDIBSection(dc, &data, DIB_RGB_COLORS, &pixels, nullptr, 0);
        if (!bitmap || !(original = SelectObject(dc, bitmap))) return false;
        dirty = {0, 0, extent, extent};
        side = extent;
        return true;
    }

    bool present(HWND window, const Companion& pet) {
        POINT dest{std::lround(pet.x) - side / 2, std::lround(pet.y) - side / 2};
        POINT src{};
        SIZE size{side, side};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        return UpdateLayeredWindow(window, nullptr, &dest, &size, dc, &src,
                                   0, &blend, ULW_ALPHA) != FALSE;
    }

    bool move(HWND window, POINT dest) {
        return UpdateLayeredWindow(window, nullptr, &dest, nullptr, nullptr, nullptr,
                                   0, nullptr, 0) != FALSE;
    }
};
}

struct Desktop::State {
    HINSTANCE instance = nullptr;
    HWND hwnd = nullptr;
    Preferences* prefs = nullptr;
    DesktopServices service;
    Surface surface;
    Follow follow;
    Pointer pending;
    HCURSOR waitCursor = LoadCursorW(nullptr, IDC_WAIT);
    HCURSOR startingCursor = LoadCursorW(nullptr, IDC_APPSTARTING);
    NOTIFYICONDATAW tray{};
    UINT taskbarCreated = RegisterWindowMessageW(L"TaskbarCreated");
    bool trayAdded = false, modernTray = false;
    bool rawRegistered = false, wtsRegistered = false;
    bool locked = false, shown = false, menuOpen = false;
    bool screenHidden = false;
    POINT otherAnchor{};
    double nextCheck = 0, hideUntil = 0, nextTray = 0;
    HMONITOR monitor = nullptr;
    MONITORINFO area{};
    UINT dpi = 96, interval = 0;
    struct Press {
        USHORT buttons = 0;
        float x = 0, y = 0;
    };
    Look pressLook = Look::Count;
    std::array<Press, 3> presses{};
    size_t pressHead = 0, pressCount = 0;
    double lastDrawAt = -1e9;
    float rawAccumX = 0, rawAccumY = 0;
    bool hasRendered = false;
    Look lastRenderedLook = Look::Count;
    int lastRenderedSide = 0, lastRenderedHeight = 0;
    Pose lastRenderedPose{};
    LONG lastDestX = 0, lastDestY = 0;

    bool isSoftware() const { return service.software && service.software(); }
    int maxFps() const { return isSoftware() ? 30 : 60; }
    UINT activeIntervalMs() const { return isSoftware() ? softwareActiveMs : activeMs; }
    double activeIntervalSec() const { return activeIntervalMs() / 1000.0; }

    void invalidateCache() { hasRendered = false; }

    bool syncRawInput() {
        if (!hwnd || !prefs) return false;
        const bool want = prefs->visible;
        if (want == rawRegistered) return true;
        if (want) {
            RAWINPUTDEVICE mouse{1, 2, RIDEV_INPUTSINK, hwnd};
            rawRegistered = RegisterRawInputDevices(&mouse, 1, sizeof(mouse)) != FALSE;
            return rawRegistered;
        }
        RAWINPUTDEVICE mouse{1, 2, RIDEV_REMOVE, nullptr};
        if (RegisterRawInputDevices(&mouse, 1, sizeof(mouse)) != FALSE)
            rawRegistered = false;
        return !rawRegistered;
    }

    void addTray() {
        nextTray = seconds() + 3;
        // TaskbarCreated can also arrive after a DPI change with the icon still present.
        trayAdded = Shell_NotifyIconW(NIM_ADD, &tray) || Shell_NotifyIconW(NIM_MODIFY, &tray);
        if (trayAdded) {
            tray.uVersion = NOTIFYICON_VERSION_4;
            modernTray = Shell_NotifyIconW(NIM_SETVERSION, &tray) != FALSE;
        }
    }

    bool schedule(UINT ms, bool forceReset = false) {
        if (!forceReset && interval == ms) return true;
        if (!SetTimer(hwnd, frameTimer, ms, nullptr)) return false;
        interval = ms;
        return true;
    }

    void pause(UINT ms) {
        if (shown) {
            ShowWindow(hwnd, SW_HIDE);
            shown = false;
            follow = Follow{};
        }
        invalidateCache();
        pending = {};
        pressHead = pressCount = 0;
        rawAccumX = rawAccumY = 0;
        schedule(ms);
    }

    void refresh() {
        invalidateCache();
        nextCheck = 0;
        if (!prefs->hideFullscreen) hideUntil = 0;
        if (prefs->look != pressLook) {
            pressHead = pressCount = 0;
            // Monitor selection precedes tick(), so clear any old latched target here.
            if (tracksPress(pressLook) || tracksPress(prefs->look)) follow = Follow{};
            pressLook = prefs->look;
        }
        syncRawInput();
        if (!prefs->visible || locked) pause(1000);
        else schedule(activeIntervalMs());
    }

    void wake() {
        if (!hwnd || !prefs || !prefs->visible || locked || shown) return;
        PostMessageW(hwnd, wakeMessage, 0, 0);
    }

    void command(UINT id) {
        switch (id) {
        case studio: service.showStudio(); return;
        case quit: service.onExit(); return;
        case visibility: prefs->visible = !prefs->visible; break;
        case sound: prefs->sound = !prefs->sound; break;
        case fullscreen: prefs->hideFullscreen = !prefs->hideFullscreen; break;
        case confidentWhale: case sunnyWhale:
            prefs->look = Look::Whale;
            prefs->sunny = id == sunnyWhale;
            break;
        default:
            if (id>=styleBase && id<styleBase+lookCount) {
                prefs->look=Look(id-styleBase);
                break;
            }
            if (std::find(std::begin(sizes), std::end(sizes), int(id) - sizeBase) == std::end(sizes))
                return;
            prefs->height = int(id) - sizeBase;
        }
        refresh();
        service.changed();
    }

    void popup(POINT point) {
        if (menuOpen) return;
        HMENU menu = CreatePopupMenu();
        HMENU heights = CreatePopupMenu();
        HMENU looks = CreatePopupMenu();
        if (!menu || !heights || !looks) {
            if (looks) DestroyMenu(looks);
            if (heights) DestroyMenu(heights);
            if (menu) DestroyMenu(menu);
            return;
        }
        for (int value : sizes) {
            wchar_t label[32]{};
            swprintf_s(label, L"%d", value);
            AppendMenuW(heights, MF_STRING, sizeBase + value, label);
        }
        CheckMenuRadioItem(heights, sizeBase + sizes[0], sizeBase + sizes[std::size(sizes) - 1],
                           sizeBase + prefs->height, MF_BYCOMMAND);
        auto flag = [](bool yes) { return yes ? MF_CHECKED : MF_UNCHECKED; };
        AppendMenuW(menu, MF_STRING, studio, L"開啟動作工作室(&O)");
        SetMenuDefaultItem(menu, studio, FALSE);
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, flag(prefs->visible), visibility, L"顯示 Gemini(&V)");
        AppendMenuW(looks, flag(prefs->look == Look::Cat), styleBase + int(Look::Cat), lookNames[int(Look::Cat)]);
        for (int variant=0; variant<int(ARRAYSIZE(whaleExpressions)); ++variant) {
            const auto label=std::wstring(lookNames[int(Look::Whale)])+L"・"+whaleExpressions[variant];
            AppendMenuW(looks, flag(prefs->look == Look::Whale && prefs->sunny == (variant!=0)),
                        confidentWhale + variant, label.c_str());
        }
        for (Look look : {Look::DragonGirl, Look::Dragon})
            AppendMenuW(looks, flag(prefs->look == look), styleBase + int(look), lookNames[int(look)]);
        // A native cascading submenu opens on hover. Wait for explicit activation instead.
        AppendMenuW(looks,flag(int(prefs->look)<humanLookCount),otherLooks,L"其他…");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(looks), L"角色風格(&L)");
        AppendMenuW(menu, MF_POPUP, reinterpret_cast<UINT_PTR>(heights), L"角色高度(&H)");
        AppendMenuW(menu, flag(prefs->sound), sound, L"音效(&S)");
        AppendMenuW(menu, flag(prefs->hideFullscreen), fullscreen, L"全螢幕時自動隱藏(&F)");
        AppendMenuW(menu, MF_SEPARATOR, 0, nullptr);
        AppendMenuW(menu, MF_STRING, quit, L"結束(&X)");
        otherAnchor=point;
        menuOpen = true;
        SetForegroundWindow(hwnd);
        constexpr UINT flags=TPM_RETURNCMD | TPM_NONOTIFY | TPM_RIGHTBUTTON;
        UINT id=TrackPopupMenuEx(menu,flags,point.x,point.y,hwnd,nullptr);
        if(id==otherLooks) {
            id=0;
            if(HMENU other=CreatePopupMenu()) {
                for(int i=0;i<humanLookCount;i++)
                    AppendMenuW(other,flag(prefs->look==Look(i)),styleBase+i,lookNames[i]);
                id=TrackPopupMenuEx(other,flags,otherAnchor.x,otherAnchor.y,hwnd,nullptr);
                DestroyMenu(other);
            }
        }
        PostMessageW(hwnd, WM_NULL, 0, 0);
        DestroyMenu(menu);
        menuOpen = false;
        if (id) command(id);
    }

    void input(HRAWINPUT handle) {
        if (!shown || menuOpen) return;
        RAWINPUT packet{};
        UINT bytes = sizeof(packet);
        if (GetRawInputData(handle, RID_INPUT, &packet, &bytes, sizeof(RAWINPUTHEADER)) == UINT(-1)
            || packet.header.dwType != RIM_TYPEMOUSE) return;
        const auto& mouse = packet.data.mouse;
        const USHORT buttons = mouse.usButtonFlags;
        if (buttons & (RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL))
            pending.wheel = static_cast<SHORT>(mouse.usButtonData);
        constexpr USHORT pressMask = RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN |
                                     RI_MOUSE_MIDDLE_BUTTON_DOWN;
        if (tracksPress(prefs->look) && (buttons & pressMask)) {
            // The queued mouse message still has the press position after a cursor flick.
            const DWORD position = GetMessagePos();
            const float px = float(GET_X_LPARAM(position));
            const float py = float(GET_Y_LPARAM(position));
            if (pressCount == presses.size()) {
                pressHead = (pressHead + 1) % presses.size();
                --pressCount;
            }
            presses[(pressHead + pressCount) % presses.size()] =
                {USHORT(buttons & pressMask), px, py};
            ++pressCount;
            rawAccumX = rawAccumY = 0;
            const double now = seconds();
            if (now - lastDrawAt >= activeIntervalSec()) {
                tick(true);
            } else if (interval > activeIntervalMs()) {
                schedule(activeIntervalMs());
            }
            return;
        }
        pending.pressLeft |= (buttons & RI_MOUSE_LEFT_BUTTON_DOWN) != 0;
        pending.pressRight |= (buttons & RI_MOUSE_RIGHT_BUTTON_DOWN) != 0;
        pending.pressMiddle |= (buttons & RI_MOUSE_MIDDLE_BUTTON_DOWN) != 0;
        const UINT fastMs = activeIntervalMs();
        if (interval > fastMs) {
            if (buttons) {
                rawAccumX = rawAccumY = 0;
                schedule(fastMs);
            } else if (mouse.lLastX || mouse.lLastY) {
                if (mouse.usFlags & MOUSE_MOVE_ABSOLUTE) {
                    rawAccumX = rawAccumY = 0;
                    schedule(fastMs);
                } else {
                    rawAccumX += float(mouse.lLastX);
                    rawAccumY += float(mouse.lLastY);
                    const int height = MulDiv(prefs->height, int(dpi), 96);
                    const float threshold = std::max(2.f, .018f * float(height));
                    if (std::hypot(rawAccumX, rawAccumY) >= threshold) {
                        rawAccumX = rawAccumY = 0;
                        schedule(fastMs);
                    }
                }
            }
        }
    }

    bool updateMonitor(POINT pos) {
        HMONITOR target = MonitorFromPoint(pos, MONITOR_DEFAULTTONEAREST);
        if (!target) return false;
        if (target == monitor) return true;
        area.cbSize = sizeof(area);
        if (!GetMonitorInfoW(target, &area)) return false;
        monitor = target;
        UINT vertical = 0;
        if (FAILED(GetDpiForMonitor(target, MDT_EFFECTIVE_DPI, &dpi, &vertical)))
            dpi = GetDpiForSystem();
        nextCheck = 0;
        return true;
    }

    bool blocked(double now) {
        if (now >= nextCheck) {
            nextCheck = now + .20;
            QUERY_USER_NOTIFICATION_STATE status = QUNS_ACCEPTS_NOTIFICATIONS;
            SHQueryUserNotificationState(&status);
            screenHidden = status == QUNS_NOT_PRESENT;
            // Hide immediately, then wait briefly before resuming through focus changes.
            if (prefs->hideFullscreen && (status == QUNS_RUNNING_D3D_FULL_SCREEN ||
                                           status == QUNS_PRESENTATION_MODE ||
                                           coversScreen(area.rcMonitor)))
                hideUntil = now + .40;
        }
        return screenHidden || now < hideUntil;
    }

    void tick(bool forceResetTimer = false) {
        const double now = seconds();
        struct TrayGuard {
            State* self;
            double now;
            ~TrayGuard() { if (!self->trayAdded && now >= self->nextTray) self->addTray(); }
        } trayGuard{this, now};
        rawAccumX = rawAccumY = 0;
        if (!prefs->visible || locked) {
            syncRawInput();
            return pause(1000);
        }
        if (!rawRegistered) syncRawInput();
        POINT pos{};
        if (!GetCursorPos(&pos)) return pause(220);
        const bool aimed = tracksPress(prefs->look);
        pressLook = prefs->look;
        POINT target = pos;
        const bool hasPress = aimed && pressCount > 0;
        float tx = hasPress ? presses[pressHead].x : pending.pressX;
        float ty = hasPress ? presses[pressHead].y : pending.pressY;
        if (aimed && (follow.contactTarget(now, tx, ty, hasPress) || hasPress))
            target = {std::lround(tx), std::lround(ty)};
        if (!updateMonitor(target) || blocked(now)) return pause(220);
        if (service.inStudio()) return pause(250);

        Pointer p = std::exchange(pending, Pointer{});
        p.x = float(pos.x);
        p.y = float(pos.y);
        p.rawButtons = rawRegistered;
        // Raw edges and these virtual keys both use physical buttons, including on swapped mice.
        p.left = GetAsyncKeyState(VK_LBUTTON) < 0;
        p.right = GetAsyncKeyState(VK_RBUTTON) < 0;
        p.middle = GetAsyncKeyState(VK_MBUTTON) < 0;
        CURSORINFO cursor{};
        cursor.cbSize = sizeof(cursor);
        p.busy = GetCursorInfo(&cursor) && (cursor.flags & CURSOR_SHOWING) &&
                 (cursor.hCursor == waitCursor || cursor.hCursor == startingCursor);

        const auto& work = area.rcWork;
        Region bounds{float(work.left), float(work.top), float(work.right), float(work.bottom)};
        const int height = MulDiv(prefs->height, int(dpi), 96);
        const int side = 2 * ((17 * height + 19) / 20);
        Companion pet{};
        if (hasPress) {
            bool entered = false;
            while (pressCount > 0) {
                const Press click = presses[pressHead];
                pressHead = (pressHead + 1) % presses.size();
                --pressCount;
                Pointer step = p;
                step.pressLeft = (click.buttons & RI_MOUSE_LEFT_BUTTON_DOWN) != 0;
                step.pressRight = (click.buttons & RI_MOUSE_RIGHT_BUTTON_DOWN) != 0;
                step.pressMiddle = (click.buttons & RI_MOUSE_MIDDLE_BUTTON_DOWN) != 0;
                step.hasPressPoint = true;
                step.pressX = click.x;
                step.pressY = click.y;
                pet = follow.tick(now, step, bounds, float(height), prefs->look);
                entered |= pet.entered;
                p.wheel = 0;
            }
            pet.entered = entered;
        } else {
            pet = follow.tick(now, p, bounds, float(height), prefs->look);
        }
        pet.pose.sunny = prefs->look == Look::Whale && prefs->sunny;
        const bool resized = surface.side != side;
        if (!surface.resize(side)) return pause(500);
        if (resized) invalidateCache();
        const bool cue = pet.entered && prefs->sound;
        if (aimed && cue) service.cue(pet.pose.clip);

        const LONG destX = std::lround(pet.x) - side / 2;
        const LONG destY = std::lround(pet.y) - side / 2;
        const bool canSkipDraw = shown && hasRendered &&
            pet.strikeWeight == 0.f && pet.previousWeight == 0.f &&
            lastRenderedLook == prefs->look &&
            lastRenderedSide == side &&
            lastRenderedHeight == height &&
            poseEqual(pet.pose, lastRenderedPose);
        bool fullySkipped = false;
        if (canSkipDraw) {
            if (destX != lastDestX || destY != lastDestY) {
                if (!surface.move(hwnd, POINT{destX, destY})) return pause(500);
                lastDestX = destX;
                lastDestY = destY;
            } else {
                fullySkipped = true;
            }
        } else {
            if (!service.draw(pet, side, height, bounds, static_cast<uint8_t*>(surface.pixels), surface.dirty) ||
                !surface.present(hwnd, pet)) return pause(500);
            hasRendered = true;
            lastRenderedLook = prefs->look;
            lastRenderedSide = side;
            lastRenderedHeight = height;
            lastRenderedPose = pet.pose;
            lastDestX = std::lround(pet.x) - side / 2;
            lastDestY = std::lround(pet.y) - side / 2;
            lastDrawAt = seconds();
        }
        if (!shown) {
            shown = SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                                 SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE) != FALSE;
        }
        if (!aimed && cue) service.cue(pet.pose.clip);
        const bool settled = fullySkipped &&
            pet.pose.blend >= 1.f &&
            (pet.pose.clip == Clip::Sit || pet.pose.clip == Clip::Doze) &&
            pet.pose.phase >= 1.f &&
            !isFlat(prefs->look);
        const UINT nextMs = settled
            ? settledIdleMs
            : UINT(1000 / std::clamp(pet.fps, 1, maxFps()) - 1);
        schedule(nextMs, forceResetTimer);
    }

    static LRESULT CALLBACK dispatch(HWND window, UINT msg, WPARAM wp, LPARAM lp) {
        auto* self = reinterpret_cast<State*>(GetWindowLongPtrW(window, GWLP_USERDATA));
        if (msg == WM_NCCREATE) {
            self = static_cast<State*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            self->hwnd = window;
            SetWindowLongPtrW(window, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }
        if (!self) return DefWindowProcW(window, msg, wp, lp);
        switch (msg) {
        case WM_NCHITTEST: return HTTRANSPARENT;
        case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
        case WM_TIMER:
            if (wp == frameTimer) self->tick();
            return 0;
        case WM_INPUT:
            self->input(reinterpret_cast<HRAWINPUT>(lp));
            break; // Foreground raw input requires DefWindowProc cleanup.
        case WM_MENUSELECT:
            // Save the row before the first menu closes, including for keyboard users.
            if(self->menuOpen && LOWORD(wp)==otherLooks && lp) {
                auto menu=reinterpret_cast<HMENU>(lp);
                RECT row{};
                const int last=GetMenuItemCount(menu)-1;
                if(last>=0 && GetMenuItemRect(nullptr,menu,UINT(last),&row))
                    self->otherAnchor={row.left,row.top};
            }
            break;
        case WM_COMMAND:
            self->command(LOWORD(wp));
            return 0;
        case WM_CLOSE:
            self->service.onExit();
            return 0;
        case WM_WTSSESSION_CHANGE:
            switch (wp) {
            case WTS_SESSION_LOCK:
            case WTS_REMOTE_DISCONNECT:
            case WTS_CONSOLE_DISCONNECT:
                self->locked = true;
                break;
            case WTS_SESSION_UNLOCK:
            case WTS_REMOTE_CONNECT:
            case WTS_CONSOLE_CONNECT:
                self->locked = false;
                break;
            }
            self->refresh();
            return 0;
        case WM_DPICHANGED:
        case WM_DISPLAYCHANGE:
        case WM_SETTINGCHANGE:
            self->monitor = nullptr;
            self->refresh();
            return 0;
        case wakeMessage:
            if (!self->shown && self->prefs->visible && !self->locked)
                self->tick(true);
            return 0;
        case trayMessage:
            switch (LOWORD(lp)) {
            case WM_LBUTTONDBLCLK:
            case NIN_KEYSELECT:
                self->service.showStudio();
                break;
            case WM_CONTEXTMENU:
                self->popup({GET_X_LPARAM(wp), GET_Y_LPARAM(wp)});
                break;
            case WM_RBUTTONUP: {
                POINT pos{};
                if (!self->modernTray && GetCursorPos(&pos)) self->popup(pos);
                break;
            }
            }
            return 0;
        default:
            if (msg && msg == self->taskbarCreated) {
                self->invalidateCache();
                self->addTray();
                return 0;
            }
        }
        return DefWindowProcW(window, msg, wp, lp);
    }
};

bool Desktop::start(HINSTANCE instance, HICON icon, Preferences& prefs, DesktopServices services) {
    if (state) return false;
    WNDCLASSW wc{};
    wc.hInstance = instance;
    wc.lpfnWndProc = State::dispatch;
    wc.lpszClassName = desktopClass;
    wc.hIcon = icon;
    if (!RegisterClassW(&wc)) return false;
    state = new State;
    state->instance = instance;
    state->prefs = &prefs;
    state->service = std::move(services);
    const DWORD style = WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_TRANSPARENT |
                        WS_EX_NOACTIVATE | WS_EX_TOPMOST;
    HWND window = CreateWindowExW(style, desktopClass, L"Gemini cursor", WS_POPUP,
                                  0, 0, 1, 1, nullptr, nullptr, instance, state);
    if (!window || !state->schedule(state->activeIntervalMs())) {
        stop();
        return false;
    }
    if (prefs.visible && !state->syncRawInput()) {
        stop();
        return false;
    }
    state->wtsRegistered = WTSRegisterSessionNotification(window, NOTIFY_FOR_THIS_SESSION) != FALSE;
    auto& tray = state->tray;
    tray.cbSize = sizeof(tray);
    tray.hWnd = window;
    tray.uID = 1;
    tray.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP | NIF_SHOWTIP;
    tray.uCallbackMessage = trayMessage;
    tray.hIcon = icon;
    wcscpy_s(tray.szTip, L"Gemini cursor\n按兩下開啟動作工作室，按右鍵設定");
    state->tick();
    return true;
}

void Desktop::refresh() {
    if (state) state->refresh();
}

void Desktop::wake() {
    if (state) state->wake();
}

HWND Desktop::window() const {
    return state ? state->hwnd : nullptr;
}

void Desktop::stop() {
    if (!state) return;
    if (state->rawRegistered) {
        RAWINPUTDEVICE mouse{1, 2, RIDEV_REMOVE, nullptr};
        RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
    }
    if (state->wtsRegistered) WTSUnRegisterSessionNotification(state->hwnd);
    if (state->trayAdded) Shell_NotifyIconW(NIM_DELETE, &state->tray);
    if (state->hwnd) {
        KillTimer(state->hwnd, frameTimer);
        DestroyWindow(state->hwnd);
    }
    UnregisterClassW(desktopClass, state->instance);
    delete std::exchange(state, nullptr);
}
