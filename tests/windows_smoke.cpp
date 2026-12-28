// Exercise the packaged binary, including when the desktop is inactive. Never move
// the system cursor, send global input or touch existing Gemini preferences.
#include "desktop.h"
#include "resource.h"
#include <windows.h>
#include <shellapi.h>
#include <algorithm>
#include <cstdio>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#pragma comment(lib, "user32")
#pragma comment(lib, "shell32")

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
LPARAM studioPoint(HWND studio,float x,float y) {
    RECT area{};
    check(GetClientRect(studio,&area)!=FALSE,"Studio client area");
    const float scale=std::max(.28f,std::min({GetDpiForWindow(studio)/96.f,area.right/966.f,area.bottom/680.f}));
    return MAKELPARAM(int(x*scale),int(y*scale));
}
void paintStudio(HWND studio) {
    // Painting registers the current menu's hit regions.
    check(InvalidateRect(studio,nullptr,FALSE)!=FALSE,"Invalidate Studio");
    send(studio,WM_PAINT);
}
void clickStudio(HWND studio,float x,float y) {
    paintStudio(studio);
    const auto point=studioPoint(studio,x,y);
    send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
    send(studio,WM_LBUTTONUP,0,point);
}
HWND capturedWindow(HWND studio) {
    GUITHREADINFO info{};
    info.cbSize=sizeof(info);
    check(GetGUIThreadInfo(GetWindowThreadProcessId(studio,nullptr),&info)!=FALSE,"Get Studio capture");
    return info.hwndCapture;
}
int side(HWND h) {
    RECT r{};
    if(!GetWindowRect(h,&r)) return 0;
    return r.right-r.left==r.bottom-r.top ? int(r.bottom-r.top) : 0;
}
void checkResources(const wchar_t* exe) {
    HMODULE m=LoadLibraryExW(exe,nullptr,LOAD_LIBRARY_AS_DATAFILE);
    check(m!=nullptr,"Embedded resources");
    for(int id:{ID_CAT,ID_DRAGON}) {
        auto res=FindResourceW(m,MAKEINTRESOURCEW(id),RT_RCDATA);
        check(res&&SizeofResource(m,res)>20,"Quadruped model resource");
        auto model=static_cast<const char*>(LockResource(LoadResource(m,res)));
        check(model&&!memcmp(model,"GMC2",4),"Quadruped model header");
    }
    for(int id:{ID_WHALE,ID_WHALE_REST,ID_WHALE_TURN}) {
        auto res=FindResourceW(m,MAKEINTRESOURCEW(id),RT_RCDATA);
        check(res && SizeofResource(m,res)>24,"Whale artwork resource");
        auto data=LockResource(LoadResource(m,res));
        check(data && !memcmp(data,"\x89PNG\r\n\x1a\n",8),"Whale PNG header");
    }
    for(int id:{ID_CLICK,ID_MEOW,ID_SPIN,ID_PAT,ID_BUBBLE}) {
        auto res=FindResourceW(m,MAKEINTRESOURCEW(id),L"WAVE");
        check(res&&SizeofResource(m,res)>44,"Sound resource");
        auto data=static_cast<const char*>(LockResource(LoadResource(m,res)));
        check(data&&!memcmp(data,"RIFF",4)&&!memcmp(data+8,"WAVE",4),"WAV header");
    }
    FreeLibrary(m);
}

struct TestSettings {
    std::wstring root,dir,file;
    TestSettings() {
        wchar_t temp[MAX_PATH]{};
        const DWORD length=GetTempPathW(ARRAYSIZE(temp),temp);
        check(length>0 && length<ARRAYSIZE(temp),"Find temporary directory");
        root=std::wstring(temp,length)+L"GeminiCursorSmoke-"+std::to_wstring(GetCurrentProcessId())+
             L"-"+std::to_wstring(GetTickCount64());
        dir=root+L"\\Gemini cursor";
        file=dir+L"\\preferences.ini";
        check(CreateDirectoryW(root.c_str(),nullptr)!=FALSE,"Create isolated settings directory");
        // This process and the app instances it starts inherit the temporary path.
        if(!SetEnvironmentVariableW(L"LOCALAPPDATA",root.c_str())) {
            RemoveDirectoryW(root.c_str());
            throw std::runtime_error("Set isolated local app data path");
        }
    }
    ~TestSettings() {
        DeleteFileW(file.c_str());
        RemoveDirectoryW(dir.c_str());
        RemoveDirectoryW(root.c_str());
    }
    int read(const wchar_t* key) const {
        return int(GetPrivateProfileIntW(L"Desktop",key,-1,file.c_str()));
    }
    void write(const wchar_t* key,const wchar_t* value) const {
        check(WritePrivateProfileStringW(L"Desktop",key,value,file.c_str())!=FALSE,
              "Write smoke-test preference");
    }
};

