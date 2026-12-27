#include "renderer.h"
#include "follow.h"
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

bool nearColor(const uint8_t* pixel,int red,int green,int blue,int tolerance) {
    return std::abs(int(pixel[2])-red)<=tolerance &&
           std::abs(int(pixel[1])-green)<=tolerance &&
           std::abs(int(pixel[0])-blue)<=tolerance;
}

// Feed the actual follower into the desktop camera. Test projected pads against
// a latched press after a flick and include the final integer window rounding.
int contactAudit(Renderer& r) {
    r.setLook(Look::Cat);
    int frames=0;
    float worst=0;
    for(int dpi:{96,144,192}) for(int size:{80,104,128,160,200}) {
        const int h=MulDiv(size,dpi,96),side=2*((17*h+19)/20);
        for(Clip clip:{Clip::Left,Clip::Right,Clip::Both}) {
            Follow follow;
            constexpr Region bounds{-2560,-1440,0,0};
            Pointer p{-1371,-650};
            p.rawButtons=true;
            follow.tick(0,p,bounds,float(h),true);
            // The cursor can already be moving when a queued down edge arrives.
            p.hasPressPoint=true;
            p.pressX=p.x;
            p.pressY=p.y;
            p.x+=58;
            p.y+=21;
            p.pressLeft=clip==Clip::Left;
            p.pressRight=clip==Clip::Right;
            p.pressMiddle=clip==Clip::Both;
            auto first=follow.tick(.1,p,bounds,float(h),true);
            if(!first.entered || first.pose.clip!=clip) return 4;
            p={-1190,-570};
            for(double t:{.067,.083,.099}) {
                auto pet=follow.tick(.1+t,p,bounds,float(h),true);
                const auto* image=r.draw(pet.pose,{side,side,float(h),0,.055f,true,true});
                if(!image) return 3;
                placeStrike(pet,r.joints(),float(side),1.f,bounds);
                float x=0,y=0;
                int pads=0;
                for(const auto& j:r.joints()) {
                    if((j.name=="Pad.L" && clip!=Clip::Left) ||
                       (j.name=="Pad.R" && clip!=Clip::Right)) {
                        x+=j.x; y+=j.y; ++pads;
                        const int u=int(j.x),v=int(j.y);
                        if(u<0 || u>=side || v<0 || v>=side) return 5;
                        auto pixel=image+4*(v*side+u);
                        if(pixel[3]<240 || !nearColor(pixel,0x33,0x39,0x92,15)) {
                            fprintf(stderr,"Paw at (%d,%d) in %d px clip %d has RGBA %u,%u,%u,%u\n",
                                    u,v,h,int(clip),unsigned(pixel[2]),unsigned(pixel[1]),
                                    unsigned(pixel[0]),unsigned(pixel[3]));
                            return 6;
                        }
                    }
                }
                if(pads!=(clip==Clip::Both?2:1)) return 7;
                float dx=std::round(pet.x)-side/2+x/pads+1371;
                float dy=std::round(pet.y)-side/2+y/pads+650;
                worst=std::max(worst,std::hypot(dx,dy));
                ++frames;
            }
        }
    }
    printf("%d strike frames, max contact error %.3f px\n",frames,worst);
    return worst>1.f;
}

int catAppearanceAudit(Renderer& r) {
    r.setLook(Look::Cat);
    Pose pose;
    pose.phase=poster(pose.clip,Look::Cat);
    constexpr float degree=.01745329252f;
    bool failed=false;
    for(int size:{80,128}) {
        const int side=2*((17*size+19)/20);
        auto pixel=r.draw(pose,{side,side,float(size),-39*degree,4*degree,true,true});
        if(!pixel) return 3;
        int opaque=0,indigo=0,pink=0,gold=0,star=0,tail=0,tailTip=0,unexpected=0;
        for(int y=0;y<side;++y) for(int x=0;x<side;++x,pixel+=4) {
            // Skip the translucent shadow and the antialiased silhouette edge.
            if(pixel[3]!=255) continue;
            ++opaque;
            if(nearColor(pixel,0x33,0x39,0x92,8)) ++indigo;
            if(nearColor(pixel,0xff,0x89,0xc5,30)) ++pink;
            if(nearColor(pixel,0xff,0xd1,0x5a,30)) ++gold;
            // The star has indigo on both sides. Ignore the white keyline.
            const int dx=size/17;
            if(y<side/2 && x>=dx && x+dx<side && nearColor(pixel,255,255,255,28) &&
               nearColor(pixel-4*dx,0x33,0x39,0x92,15) &&
               nearColor(pixel+4*dx,0x33,0x39,0x92,15)) ++star;
            if(nearColor(pixel,0x7a,0x62,0xc8,15)) ++tail;
            if(nearColor(pixel,0xc1,0x8b,0xff,23)) ++tailTip;
            // Solid colors and their antialiased blends stay above these dark limits.
            if(pixel[2]<38 || pixel[1]<44 || pixel[0]<78 || pixel[1]>pixel[2]+18) ++unexpected;
        }
        printf("%d px cat: %d/%d indigo, %d pink, %d gold, %d star, %d tail, %d violet tip, %d unexpected\n",
               size,indigo,opaque,pink,gold,star,tail,tailTip,unexpected);
        failed|=indigo*3<opaque*2 || pink<2 || gold<2 || !star || !tail || !tailTip || unexpected>opaque/50;
    }
    return failed;
}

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
                for(int q=0;q<(Look(j)==Look::Cat?10:9);++q) {
                    if(q && k%(stride*6)!=0 && !(Look(j)==Look::Cat && isStrike(pose.clip))) break;
                    constexpr float yaw[]={-8,35,-68,110,178,0,-18,-120,156,-39};
                    constexpr float tilt[]={4,30,-18,30,-18,30,30,30,30,4};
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
    const int appearance=catAppearanceAudit(r),contact=contactAudit(r);
    return clipped||empty||invalid||appearance||contact;
}

int wmain(int argc,wchar_t** argv) {
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Renderer r;
    if(!r.init(GetModuleHandleW(nullptr),GetEnvironmentVariableW(L"GEMINI_TEST_WARP",nullptr,0)>0)) {
        fwprintf(stderr,L"Renderer init failed: %ls\n",r.error().c_str());return 1;
    }
    printf("%s\n",r.software()?"WARP":"Hardware Direct3D 11");
    if(argc<2) return 1;
    if(!wcscmp(argv[1],L"--contact")) return contactAudit(r);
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
    Look style=Look::Mist;
    if(argc>10) {
        if(_wtoi(argv[10])<0 || _wtoi(argv[10])>=lookCount) return 2;
        style=Look(_wtoi(argv[10]));
        r.setLook(style);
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
        p.phase=grid?poster(p.clip,style):(total==1?phase:float(i)/total);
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
