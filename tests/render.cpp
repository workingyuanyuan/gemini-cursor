#include "renderer.h"
#include <objbase.h>
#include "export.h"
#include <cstdio>
#include <cstdlib>
#include <string>
#include <chrono>
#include <vector>
#include <algorithm>
#include <cmath>
#include "make_icon.h"

// Exercise the entire raster pipeline, including the transparent fringe.  Check
// every frame at the UI export rate, and oblique cameras at regular intervals.
int audit(Renderer& r,int stride) {
    constexpr int side=168;
    int total=0,clipped=0,empty=0,invalid=0;
    for(int i=0;i<clipCount;++i) {
        int worst=side,style=0,frame=0,view=0;
        int n=int(std::round(30*clips[i].seconds));
        for(int j=0;j<lookCount;++j) {
            r.setLook(Look(j));
            for(int k=0;k<n;k+=stride) {
                Pose pose;pose.clip=Clip(i);pose.phase=float(k)/n;
                for(int q=0;q<9;++q) {
                    if(q && k%(stride*6)!=0) break;
                    constexpr float yaw[]={-8,35,-68,110,178,0,-18,-120,156};
                    constexpr float tilt[]={4,30,-18,30,-18,30,30,30,30};
                    constexpr float degree=.01745329252f;
                    auto px=r.draw(pose,{side,side,side*.82f,degree*yaw[q],degree*tilt[q],false,true});
                    if(!px) return 3;
                    int pad=side;
                    for(int y=0;y<side;++y) for(int x=0;x<side;++x,px+=4) {
                        if(px[3]<std::max({px[0],px[1],px[2]})) ++invalid;
                        if(px[3]>10) pad=std::min({pad,x,y,side-x-1,side-y-1});
                    }
                    if(pad<worst) { worst=pad;style=j;frame=k;view=q; }
                    if(pad==0) ++clipped;
                    if(pad>=side/3) ++empty;
                    ++total;
                }
            }
        }
        printf("Clip %02d  margin=%d  style=%d  frame=%d  view=%d\n",i,worst,style,frame,view);
        fflush(stdout);
    }
    printf("%d frames, %d clipped, %d empty, %d non-premultiplied pixels\n",total,clipped,empty,invalid);
    return clipped||empty||invalid;
}

int wmain(int argc,wchar_t** argv) {
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Renderer r;
    if(!r.init(GetModuleHandleW(nullptr),GetEnvironmentVariableW(L"GEMINI_TEST_WARP",nullptr,0)>0)) {
        fwprintf(stderr,L"Renderer init failed: %ls\n",r.error().c_str());return 1;
    }
    printf("%s\n",r.software()?"WARP":"Hardware Direct3D 11");
    if(argc<2) return 1;
    if(!wcscmp(argv[1],L"--audit")) return audit(r,argc>2?std::max(1,_wtoi(argv[2])):1);
    if(argc==3 && !wcscmp(argv[1],L"--icon")) return makeIcon(r,argv[2]);
    int clip=argc>2?_wtoi(argv[2]):0;
    const float phase=argc>3?float(_wtof(argv[3])):.01f;
    const float angle=argc>4?float(_wtof(argv[4])):0;
    const float pitch=argc>5?float(_wtof(argv[5])):4;
    const int w=argc>6?_wtoi(argv[6]):920;
    const float h=argc>7?float(_wtof(argv[7])):w*.90f;
    const int frames=argc>8?_wtoi(argv[8]):1;
    const bool sticker=argc>9?_wtoi(argv[9])!=0:false;
    if(clip < -2 || clip>=clipCount || w<2 || w>4096 || frames<1) return 2;
    if(argc>10) {
        if(_wtoi(argv[10])<0 || _wtoi(argv[10])>=lookCount) return 2;
        r.setLook(Look(_wtoi(argv[10])));
    }
    const bool grid=clip==-1;
    const bool tour=clip==-2;
    const int total=grid?clipCount:frames;
    const int cols=grid?4:1, rows=grid?4:1;
    std::vector<uint8_t> out(size_t(w)*w*cols*rows*4);
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<total;i++) {
        Pose p;
        p.clip=Clip(grid?i:(tour?0:clip));
        p.phase=grid?info(p.clip).poster:(total==1?phase:float(i)/total);
        Shot s{w,w,h,(angle+(tour?360.f*i/total:0))*.01745329252f,pitch*.01745329252f,sticker,true};
        auto px=r.draw(p,s);
        if(!px) { fwprintf(stderr,L"%ls\n",r.error().c_str());return 1; }
        if(grid) {
            for(int y=0;y<w;y++)
                memcpy(out.data()+((i/cols*w+y)*cols*w+i%cols*w)*4,px+y*w*4,size_t(w)*4);
        } else if(wcscmp(argv[1],L"-")!=0) {
            std::wstring path=argv[1];
            if(frames>1) { wchar_t suffix[32]; swprintf_s(suffix,L"-%04d.png",i); path+=suffix; }
            if(!writePng(path.c_str(),px,w,w)) return 3;
        }
    }
    if(grid&&!writePng(argv[1],out.data(),w*cols,w*rows)) return 3;
    printf("%d draws in %.1f ms\n",total,
           std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    CoUninitialize();
}
