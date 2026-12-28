#include "desktop.h"
#include "studio.h"
#include "resource.h"
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <algorithm>
#include <cwchar>
#include <string>
#include <utility>

#pragma comment(lib,"winmm.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"user32.lib")

namespace {
constexpr wchar_t appName[]=L"Gemini cursor";
constexpr wchar_t section[]=L"Desktop";
constexpr wchar_t singleton[]=L"Local\\GeminiCursor.Desktop.1";

struct Settings {
    std::wstring directory,path;
    Preferences prefs;
    Settings() {
        PWSTR root=nullptr;
        if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DEFAULT,nullptr,&root))) return;
        directory=std::wstring(root)+L"\\Gemini cursor";
        CoTaskMemFree(root);
        path=directory+L"\\preferences.ini";
        auto read=[&](const wchar_t* key,int fallback) {
            return int(GetPrivateProfileIntW(section,key,fallback,path.c_str()));
        };
        int h=read(L"Size",128);
        for(int size:{80,104,128,160,200}) if(size==h) prefs.height=h;
        int style=read(L"Style",int(prefs.look));
        // Older versions saved a human default, so only restore those looks
        // when the user has explicitly selected one from Other.
        if(style==int(Look::Whale) || (style>=0 && style<humanLookCount && read(L"OtherLooks",0)))
            prefs.look=Look(style);
        prefs.sound=read(L"Sound",0)!=0;
        prefs.hideFullscreen=read(L"HideFullScreen",1)!=0;
        // A new launch always starts visible, even if the last session was hidden.
    }
    void save() const {
        if(path.empty()) return;
        CreateDirectoryW(directory.c_str(),nullptr);
        auto write=[&](const wchar_t* key,int value) {
            WritePrivateProfileStringW(section,key,std::to_wstring(value).c_str(),path.c_str());
        };
        write(L"Size",prefs.height);
        write(L"Style",int(prefs.look));
        if(int(prefs.look)<humanLookCount) write(L"OtherLooks",1);
        else WritePrivateProfileStringW(section,L"OtherLooks",nullptr,path.c_str());
        write(L"Sound",prefs.sound);
        write(L"HideFullScreen",prefs.hideFullscreen);
    }
};

void chime(HINSTANCE module, Clip clip, Look look) {
    int cue=0;
    switch(clip) {
    case Clip::Left:case Clip::Right:case Clip::Both:cue=look==Look::Cat?ID_PAT:ID_CLICK;break;
    case Clip::Spin:case Clip::Tumble:case Clip::Scroll:cue=ID_SPIN;break;
    case Clip::Meow:cue=look==Look::Whale?ID_BUBBLE:ID_MEOW;break;
    default:return;
    }
    // Restart the click sample on each cat strike so its peak follows the paw.
    PlaySoundW(MAKEINTRESOURCEW(cue),module,SND_RESOURCE|SND_ASYNC|SND_NODEFAULT|
               (cue==ID_CLICK ? SND_NOSTOP : 0));
}
int run(HINSTANCE module,bool openStudio) {
    Settings config;
    Preferences& prefs=config.prefs;
    Renderer gpu;
    if(!gpu.init(module)) {
        MessageBoxW(nullptr,(L"無法啟動 Direct3D 11。\n"+gpu.error()).c_str(),appName,MB_ICONERROR);
        return 2;
    }
    gpu.setLook(prefs.look);
    HICON icon=static_cast<HICON>(LoadImageW(module,MAKEINTRESOURCEW(ID_APP),IMAGE_ICON,
                         GetSystemMetrics(SM_CXSMICON),GetSystemMetrics(SM_CYSMICON),LR_SHARED));
    Studio studio;
    Desktop pet;
    auto changed=[&] {
        config.save();
        gpu.setLook(prefs.look);
        if(!prefs.sound) PlaySoundW(nullptr,nullptr,0);
        studio.update(); pet.refresh();
    };
    auto sound=[&](Clip clip) { if(prefs.sound) chime(module,clip,prefs.look); };
    if(!studio.init(module,icon,gpu,prefs,changed,sound,[&]{ pet.wake(); })) {
        MessageBoxW(nullptr,L"無法啟動 Direct2D 工作室。",appName,MB_ICONERROR);
        return 3;
    }
    DesktopServices services;
    services.draw=[&](Companion& pet,int side,int height,Region bounds) {
        gpu.setLook(prefs.look);
        const auto* frame=gpu.draw(pet.pose,{side,side,float(height),0,.055f,true,true});
        if(frame && prefs.look==Look::Cat)
            placeStrike(pet,gpu.joints(),float(side),1.f,bounds);
        return frame;
    };
    services.showStudio=[&]{studio.show();};
    services.inStudio=[&]{return studio.containsPointer();};
    services.cue=sound;
    services.changed=changed;
    services.onExit=[]{PostQuitMessage(0);};
    services.software=[&]{return gpu.software();};
    if(!pet.start(module,icon,prefs,std::move(services))) {
        MessageBoxW(nullptr,L"無法建立桌面角色或接收滑鼠事件。",appName,MB_ICONERROR);
        return 4;
    }
    if(openStudio) studio.show();
    MSG msg{};
    while(GetMessageW(&msg,nullptr,0,0)>0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    pet.stop();
    studio.close();
    PlaySoundW(nullptr,nullptr,0);
    return int(msg.wParam);
}
}

int WINAPI wWinMain(HINSTANCE module,HINSTANCE,PWSTR,int) {
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    int count=0;
    auto args=CommandLineToArgvW(GetCommandLineW(),&count);
    bool quit=count>1 && !_wcsicmp(args[1],L"--exit");
    bool open=count>1 && !_wcsicmp(args[1],L"--studio");
    if(args) LocalFree(args);
    HANDLE mutex=CreateMutexW(nullptr,FALSE,singleton);
    if(!mutex) return 1;
    int result=0;
    if(GetLastError()==ERROR_ALREADY_EXISTS || quit) {
        HWND other=FindWindowW(desktopClass,nullptr);
        for(int i=0;i<30&&!other&&!quit;i++) {
            Sleep(50); other=FindWindowW(desktopClass,nullptr);
        }
        if(other) {
            if(quit) PostMessageW(other,WM_CLOSE,0,0);
            else {
                DWORD pid=0;
                GetWindowThreadProcessId(other,&pid);
                if(pid) AllowSetForegroundWindow(pid);
                PostMessageW(other,WM_COMMAND,openStudioCommand,0);
            }
        } else if(!quit) result=1;
    } else {
        const HRESULT hr=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED|COINIT_DISABLE_OLE1DDE);
        if(SUCCEEDED(hr)) {
            result=run(module,open);
            CoUninitialize();
        } else result=1;
    }
    CloseHandle(mutex);
    return result;
}
