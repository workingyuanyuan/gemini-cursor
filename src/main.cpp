#include "desktop.h"
#include "studio.h"
#include "resource.h"
#include <shellapi.h>
#include <shlobj.h>
#include <mmsystem.h>
#include <algorithm>
#include <atomic>
#include <cstdio>
#include <cstring>
#include <cwchar>
#include <memory>
#include <string>
#include <utility>
#include <vector>

#pragma comment(lib,"winmm.lib")
#pragma comment(lib,"shell32.lib")
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"user32.lib")

namespace {
constexpr wchar_t appName[]=L"Gemini cursor";
constexpr wchar_t singleton[]=L"Local\\GeminiCursor.Desktop.1";

std::wstring localAppData() {
    wchar_t stack[MAX_PATH];
    DWORD n=GetEnvironmentVariableW(L"LOCALAPPDATA",stack,MAX_PATH);
    if(n>0 && n<MAX_PATH) return std::wstring(stack,n);
    if(n>=MAX_PATH) {
        std::wstring buf(n,L'\0');
        DWORD m=GetEnvironmentVariableW(L"LOCALAPPDATA",buf.data(),n);
        if(m>0 && m<n) { buf.resize(m); return buf; }
    }
    PWSTR root=nullptr;
    if(FAILED(SHGetKnownFolderPath(FOLDERID_LocalAppData,KF_FLAG_DEFAULT,nullptr,&root))) return {};
    std::wstring out(root);
    CoTaskMemFree(root);
    return out;
}

template<typename CharT>
bool asciiEqI(const CharT* a,size_t n,const char* lit) {
    size_t i=0;
    for(;i<n && lit[i];++i) {
        unsigned int ca=static_cast<unsigned int>(a[i]);
        if(ca>127) return false;
        unsigned char la=static_cast<unsigned char>(ca);
        unsigned char lb=static_cast<unsigned char>(lit[i]);
        if(la>='A' && la<='Z') la=static_cast<unsigned char>(la+('a'-'A'));
        if(lb>='A' && lb<='Z') lb=static_cast<unsigned char>(lb+('a'-'A'));
        if(la!=lb) return false;
    }
    return i==n && lit[i]=='\0';
}

template<typename CharT>
int parseIniInt(const CharT* p,size_t n) {
    size_t i=0;
    while(i<n && (p[i]==' ' || p[i]=='\t')) ++i;
    if(i<n && (p[i]=='"' || p[i]=='\'')) {
        ++i;
        while(i<n && (p[i]==' ' || p[i]=='\t')) ++i;
    }
    bool neg=false;
    if(i<n && (p[i]=='-' || p[i]=='+')) { neg=(p[i]=='-'); ++i; }
    unsigned int val=0;
    if(i+1<n && p[i]=='0' && (p[i+1]=='x' || p[i+1]=='X')) {
        i+=2;
        while(i<n) {
            unsigned int c=static_cast<unsigned int>(p[i]);
            unsigned int d=0;
            if(c>='0' && c<='9') d=c-'0';
            else if(c>='a' && c<='f') d=10+(c-'a');
            else if(c>='A' && c<='F') d=10+(c-'A');
            else break;
            val=val*16u+d;
            ++i;
        }
    } else {
        while(i<n && p[i]>='0' && p[i]<='9') {
            val=val*10u+static_cast<unsigned int>(p[i]-'0');
            ++i;
        }
    }
    return neg ? -static_cast<int>(val) : static_cast<int>(val);
}

template<typename CharT>
void parseDesktopIni(const CharT* data,size_t count,Preferences& prefs) {
    bool inSection=false;
    bool hasSize=false, hasStyle=false, hasOther=false, hasSound=false, hasHide=false, hasSunny=false, hasDragon=false;
    int valSize=128, valStyle=int(prefs.look), valOther=0, valSound=0, valHide=1, valSunny=0;
    int valDragon=int(prefs.dragonLook);
    size_t i=0;
    while(i<count) {
        size_t start=i;
        while(i<count && data[i]!='\n' && data[i]!='\r' && data[i]!=0) ++i;
        size_t end=i;
        while(i<count && (data[i]=='\n' || data[i]=='\r' || data[i]==0)) ++i;
        while(start<end && (data[start]==' ' || data[start]=='\t')) ++start;
        while(end>start && (data[end-1]==' ' || data[end-1]=='\t')) --end;
        if(start>=end || data[start]==';') continue;
        if(data[start]=='[') {
            size_t close=start+1;
            while(close<end && data[close]!=']') ++close;
            if(close<end) {
                size_t s0=start+1, s1=close;
                while(s0<s1 && (data[s0]==' ' || data[s0]=='\t')) ++s0;
                while(s1>s0 && (data[s1-1]==' ' || data[s1-1]=='\t')) --s1;
                inSection=asciiEqI(data+s0,s1-s0,"Desktop");
            }
            continue;
        }
        if(!inSection) continue;
        size_t eq=start;
        while(eq<end && data[eq]!='=') ++eq;
        if(eq>=end) continue;
        size_t k1=eq;
        while(k1>start && (data[k1-1]==' ' || data[k1-1]=='\t')) --k1;
        const CharT* k=data+start;
        const size_t kn=k1-start;
        const CharT* v=data+eq+1;
        const size_t vn=end-(eq+1);
        if(!hasSize && asciiEqI(k,kn,"Size")) { valSize=parseIniInt(v,vn); hasSize=true; }
        else if(!hasStyle && asciiEqI(k,kn,"Style")) { valStyle=parseIniInt(v,vn); hasStyle=true; }
        else if(!hasOther && asciiEqI(k,kn,"OtherLooks")) { valOther=parseIniInt(v,vn); hasOther=true; }
        else if(!hasSound && asciiEqI(k,kn,"Sound")) { valSound=parseIniInt(v,vn); hasSound=true; }
        else if(!hasHide && asciiEqI(k,kn,"HideFullScreen")) { valHide=parseIniInt(v,vn); hasHide=true; }
        else if(!hasSunny && asciiEqI(k,kn,"WhaleSunny")) { valSunny=parseIniInt(v,vn); hasSunny=true; }
        else if(!hasDragon && asciiEqI(k,kn,"DragonForm")) { valDragon=parseIniInt(v,vn); hasDragon=true; }
        if(hasSize && hasStyle && hasOther && hasSound && hasHide && hasSunny && hasDragon) break;
    }
    for(int size:{80,104,128,160,200}) if(size==valSize) prefs.height=valSize;
    // Older versions saved a human default, so only restore those looks
    // when the user has explicitly selected one from Other.
    if(valStyle>=0 && valStyle<lookCount && (valStyle>=humanLookCount || valOther))
        prefs.look=static_cast<Look>(valStyle);
    // Style 6/7 also preserves the active form in older settings without DragonForm.
    if(isDragon(prefs.look)) prefs.dragonLook=prefs.look;
    else if(valDragon==int(Look::DragonGirl)) prefs.dragonLook=Look::DragonGirl;
    prefs.sound=valSound!=0;
    prefs.hideFullscreen=valHide!=0;
    prefs.sunny=valSunny!=0;
}

bool writeAll(const wchar_t* target,const char* data,DWORD bytes) {
    HANDLE f=CreateFileW(target,GENERIC_WRITE,0,nullptr,CREATE_ALWAYS,FILE_ATTRIBUTE_NORMAL,nullptr);
    if(f==INVALID_HANDLE_VALUE) return false;
    DWORD written=0;
    bool ok=WriteFile(f,data,bytes,&written,nullptr)!=FALSE && written==bytes;
    CloseHandle(f);
    return ok;
}

struct Settings {
    std::wstring directory,path;
    Preferences prefs;
    Settings() {
        std::wstring root=localAppData();
        if(root.empty()) return;
        directory=std::move(root)+L"\\Gemini cursor";
        path=directory+L"\\preferences.ini";
        HANDLE f=CreateFileW(path.c_str(),GENERIC_READ,
                             FILE_SHARE_READ|FILE_SHARE_WRITE|FILE_SHARE_DELETE,
                             nullptr,OPEN_EXISTING,
                             FILE_ATTRIBUTE_NORMAL|FILE_FLAG_SEQUENTIAL_SCAN,nullptr);
        if(f==INVALID_HANDLE_VALUE) return;
        constexpr DWORD maxBytes=256*1024;
        LARGE_INTEGER sz{};
        DWORD toRead=maxBytes;
        if(GetFileSizeEx(f,&sz) && sz.QuadPart>=0 && sz.QuadPart<maxBytes)
            toRead=static_cast<DWORD>(sz.QuadPart);
        uint8_t stackBuf[4096];
        std::vector<uint8_t> heapBuf;
        uint8_t* buf=stackBuf;
        if(toRead>sizeof(stackBuf)) {
            heapBuf.resize(toRead);
            buf=heapBuf.data();
        }
        DWORD got=0;
        bool ok=toRead>0 && ReadFile(f,buf,toRead,&got,nullptr)!=FALSE && got>0;
        CloseHandle(f);
        if(!ok) return;
        if(got>=2 && buf[0]==0xFF && buf[1]==0xFE) {
            const size_t chars=(got-2)/2;
            std::vector<uint16_t> wide(chars);
            std::memcpy(wide.data(),buf+2,chars*2);
            parseDesktopIni(wide.data(),chars,prefs);
        } else {
            const size_t off=(got>=3 && buf[0]==0xEF && buf[1]==0xBB && buf[2]==0xBF) ? 3 : 0;
            parseDesktopIni(reinterpret_cast<const char*>(buf+off),got-off,prefs);
        }
        // A new launch always starts visible, even if the last session was hidden.
    }
    void save() const {
        if(path.empty()) return;
        CreateDirectoryW(directory.c_str(),nullptr);
        char buf[256];
        const int len=std::snprintf(buf,sizeof(buf),
            "[Desktop]\r\nSize=%d\r\nStyle=%d\r\n%sSound=%d\r\nHideFullScreen=%d\r\nWhaleSunny=%d\r\nDragonForm=%d\r\n",
            prefs.height,int(prefs.look),int(prefs.look)<humanLookCount?"OtherLooks=1\r\n":"",
            int(prefs.sound),int(prefs.hideFullscreen),int(prefs.sunny),int(prefs.dragonLook));
        if(len<=0 || len>=int(sizeof(buf))) return;
        std::wstring tmp=directory+L"\\preferences.ini.tmp."+std::to_wstring(GetCurrentProcessId());
        // Never write the settings in place: a full disk would erase them.
        if(!writeAll(tmp.c_str(),buf,static_cast<DWORD>(len)) ||
           !MoveFileExW(tmp.c_str(),path.c_str(),MOVEFILE_REPLACE_EXISTING))
            DeleteFileW(tmp.c_str());
    }
};

struct Audio {
    const void *click=nullptr,*meow=nullptr,*spin=nullptr,*pat=nullptr,*bubble=nullptr;
    std::shared_ptr<std::atomic<uint32_t>> generation=std::make_shared<std::atomic<uint32_t>>(0);
    bool played=false;
    explicit Audio(HINSTANCE module) {
        auto lock=[&](int id) -> const void* {
            HRSRC res=FindResourceW(module,MAKEINTRESOURCEW(id),L"WAVE");
            return res ? LockResource(LoadResource(module,res)) : nullptr;
        };
        click=lock(ID_CLICK);
        meow=lock(ID_MEOW);
        spin=lock(ID_SPIN);
        pat=lock(ID_PAT);
        bubble=lock(ID_BUBBLE);
    }
    void play(Clip clip,Look look) {
        const void* wav=nullptr;
        bool noStop=false;
        switch(clip) {
        case Clip::Left:case Clip::Right:case Clip::Both:
            if(aimedStrike(look,clip)) wav=pat;
            else { wav=click; noStop=true; }
            break;
        case Clip::Spin:case Clip::Tumble:case Clip::Scroll:wav=spin;break;
        case Clip::Meow:
            if(isDragon(look)) return;
            wav=look==Look::Whale?bubble:meow;
            break;
        default:return;
        }
        if(!wav) return;
        generation->fetch_add(1,std::memory_order_relaxed);
        // Restart the click sample on each strike so its peak follows contact.
        PlaySoundW(static_cast<LPCWSTR>(wav),nullptr,SND_MEMORY|SND_ASYNC|SND_NODEFAULT|
                   (noStop ? SND_NOSTOP : 0));
        played=true;
    }
    void stop() {
        if(!played) return;
        // PlaySoundW(nullptr,nullptr,SND_ASYNC) does not cancel active playback, while
        // the synchronous call stalls the UI thread for ~200 ms. Run it on a pool thread.
        const uint32_t ticket=generation->fetch_add(1,std::memory_order_relaxed)+1;
        using StopTask=std::pair<std::shared_ptr<std::atomic<uint32_t>>,uint32_t>;
        auto* task=new StopTask{generation,ticket};
        if(!QueueUserWorkItem([](PVOID param) -> DWORD {
            std::unique_ptr<StopTask> work(static_cast<StopTask*>(param));
            if(work->first->load(std::memory_order_relaxed)==work->second)
                PlaySoundW(nullptr,nullptr,0);
            return 0;
        },task,WT_EXECUTEDEFAULT)) {
            delete task;
            PlaySoundW(nullptr,nullptr,0);
        }
    }
};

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
    Audio audio(module);
    Studio studio;
    Desktop pet;
    auto changed=[&] {
        config.save();
        gpu.setLook(prefs.look);
        if(!prefs.sound) audio.stop();
        studio.update(); pet.refresh();
    };
    auto sound=[&](Clip clip) { if(prefs.sound) audio.play(clip,prefs.look); };
    if(!studio.init(module,icon,gpu,prefs,changed,sound,[&]{ pet.wake(); })) {
        MessageBoxW(nullptr,L"無法啟動 Direct2D 工作室。",appName,MB_ICONERROR);
        return 3;
    }
    DesktopServices services;
    services.draw=[&](Companion& pet,int side,int height,Region bounds,uint8_t* dst,RECT& dirty) {
        gpu.setLook(prefs.look);
        const bool ok=gpu.drawInto(pet.pose,{side,side,float(height),0,.055f,true,true},dst,size_t(side)*4,&dirty);
        if(ok && tracksPress(prefs.look))
            placeStrike(pet,gpu.joints(),float(side),1.f,bounds);
        return ok;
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
    audio.stop();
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