void smoke(const wchar_t* exe) {
    check(!FindWindowW(desktopClass,nullptr),"Quit other instances before running this test");
    checkResources(exe);
    TestSettings prefs;
    Process app(exe);
    HWND pet=nullptr;
    until([&]{pet=app.find(desktopClass); return pet!=nullptr;},"Create desktop pet");
    QUERY_USER_NOTIFICATION_STATE status{};
    bool inactive=SUCCEEDED(SHQueryUserNotificationState(&status)) && status==QUNS_NOT_PRESENT;
    if(inactive) {
        send(pet,WM_TIMER,1);
        check(!IsWindowVisible(pet),"Hide pet while user is away");
        printf("Inactive desktop: checked hiding, skipped visible overlay and physical sizes\n");
    } else {
        until([&]{return IsWindowVisible(pet)&&side(pet)>50;},"Show desktop pet");
    }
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
    printf("Desktop PID %lu / DPI %u / square %d / HTTRANSPARENT / tray %s\n",
        app.pi.dwProcessId,GetDpiForWindow(pet),side(pet),trayReported?"reported":"unreported");
    {
        for(int height:{80,104,128,160,200,128}) {
            send(pet,WM_COMMAND,1000+height);
            if(!inactive)
                until([&]{return side(pet)==2*((17*MulDiv(height,GetDpiForWindow(pet),96)+19)/20);},"Desktop size change");
            check(prefs.read(L"Size")==height,"Size preference");
        }
        check(prefs.read(L"Style")==int(Look::Cat),"Cat on first launch");
        send(pet,WM_COMMAND,1002);
        until([&]{return !IsWindowVisible(pet);},"Hide pet");
        send(pet,WM_COMMAND,1002);
        if(!inactive) until([&]{return IsWindowVisible(pet);},"Show pet");
        for(int i=0;i<lookCount;++i) {
            if(Look(i)==Look::DragonGirl) continue;
            send(pet,WM_COMMAND,1010+i);
            check(prefs.read(L"Style")==i,"Tray style selection");
            check(prefs.read(L"OtherLooks")== (i<humanLookCount ? 1 : -1),"Tray Other flag");
        }
        check(prefs.read(L"WhaleSunny")==0,"Original whale expression by default");
        send(pet,WM_COMMAND,1008);
        check(prefs.read(L"WhaleSunny")==1,"Open smile from tray");
        send(pet,WM_COMMAND,1007);
        check(prefs.read(L"WhaleSunny")==0,"Confident pose from tray");
        printf("5 size preferences / %d tray styles / settings saved\n",lookCount-1);
    }
    auto open=[&]() {
        Process other(exe,L"--studio");
        check(other.finished(4000),"Single-instance forwarding");
        HWND studio=nullptr;
        until([&]{studio=app.find(L"GeminiCursor.Studio"); return studio && IsWindowVisible(studio);},"Open studio");
        send(studio,WM_NULL);
        return studio;
    };
    HWND studio=open();
    {
        auto checkLook=[&](Look expect,const char* message) {
            check(prefs.read(L"Style")==int(expect),message);
        };
        auto checkHumanKeysIgnored=[&](Look expect,const char* message) {
            for(int i=0;i<humanLookCount;++i) {
                send(studio,WM_KEYDOWN,'1'+i);
                checkLook(expect,message);
            }
        };
        auto openLookMenu=[&] { clickStudio(studio,282,31); };
        auto openOther=[&] { clickStudio(studio,304,260); };
        checkHumanKeysIgnored(Look::Whale,"Studio style shortcuts with menu closed");
        send(studio,WM_KEYDOWN,'5');
        checkLook(Look::Cat,"Studio Cat shortcut with menu closed");
        openLookMenu();
        checkHumanKeysIgnored(Look::Cat,"Studio style shortcuts in first-level menu");
        openOther();
        send(studio,WM_KEYDOWN,VK_ESCAPE);
        check(IsWindowVisible(studio)!=FALSE,"Esc from Other keeps Studio open");
        checkHumanKeysIgnored(Look::Cat,"Esc from Other returns to first-level menu");
        send(studio,WM_KEYDOWN,VK_ESCAPE);
        check(IsWindowVisible(studio)!=FALSE,"Esc from first-level menu keeps Studio open");
        openOther();
        checkHumanKeysIgnored(Look::Cat,"Esc closes the first-level menu");

        for(int i=0;i<humanLookCount;++i) {
            openLookMenu();
            openOther();
            send(studio,WM_KEYDOWN,'1'+i);
            check(prefs.read(L"Style")==i,"Studio style shortcut in Other");
        }
        send(studio,WM_KEYDOWN,'6');
        checkLook(Look::Whale,"Studio Whale shortcut with menu closed");
        openLookMenu();
        openOther();
        send(studio,WM_KEYDOWN,'5');
        checkLook(Look::Cat,"Studio Cat shortcut in Other");
        openLookMenu();
        send(studio,WM_KEYDOWN,'6');
        checkLook(Look::Whale,"Studio Whale shortcut in first-level menu");

        openLookMenu();
        for(int i=0;i<3;++i) send(studio,WM_KEYDOWN,VK_TAB);
        send(studio,WM_KEYDOWN,VK_RIGHT);
        send(studio,WM_KEYDOWN,VK_RIGHT);
        send(studio,WM_KEYDOWN,VK_RETURN);
        checkLook(Look::Cream,"Reach Other and select a look with Tab and arrows");
        openLookMenu();
        send(studio,WM_KEYDOWN,VK_DOWN);
        send(studio,WM_KEYDOWN,VK_RETURN);
        checkLook(Look::Whale,"Select Whale from first-level menu with arrow and Enter");
        openLookMenu();
        openOther();
        clickStudio(studio,693,140);
        checkLook(Look::Prism,"Select an Other look card with the mouse");
        openLookMenu();
        clickStudio(studio,304,148);
        checkLook(Look::Whale,"Select Whale from the first-level menu");
        openLookMenu();
        clickStudio(studio,304,92);
        checkLook(Look::Cat,"Select Cat from the first-level menu");

        openLookMenu();
        clickStudio(studio,304,204);
        checkLook(Look::Dragon,"White Dragon defaults to its 3D form");
        send(studio,WM_KEYDOWN,'B');
        send(studio,WM_KEYDOWN,'B');
        send(studio,WM_KEYDOWN,'5');
        send(studio,WM_KEYDOWN,'8');
        checkLook(Look::Cat,"No second dragon shortcut");
        send(studio,WM_KEYDOWN,VK_NUMPAD8);
        checkLook(Look::Cat,"No second dragon numpad shortcut");
        send(studio,WM_KEYDOWN,VK_NUMPAD7);
        checkLook(Look::Dragon,"Studio White Dragon numpad shortcut");

        paintStudio(studio);
        const auto point=studioPoint(studio,620,300);
        send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
        check(capturedWindow(studio)==studio,"3D dragon captures orbit drag");
        send(studio,WM_KEYDOWN,'6');
        checkLook(Look::Whale,"Switch to Whale during an orbit drag");
        check(capturedWindow(studio)!=studio,"Switching to Whale releases orbit capture");
        send(studio,WM_LBUTTONUP,0,point);
        paintStudio(studio);
        send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
        check(capturedWindow(studio)!=studio,"2D stage does not capture orbit drags");
        send(studio,WM_LBUTTONUP,0,point);
        send(studio,WM_KEYDOWN,'5');
        paintStudio(studio);
        send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
        check(capturedWindow(studio)==studio,"Orbit drag returns in the 3D look");
        send(studio,WM_LBUTTONUP,0,point);
        send(studio,WM_KEYDOWN,'6');
        RECT client{};
        check(GetClientRect(studio,&client)!=FALSE,"Studio width for expression control");
        const float scale=std::max(.28f,std::min({GetDpiForWindow(studio)/96.f,client.right/966.f,client.bottom/680.f}));
        const float split=std::clamp(client.right/scale*.3525f,355.f,455.f);
        clickStudio(studio,split+331,120);
        check(prefs.read(L"WhaleSunny")==1,"Choose smile in the Library");
        send(studio,WM_KEYDOWN,'7');
        clickStudio(studio,split+234,120);
        checkLook(Look::DragonGirl,"Switch to dragon human form in the Library");
        paintStudio(studio);
        send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
        check(capturedWindow(studio)!=studio,"Dragon human form has no orbit drag");
        send(studio,WM_LBUTTONUP,0,point);
        send(studio,WM_KEYDOWN,'5');
        send(studio,WM_KEYDOWN,'7');
        checkLook(Look::DragonGirl,"Shortcut restores dragon human form");
        send(studio,WM_KEYDOWN,'6');
        openLookMenu();
        clickStudio(studio,304,204);
        checkLook(Look::DragonGirl,"Single dragon menu item restores human form");
        clickStudio(studio,split+291,120);
        checkLook(Look::Dragon,"Switch to dragon form in the Library");
        send(studio,WM_KEYDOWN,'6');
        check(prefs.read(L"WhaleSunny")==1,"Dragon form selection preserves the whale smile");
        printf("Studio look menu / scoped shortcuts / Esc / mouse selection passed\n");
    }
    for(int key:{VK_SPACE,VK_RIGHT,VK_DOWN,int('B'),int('P')})
        send(studio,WM_KEYDOWN,key);
    {
        // Drive only our playground. Never inject a system-wide mouse click.
        clickStudio(studio,247,120);
        check(prefs.read(L"WhaleSunny")==0,"Switch to original pose in the playground");
        clickStudio(studio,331,120);
        check(prefs.read(L"WhaleSunny")==1,"Choose smile in the playground");
        paintStudio(studio);
        RECT area{};
        check(GetClientRect(studio,&area)!=FALSE,"Studio client area");
        const auto point=MAKELPARAM(area.right/2,area.bottom/2);
        const bool swapped=GetSystemMetrics(SM_SWAPBUTTON)!=0;
        send(studio,WM_LBUTTONDOWN,MK_LBUTTON,point);
        check((capturedWindow(studio)==studio)==!swapped,"Whale playground primary button capture");
        send(studio,WM_LBUTTONUP,0,point);
        send(studio,WM_RBUTTONDOWN,MK_RBUTTON,point);
        check((capturedWindow(studio)==studio)==swapped,"Whale playground secondary button capture");
        send(studio,WM_RBUTTONUP,0,point);
        check(capturedWindow(studio)!=studio,"Whale playground releases capture");
        send(studio,WM_MBUTTONDOWN,MK_MBUTTON,point);
        send(studio,WM_MBUTTONUP,0,point);
        printf("Whale playground drag uses the physical left button (swapped=%d)\n",int(swapped));

        send(studio,WM_KEYDOWN,'7');
        check(prefs.read(L"Style")==int(Look::Dragon),"Playground restores dragon form");
        clickStudio(studio,234,120);
        clickStudio(studio,291,120);
        check(prefs.read(L"Style")==int(Look::Dragon),"Switch to dragon form in the playground");
        clickStudio(studio,234,120);
        check(prefs.read(L"Style")==int(Look::DragonGirl),"Switch to dragon human form in the playground");
        send(studio,WM_KEYDOWN,'6');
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
    {
        auto desktopFor=[&](const Process& running) {
            HWND window=nullptr;
            until([&]{window=running.find(desktopClass); return window!=nullptr;},"Find relaunched desktop pet");
            return window;
        };
        Process whale(exe);
        send(desktopFor(whale),WM_COMMAND,1000+104);
        check(prefs.read(L"Style")==int(Look::Whale),"Whale survives a restart without Other flag");
        check(prefs.read(L"WhaleSunny")==1,"Whale smile survives a restart");
        check(prefs.read(L"OtherLooks")==-1,"Whale does not write Other flag");
        stop(whale);

        prefs.write(L"OtherLooks",L"1");
        Process flaggedWhale(exe);
        send(desktopFor(flaggedWhale),WM_COMMAND,1000+128);
        check(prefs.read(L"Style")==int(Look::Whale),"Whale also loads with an old Other flag");
        check(prefs.read(L"OtherLooks")==-1,"Whale clears old Other flag");
        stop(flaggedWhale);

        prefs.write(L"Style",L"0");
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
        send(desktopFor(restarted),WM_COMMAND,1010+int(Look::Dragon));
        check(prefs.read(L"Style")==int(Look::DragonGirl),"Tray restores human form across styles and restarts");
        check(prefs.read(L"OtherLooks")==-1,"Dragon human form clears the Other flag");
        stop(restarted);
        printf("Whale survives restart / legacy style defaults to Cat / explicit Other selection survives restart\n");

        for(Look form:{Look::DragonGirl,Look::Dragon}) {
            prefs.write(L"Style",form==Look::DragonGirl?L"6":L"7");
            prefs.write(L"DragonForm",nullptr);
            Process dragon(exe);
            HWND dragonPet=desktopFor(dragon);
            send(dragonPet,WM_COMMAND,1000+104);
            check(prefs.read(L"Style")==int(form),"Legacy active dragon form survives restart");
            send(dragonPet,WM_COMMAND,1010+int(Look::Cat));
            check(prefs.read(L"DragonForm")==int(form),"Legacy form migrated independently of active style");
            send(dragonPet,WM_COMMAND,1010+int(Look::Dragon));
            check(prefs.read(L"Style")==int(form),"Tray restores migrated form");
            check(prefs.read(L"WhaleSunny")==1,"Whale smile survives dragon launches");
            stop(dragon);
        }
        printf("Both legacy dragon forms migrate and persist independently of the active character\n");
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
