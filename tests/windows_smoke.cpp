// Exercise the packaged binary on an interactive Windows desktop. Never move
// the system cursor, send global input or touch existing Gemini preferences.
#include "desktop.h"
#include "resource.h"
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <algorithm>
#include <cstdio>
#include <stdexcept>
#include <string>
#include <vector>

#pragma comment(lib, "user32")
#pragma comment(lib, "shell32")
#pragma comment(lib, "ole32")

namespace {
void check(bool condition,const char* message) {
    if(!condition) throw std::runtime_error(message);
}
struct Process {
    PROCESS_INFORMATION pi{};
    Process(const wchar_t* exe,const wchar_t* args=L"") {
        std::wstring cmd=std::wstring(L"\"")+exe+L"\" "+args;
        STARTUPINFOW si{sizeof(STARTUPINFOW)};
        check(CreateProcessW(exe,cmd.data(),nullptr,nullptr,FALSE,0,nullptr,nullptr,&si,&pi)!=0,"Start app");
    }
    Process(const Process&)=delete;
    bool finished(int ms) const {
        DWORD code=1;
        return WaitForSingleObject(pi.hProcess,ms)==WAIT_OBJECT_0 &&
            GetExitCodeProcess(pi.hProcess,&code) && code==0;
    }
    HWND find(const wchar_t* name) const {
        HWND h=FindWindowW(name,nullptr);
        DWORD pid=0;
        if(h) GetWindowThreadProcessId(h,&pid);
        return pid==pi.dwProcessId?h:nullptr;
    }
    ~Process() {
        if(auto h=find(desktopClass)) {
            PostMessageW(h,WM_CLOSE,0,0);
            WaitForSingleObject(pi.hProcess,2500);
        }
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
    }
};
template<class Condition> void until(Condition ready,const char* message) {
    for(int attempt=0;attempt<300;++attempt) {
        if(ready()) return;
        Sleep(20);
    }
    throw std::runtime_error(message);
}
void send(HWND h, UINT msg,WPARAM w=0,LPARAM l=0) {
    check(SendMessageTimeoutW(h,msg,w,l,SMTO_ABORTIFHUNG|SMTO_BLOCK,5000,nullptr)!=0,"Send message to app");
}
void clickStudio(HWND studio,float x,float y) {
    RECT area{};
    check(GetClientRect(studio,&area)!=FALSE,"Studio client area");
    const float scale=std::max(.28f,std::min({GetDpiForWindow(studio)/96.f,area.right/966.f,area.bottom/680.f}));
    const auto point=MAKELPARAM(int(x*scale),int(y*scale));
    // Painting registers the current menu's hit regions.
    check(InvalidateRect(studio,nullptr,FALSE)!=FALSE,"Invalidate Studio");
    send(studio,WM_PAINT);
    send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
    send(studio,WM_LBUTTONUP,0,point);
}
int side(HWND h) {
    RECT r{};
    if(!GetWindowRect(h,&r)) return 0;
    return r.right-r.left==r.bottom-r.top ? int(r.bottom-r.top) : 0;
}
void checkResources(const wchar_t* exe) {
    HMODULE m=LoadLibraryExW(exe,nullptr,LOAD_LIBRARY_AS_DATAFILE);
    check(m!=nullptr,"Embedded resources");
    auto cat=FindResourceW(m,MAKEINTRESOURCEW(ID_CAT),RT_RCDATA);
    check(cat&&SizeofResource(m,cat)>20,"Cat model resource");
    auto model=static_cast<const char*>(LockResource(LoadResource(m,cat)));
    check(model&&!memcmp(model,"GMC2",4),"Cat model header");
    for(int id:{ID_CLICK,ID_MEOW,ID_SPIN,ID_PAT}) {
        auto res=FindResourceW(m,MAKEINTRESOURCEW(id),L"WAVE");
        check(res&&SizeofResource(m,res)>44,"Sound resource");
        auto data=static_cast<const char*>(LockResource(LoadResource(m,res)));
        check(data&&!memcmp(data,"RIFF",4)&&!memcmp(data+8,"WAVE",4),"WAV header");
    }
    FreeLibrary(m);
}

struct TestSettings {
    std::wstring dir,file;
    bool owned=false;
    TestSettings() {
        PWSTR root=nullptr;
        check(SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData,0,nullptr,&root)),"Find local app data");
        dir=std::wstring(root)+L"\\Gemini cursor";
        file=dir+L"\\preferences.ini";
        CoTaskMemFree(root);
        // Only test persistence if this harness created the directory.
        owned=CreateDirectoryW(dir.c_str(),nullptr)!=FALSE;
    }
    ~TestSettings() {
        if(owned) { DeleteFileW(file.c_str());RemoveDirectoryW(dir.c_str()); }
    }
    int read(const wchar_t* key) const {
        return int(GetPrivateProfileIntW(L"Desktop",key,-1,file.c_str()));
    }
};

