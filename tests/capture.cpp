#include "studio.h"
#include <objbase.h>
#include <cstdio>
#include <cwchar>
int wmain(int argc,wchar_t** argv) {
    if(argc<2 || argc>7) return 2;
    Look look=Look::Count;
    if(argc>6) {
        wchar_t* end=nullptr;
        const long id=std::wcstol(argv[6],&end,10);
        if(end==argv[6] || *end || id<0 || id>=lookCount) return 2;
        look=Look(id);
    }
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int result=1;
    {
        Preferences prefs;
        auto instance=GetModuleHandleW(nullptr);
        Renderer gpu;
        Studio studio;
        if(gpu.init(instance) && studio.init(instance,nullptr,gpu,prefs,[]{},[](Clip){}))
            result=!studio.snapshot(argv[1],argc>2?_wtoi(argv[2]):0,argc>3?_wtoi(argv[3]):0,
                                argc>4?float(_wtof(argv[4])):.125f,argc>5?_wtoi(argv[5]):1,look);
    }
    CoUninitialize();
    return result;
}
