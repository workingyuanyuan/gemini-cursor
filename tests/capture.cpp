#include "studio.h"
#include <objbase.h>
#include <cstdio>
int wmain(int argc,wchar_t** argv) {
    if(argc<2) return 2;
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    int result=1;
    {
        Preferences prefs;
        auto instance=GetModuleHandleW(nullptr);
        Renderer gpu;
        Studio studio;
        if(gpu.init(instance) && studio.init(instance,nullptr,gpu,prefs,[]{},[](Clip){}))
            result=!studio.snapshot(argv[1],argc>2?_wtoi(argv[2]):0,argc>3?_wtoi(argv[3]):0,
                                argc>4?float(_wtof(argv[4])):.125f,argc>5?_wtoi(argv[5]):1);
    }
    CoUninitialize();
    return result;
}
