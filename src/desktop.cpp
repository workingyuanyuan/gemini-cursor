#include "desktop.h"
#include "follow.h"
#include <windowsx.h>
#include <shellapi.h>
#include <shellscalingapi.h>
#include <wtsapi32.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <utility>

#pragma comment(lib, "user32")
#pragma comment(lib, "gdi32")
#pragma comment(lib, "shell32")
#pragma comment(lib, "shcore")
#pragma comment(lib, "wtsapi32")

namespace {
constexpr UINT trayMessage = WM_APP + 80;
constexpr UINT_PTR frameTimer = 1;
constexpr UINT activeMs = 15;
constexpr int sizes[] = {80, 104, 128, 160, 200};
constexpr Look mainLooks[] = {Look::Cat, Look::Whale};
enum Command : int {
    studio = openStudioCommand, visibility, sound, fullscreen, quit, otherLooks, styleBase = 1010, sizeBase = 1000
};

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
    int side = 0;

    void clear() {
        if (original) SelectObject(dc, original);
        if (bitmap) DeleteObject(bitmap);
        if (dc) DeleteDC(dc);
        original = nullptr;
        bitmap = nullptr;
        dc = nullptr;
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
        side = extent;
        return true;
    }

    bool present(HWND window, const Companion& pet, const uint8_t* frame) {
        std::memcpy(pixels, frame, size_t(side) * side * 4);
        POINT dest{std::lround(pet.x) - side / 2, std::lround(pet.y) - side / 2};
        POINT src{};
        SIZE size{side, side};
        BLENDFUNCTION blend{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
        return UpdateLayeredWindow(window, nullptr, &dest, &size, dc, &src,
                                   0, &blend, ULW_ALPHA) != FALSE;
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

    void addTray() {
        nextTray = seconds() + 3;
        // TaskbarCreated can also arrive after a DPI change with the icon still present.
        trayAdded = Shell_NotifyIconW(NIM_ADD, &tray) || Shell_NotifyIconW(NIM_MODIFY, &tray);
        if (trayAdded) {
            tray.uVersion = NOTIFYICON_VERSION_4;
            modernTray = Shell_NotifyIconW(NIM_SETVERSION, &tray) != FALSE;
        }
    }

    bool schedule(UINT ms) {
        if (interval == ms) return true;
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
        pending = {};
        schedule(ms);
    }

    void refresh() {
        nextCheck = 0;
        if (!prefs->hideFullscreen) hideUntil = 0;
        if (!prefs->visible || locked) pause(1000);
        else schedule(activeMs);
    }

    void command(UINT id) {
        switch (id) {
        case studio: service.showStudio(); return;
        case quit: service.onExit(); return;
        case visibility: prefs->visible = !prefs->visible; break;
        case sound: prefs->sound = !prefs->sound; break;
        case fullscreen: prefs->hideFullscreen = !prefs->hideFullscreen; break;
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
        for (Look look : mainLooks)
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
        pending.pressLeft |= (buttons & RI_MOUSE_LEFT_BUTTON_DOWN) != 0;
        pending.pressRight |= (buttons & RI_MOUSE_RIGHT_BUTTON_DOWN) != 0;
        pending.pressMiddle |= (buttons & RI_MOUSE_MIDDLE_BUTTON_DOWN) != 0;
        if (buttons & (RI_MOUSE_WHEEL | RI_MOUSE_HWHEEL))
            pending.wheel = static_cast<SHORT>(mouse.usButtonData);
        constexpr USHORT pressMask = RI_MOUSE_LEFT_BUTTON_DOWN | RI_MOUSE_RIGHT_BUTTON_DOWN |
                                     RI_MOUSE_MIDDLE_BUTTON_DOWN;
        if (prefs->look == Look::Cat && (buttons & pressMask)) {
            // The queued mouse message still has the press position after a cursor flick.
            const DWORD position = GetMessagePos();
            pending.hasPressPoint = true;
            pending.pressX = float(GET_X_LPARAM(position));
            pending.pressY = float(GET_Y_LPARAM(position));
            tick();
            return;
        }
        if (interval > activeMs && (buttons || mouse.lLastX || mouse.lLastY))
            schedule(activeMs);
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

    void tick() {
        const double now = seconds();
        struct TrayGuard {
            State* self;
            double now;
            ~TrayGuard() { if (!self->trayAdded && now >= self->nextTray) self->addTray(); }
        } trayGuard{this, now};
        if (!prefs->visible || locked) return pause(1000);
        POINT pos{};
        if (!GetCursorPos(&pos)) return pause(220);
        POINT target=pos;
        float tx=pending.pressX, ty=pending.pressY;
        if (prefs->look==Look::Cat && (follow.contactTarget(now,tx,ty,pending.hasPressPoint) || pending.hasPressPoint))
            target={std::lround(tx),std::lround(ty)};
        if (!updateMonitor(target) || blocked(now)) return pause(220);
        if (service.inStudio()) return pause(50);

        Pointer p = std::exchange(pending, Pointer{});
        p.x = float(pos.x);
        p.y = float(pos.y);
        p.rawButtons = true;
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
        const bool cat = prefs->look == Look::Cat;
        Companion pet = follow.tick(now, p, bounds, float(height), prefs->look);
        if (!surface.resize(side)) return pause(500);
        const bool cue = pet.entered && prefs->sound;
        if (cat && cue) service.cue(pet.pose.clip);
        const auto* frame = service.draw(pet, side, height, bounds);
        if (!frame || !surface.present(hwnd, pet, frame)) return pause(500);
        if (!shown) {
            shown = SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0,
                                 SWP_SHOWWINDOW | SWP_NOACTIVATE | SWP_NOMOVE | SWP_NOSIZE) != FALSE;
        }
        if (!cat && cue) service.cue(pet.pose.clip);
        schedule(UINT(1000 / std::clamp(pet.fps, 1, 60) - 1));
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
                RECT row{};
                if(GetMenuItemRect(nullptr,reinterpret_cast<HMENU>(lp),ARRAYSIZE(mainLooks),&row))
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
    if (!window || !state->schedule(activeMs)) {
        stop();
        return false;
    }
    RAWINPUTDEVICE mouse{1, 2, RIDEV_INPUTSINK, window};
    state->rawRegistered = RegisterRawInputDevices(&mouse, 1, sizeof(mouse)) != FALSE;
    if (!state->rawRegistered) {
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