void smoke(const wchar_t* exe) {
    check(!FindWindowW(desktopClass,nullptr),"Quit other instances before running this test");
    checkResources(exe);
    TestSettings prefs;
    Process app(exe);
    HWND pet=nullptr;
    until([&]{pet=app.find(desktopClass); return pet&&IsWindowVisible(pet)&&side(pet)>50;},"Show desktop pet");
    DWORD ex=DWORD(GetWindowLongPtrW(pet,GWL_EXSTYLE));
    DWORD needed=WS_EX_LAYERED|WS_EX_TRANSPARENT|WS_EX_TOOLWINDOW|WS_EX_TOPMOST|WS_EX_NOACTIVATE;
    check((ex&needed)==needed&&GetForegroundWindow()!=pet,"Transparent and nonactivating overlay");
    RECT rect{};
    GetWindowRect(pet,&rect);
    POINT center{(rect.left+rect.right)/2,(rect.top+rect.bottom)/2};
    check(WindowFromPoint(center)!=pet,"Click-through at center");
    check(SendMessageW(pet,WM_NCHITTEST,0,MAKELPARAM(center.x,center.y))==HTTRANSPARENT,"Hit testing");
    NOTIFYICONIDENTIFIER nid{};
    nid.cbSize=sizeof(nid); nid.hWnd=pet; nid.uID=1;
    RECT tray{};
    bool trayReported=SUCCEEDED(Shell_NotifyIconGetRect(&nid,&tray));
    printf("Desktop PID %lu / DPI %u / square %d / click-through / tray %s\n",
        app.pi.dwProcessId,GetDpiForWindow(pet),side(pet),trayReported?"reported":"unreported");
    if(prefs.owned) {
        for(int height:{80,104,128,160,200,128}) {
            send(pet,WM_COMMAND,1000+height);
            until([&]{return side(pet)==2*((17*MulDiv(height,GetDpiForWindow(pet),96)+19)/20);},"Desktop size change");
            check(prefs.read(L"Size")==height,"Size preference");
        }
        check(prefs.read(L"Style")==int(Look::Cat),"Cat on first launch");
        send(pet,WM_COMMAND,1002);
        until([&]{return !IsWindowVisible(pet);},"Hide pet");
        send(pet,WM_COMMAND,1002);
        until([&]{return IsWindowVisible(pet);},"Show pet");
        for(int i=0;i<lookCount;++i) {
            send(pet,WM_COMMAND,1010+i);
            check(prefs.read(L"Style")==i,"Tray style selection");
        }
        printf("5 sizes / hide, show / %d tray styles / settings saved\n",lookCount);
    } else printf("Existing settings directory: skipped settings edits\n");
    auto open=[&]() {
        Process other(exe,L"--studio");
        check(other.finished(4000),"Single-instance forwarding");
        HWND studio=nullptr;
        until([&]{studio=app.find(L"GeminiCursor.Studio"); return studio && IsWindowVisible(studio);},"Open studio");
        send(studio,WM_NULL);
        return studio;
    };
    HWND studio=open();
    if(prefs.owned) {
        auto checkHumanKeysIgnored=[&](const char* message) {
            for(int i=0;i<humanLookCount;++i) {
                send(studio,WM_KEYDOWN,'1'+i);
                check(prefs.read(L"Style")==int(Look::Cat),message);
            }
        };
        auto openLookMenu=[&] { clickStudio(studio,282,31); };
        auto openOther=[&] { clickStudio(studio,304,148); };
        checkHumanKeysIgnored("Studio style shortcuts with menu closed");
        openLookMenu();
        checkHumanKeysIgnored("Studio style shortcuts in first-level menu");
        openOther();
        send(studio,WM_KEYDOWN,VK_ESCAPE);
        check(IsWindowVisible(studio)!=FALSE,"Esc from Other keeps Studio open");
        checkHumanKeysIgnored("Esc from Other returns to first-level menu");
        send(studio,WM_KEYDOWN,VK_ESCAPE);
        check(IsWindowVisible(studio)!=FALSE,"Esc from first-level menu keeps Studio open");
        openOther();
        checkHumanKeysIgnored("Esc closes the first-level menu");

        for(int i=0;i<humanLookCount;++i) {
            openLookMenu();
            openOther();
            send(studio,WM_KEYDOWN,'1'+i);
            check(prefs.read(L"Style")==i,"Studio style shortcut in Other");
        }
        send(studio,WM_KEYDOWN,'5');
        check(prefs.read(L"Style")==int(Look::Cat),"Studio Cat shortcut with menu closed");
        openLookMenu();
        openOther();
        clickStudio(studio,693,140);
        check(prefs.read(L"Style")==int(Look::Prism),"Select an Other look card with the mouse");
        openLookMenu();
        clickStudio(studio,304,92);
        check(prefs.read(L"Style")==int(Look::Cat),"Select Cat from the first-level menu");
        printf("Studio look menu / scoped shortcuts / Esc / mouse selection passed\n");
    }
    for(int key:{VK_SPACE,VK_RIGHT,VK_DOWN,int('B'),int('P')})
        send(studio,WM_KEYDOWN,key);
    if(prefs.owned) {
        // Drive only our playground. Never inject a system-wide mouse click.
        RECT area{};
        check(GetClientRect(studio,&area)!=FALSE,"Studio client area");
        const auto point=MAKELPARAM(area.right/2,area.bottom/2);
        send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
        send(studio,WM_LBUTTONUP,0,point);
        send(studio,WM_RBUTTONDOWN,MK_RBUTTON,point);
        send(studio,WM_RBUTTONUP,0,point);
        send(studio,WM_MBUTTONDOWN,MK_MBUTTON,point);
        send(studio,WM_MBUTTONUP,0,point);
    }
    send(studio,WM_KEYDOWN,VK_ESCAPE);
    send(studio,WM_KEYDOWN,'R');
    send(studio,WM_CLOSE);
    until([&]{return !IsWindowVisible(studio);},"Studio close to tray");
    check(open()==studio,"Studio reopen");
    send(studio,WM_CLOSE);
    auto stop=[&](const Process& running) {
        Process exit(exe,L"--exit");
        check(exit.finished(4000)&&running.finished(4000),"Clean shutdown");
    };
    stop(app);
    printf("Second launch / studio controls / reopen / --exit passed\n");
    if(prefs.owned) {
        check(DeleteFileW(prefs.file.c_str())!=FALSE,"Remove smoke-test settings before legacy launch");
        check(WritePrivateProfileStringW(L"Desktop",L"Style",L"0",prefs.file.c_str())!=FALSE,"Seed legacy style");
        auto desktopFor=[&](const Process& running) {
            HWND window=nullptr;
            until([&]{window=running.find(desktopClass); return window!=nullptr;},"Find relaunched desktop pet");
            return window;
        };
        Process legacy(exe);
        HWND legacyPet=desktopFor(legacy);
        send(legacyPet,WM_COMMAND,1000+104);
        check(prefs.read(L"Size")==104,"Save settings after legacy launch");
        check(prefs.read(L"Style")==int(Look::Cat),"Legacy non-Cat style defaults to Cat");
        send(legacyPet,WM_COMMAND,1010+int(Look::Cream));
        check(prefs.read(L"Style")==int(Look::Cream),"Explicit style chosen after legacy launch");
        stop(legacy);

        Process restarted(exe);
        send(desktopFor(restarted),WM_COMMAND,1000+128);
        check(prefs.read(L"Size")==128,"Save settings after restart");
        check(prefs.read(L"Style")==int(Look::Cream),"Explicit style survives app restart");
        stop(restarted);
        printf("Legacy style defaults to Cat / explicit selection survives restart\n");
    }
}
}
int wmain(int argc,wchar_t** argv) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    if(argc!=2) return 2;
    try { smoke(argv[1]); }
    catch(const std::exception& e) { fprintf(stderr,"%s (Win32 %lu)\n",e.what(),GetLastError());return 1; }
    return 0;
}
