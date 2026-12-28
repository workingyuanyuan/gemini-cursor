// Render a silent motion comparison from the production renderer and follower. The
// timeline is deterministic. No recording of the desktop or real input is used.
#include "drawing.h"
#include "renderer.h"
#include "export.h"
#include "follow.h"
#include <wincodec.h>
#include <algorithm>
#include <stdexcept>
#include <cstdio>
#include <fcntl.h>
#include <io.h>

#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"windowscodecs.lib")

using namespace art;
namespace {
constexpr int width=1600,height=900,fps=60;
constexpr int count=31*fps;
constexpr float rad=.01745329252f;
constexpr Region trackingBounds{64,130,width-64,height-130};
float ease(float t,float a,float b) {
    float f=std::clamp((t-a)/(b-a),0.f,1.f);
    return f*f*(3-2*f);
}
float interval(float t,float a,float b) {return std::clamp((t-a)/(b-a),0.f,1.f);}
void scene(Canvas& g,const wchar_t* label,bool night=false) {
    g.wash(box(0,0,width,height),color(night?0x181a36:0xf3f6ff),color(night?0x332243:0xfaedfe),0);
    g.halo(width/2.f,295,1160,735,color(night?0x3d4166:0xffffff,.65f));
    g.prism(69,58,21);
    g.star(89,43,4,color(0xffbd64));
    g.text(L"Gemini cursor",box(103,23,355,70),32,color(night?0xffffff:0x262342),700,false,true);
    auto fg=color(night?0xeceaff:0x6352b6);
    g.text(label,box(width-370,25,335,66),22,fg,600,true);
    g.line(47,103,width-47,103,color(night?0xe2dafa:0x756eab,.20f),1.2f);
}
Pose action(Clip clip,float phase) {
    Pose p;p.clip=clip;p.phase=phase;
    return p;
}
struct Film {
    Renderer gpu;
    Typeface type;
    Follow follow;
    Pointer mouse;
    Companion pet;
    std::wstring cue;
    float ping=-1;
    ComPtr<IWICBitmap> surface;
    ComPtr<ID2D1RenderTarget> target;
    std::vector<uint8_t> pixels=std::vector<uint8_t>(width*height*4);
    bool init() {
        if(!gpu.init(GetModuleHandleW(nullptr)) || !type.start()) return false;
        ComPtr<IWICImagingFactory> factory;
        if(FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
           FAILED(factory->CreateBitmap(width,height,GUID_WICPixelFormat32bppPBGRA,WICBitmapCacheOnLoad,&surface))) return false;
        auto props=D::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE,
                   D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),96,96);
        return SUCCEEDED(type.shapes->CreateWicBitmapRenderTarget(surface.Get(),props,&target));
    }
    ComPtr<ID2D1Bitmap> model(Canvas& g,Look look,Pose p,int side,float h,float yaw,bool sticker) {
        gpu.setLook(look);
        auto b=g.bitmap(gpu.draw(p,{side,side,h,rad*yaw,rad*3.5f,sticker,true}),side,side);
        if(!b) throw std::runtime_error("Rendering a model failed");
        return b;
    }
    void styleStudy(Canvas& g,float t) {
        scene(g,L"角色與形態");
        Pose p=action(Clip::Idle,t/4+.105f);
        float yaw=-9+34*std::sin(t*.82f);
        auto next=[&](float start,Clip clip,float phase) {
            if(t<start) return;
            auto old=p;
            p=action(clip,phase);
            p.previous=old.clip;
            p.previousPhase=old.phase;
            p.blend=ease(t,start,start+.13f);
        };
        constexpr float slashAt=1.3f;
        next(slashAt,Clip::Right,interval(t,slashAt,slashAt+info(Clip::Right).seconds));
        next(2.10f,Clip::Run,std::fmod((t-2.1f)/.55f,1.f));
        next(4.30f,Clip::Meow,interval(t,4.3f,5.77f));
        constexpr int columns=4;
        constexpr float margin=48,gap=20,cardHeight=366;
        constexpr float cardWidth=(width-2*margin-(columns-1)*gap)/columns;
        for(int k=0;k<lookCount;++k) {
            const Look look=Look(k);
            const bool cat=look==Look::Cat,whale=look==Look::Whale;
            Pose pose=p;
            const float angle=isFlat(look)?0.f:isQuadruped(look)?(cat?-39.f:-28.f)+6*std::sin(t*.82f):yaw;
            if(isQuadruped(look) && isStrike(pose.clip)) pose.blend=ease(t,slashAt,slashAt+.04f);

            const float x=margin+(k%columns)*(cardWidth+gap);
            const float y=125+(k/columns)*(cardHeight+gap);
            const auto card=box(x,y,cardWidth,cardHeight);
            g.rect(card,color(cat?0xf9f4ff:whale?0xf1f7ff:0xffffff),20);
            g.border(card,20,color(cat?0xd9ccea:whale?0xcbdef6:0xe6e0f0));
            g.text(lookNames[k],box(x+24,y+12,270,44),25,
                   color(cat?0x553e84:whale?0x234b80:0x332b54),700);

            const auto samples=box(x+222,y+14,cardWidth-236,cardHeight-28);
            g.rect(samples,color(cat?0xeee4fa:whale?0xe2eefd:0xf3f1f8),14);
            auto draw=[&](float cx,float cy,int side,float h,bool sticker) {
                auto b=model(g,look,pose,side,h,angle,sticker);
                g.image(b.Get(),box(cx-side/2,cy-side/2,float(side),float(side)));
            };
            draw(x+111,y+204,292,192,false);
            const float sampleX=midX(samples);
            draw(sampleX,y+97,168,128,true);
            draw(sampleX,y+258,136,80,true);
            const auto caption=color(0x5f5476);
            g.text(L"128 px",box(sampleX-42,y+170,84,24),15,caption,600,true,true);
            g.text(L"80 px",box(sampleX-42,y+308,84,24),15,caption,600,true,true);
        }
    }
    void inputs(int n) {
        float t=float(n)/fps;
        mouse={};
        mouse.x=width/2.f-480+235*ease(t,0,1.12f)+612*ease(t,1.12f,2.10f)-520*ease(t,4.38f,5.6f);
        mouse.y=height/2.f-156+70*ease(t,0,1.36f)+66*ease(t,1.5f,2.1f)-90*ease(t,4.38f,5.6f);
        mouse.pressRight=n==135;
        mouse.pressMiddle=n==183;
        mouse.wheel=n==231?120:0;
        mouse.left=(n>=273 && n<341) || n==373 || n==384;
        mouse.pressLeft=n==273 || n==373 || n==384;
        mouse.hasPressPoint=mouse.pressRight || mouse.pressMiddle || mouse.pressLeft;
        if(mouse.hasPressPoint) {
            mouse.pressX=mouse.x;
            mouse.pressY=mouse.y;
        }
        if(mouse.hasPressPoint || mouse.wheel) ping=t;
        if(t<1.12f) cue=L"移動滑鼠";
        else if(t<2.25f) cue=L"快速移動";
        else if(n<183) cue=L"按右鍵";
        else if(n<231) cue=L"按中鍵";
        else if(n<273) cue=L"捲動滾輪";
        else if(t<6.2f) cue=L"按住左鍵拖曳";
        else cue=L"按兩下左鍵";
        pet=follow.tick(t,mouse,trackingBounds,214,Look::Cat);
    }
    void whaleInputs(int n) {
        // Exercise the same follow and direction changes as the desktop.
        float t=float(n)/fps;
        mouse={};
        mouse.x=1220-460*ease(t,.3f,1.8f)-484*ease(t,1.8f,2.6f)
                    +966*ease(t,2.85f,4.25f)-211*ease(t,6.3f,7.7f);
        mouse.y=474-330*ease(t,4.55f,6.05f)+185*ease(t,6.3f,7.7f)+159*ease(t,7.9f,9.1f);
        if(t<2.85f) cue=L"向左移動";
        else if(t<4.55f) cue=L"向右折返";
        else if(t<6.3f) cue=L"向上移動";
        else if(t<7.9f) cue=L"斜向左下";
        else if(t<9.3f) cue=L"向下移動";
        else cue=L"停下滑鼠";
        pet=follow.tick(t,mouse,trackingBounds,214,Look::Whale);
    }
    void tracking(Canvas& g,float t,Look look) {
        const auto title=std::wstring(L"游標跟隨     ／     ")+lookNames[int(look)];
        scene(g,title.c_str(),true);
        constexpr int side=364;
        auto b=model(g,look,pet.pose,side,214,0,true);
        auto displayed=pet;
        if(look==Look::Cat) placeStrike(displayed,gpu.joints(),side,1.f,trackingBounds);
        g.image(b.Get(),box(std::round(displayed.x)-side/2,std::round(displayed.y)-side/2,side,side));
        float x=mouse.x,y=mouse.y,age=t-ping;
        if(look==Look::Cat && age>=0 && age<.45f) {
            float r=8+93*ease(age,0,.45f);
            g.ring(x,y,r,r,color(0xc9b5ff,1-age/.45f),3);
        }
        g.halo(x,y,107,107,color(0x9885ff,.17f));
        auto arrow=[&](float d,Color col) {
            g.path({{x,y},{x+3*d,y+29*d},{x+10*d,y+21*d},{x+17*d,y+33*d},
                    {x+22*d,y+30*d},{x+15*d,y+18*d},{x+26*d,y+16*d}},col);
        };
        arrow(1.4f,color(0x100d24));x+=3;y+=5;
        arrow(1.06f,color(mouse.left?0xffcc85:0xffffff));
        constexpr float middle=width/2.f, captionY=height-92.f;
        g.line(middle-215,captionY-14,middle+215,captionY-14,color(0x9184c8,.45f),1.f);
        g.text(cue,box(middle-274,captionY,240,56),24,color(0xeeeaff),600,true);
        g.prism(middle,captionY+27,13);
        g.text(clipName(pet.pose.clip,look),box(middle+34,captionY,240,56),24,color(0xc1beff),700,true);
    }
    void rig(Canvas& g,float t) {
        scene(g,L"骨架     ／     16 組動作");
        Pose p=action(Clip::Walk,std::fmod(t/.93f,1.f));
        if(t>=4.9f) {
            p.previous=Clip::Walk;
            p.previousPhase=p.phase;
            p.clip=Clip::Right;
            p.phase=interval(t,4.9f,4.9f+info(p.clip).seconds);
            p.blend=ease(t,4.9f,4.94f);
        }
        float yaw=-39+360*ease(t,.25f,4.82f);
        constexpr float y=height/2.f,side=752;
        auto modelImage=model(g,Look::Cat,p,int(side),560,yaw,false);
        for(int i=0;i<2;++i) {
            float x=width*(i?.735f:.265f);
            g.halo(x,y,374,369,color(0xffffff,.8f));
            g.ring(x,y,350,237,color(0xaaa2e2,.25f),1.4f,23);
            g.ring(x,y,340,262,color(0xaaa2e2,.22f),1.4f,-22);
            g.image(modelImage.Get(),box(x-side/2,y-side/2,side,side),i?.50f:1.f);
            if(i) {
                const auto& j=gpu.joints();
                auto pt=[&](const JointPoint& a){return Point{x+a.x-side/2,y+a.y-side/2};};
                for(auto& a:j) if(a.parent>=0) {
                    auto u=pt(a),v=pt(j[a.parent]);
                    auto loose=a.name.find("Tail")==0 || a.name.find("Wave")==0 ||
                               a.name.find("Curl")==0 || a.name.find("Ear")==0;
                    g.line(u.x,u.y,v.x,v.y,color(0x231843),5.4f);
                    g.line(u.x,u.y,v.x,v.y,color(loose?0xffd77f:0x83f6ff),2.8f);
                }
                for(auto& a:j) {
                    auto u=pt(a);
                    g.dot(u.x,u.y,5,color(0x362552));g.dot(u.x,u.y,3,color(0xffffff));
                }
            }
            g.text(i?L"骨架":lookNames[int(Look::Cat)],box(x-135,height-96,270,56),25,color(0x423764),700,true);
        }
    }
    bool render(int n,bool progress) {
        target->BeginDraw();
        Canvas g(type,target.Get());
        const float t=float(n)/fps;
        if(t<6) styleStudy(g,t);
        else if(t<14) tracking(g,t-6,Look::Cat);
        else if(t<24) tracking(g,t-14,Look::Whale);
        else rig(g,t-24);
        if(progress) g.rect(box(0,height-4,width*(float(n+1)/count),4),color(0x9d82f7));
        if(FAILED(target->EndDraw()) ||
           FAILED(surface->CopyPixels(nullptr,width*4,UINT(pixels.size()),pixels.data()))) return false;
        if(t>=6 && t<24) {
            // Static, low-amplitude luminance dither on the night background.
            // Keep the character, lettering and bright effects clean.
            for(size_t i=0;i<pixels.size();i+=4) {
                auto* p=pixels.data()+i;
                if(std::max({p[0],p[1],p[2]})>118 || std::min({p[0],p[1],p[2]})<3) continue;
                unsigned h=unsigned(i/4)*0x9E3779B9u;
                h=(h^(h>>16))*0x7feb352du;
                int shift=int(h>>30)+int((h>>16)&1)-2;
                for(int k=0;k<3;k++) p[k]=uint8_t(p[k]+shift);
            }
        }
        return true;
    }
};
}
int wmain(int argc,wchar_t** argv) {
    if(FAILED(CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED))) return 2;
    int frame=argc==3?_wtoi(argv[1]):-1;
    if(frame>=count || (frame<0 && argc>1)) return 1;
    if(frame<0) _setmode(_fileno(stdout),_O_BINARY);
    {
        Film film;
        if(!film.init()) return 3;
        for(int n=0;n<count;++n) {
            if(n>=6*fps && n<14*fps) film.inputs(n-6*fps);
            if(n>=14*fps && n<24*fps) film.whaleInputs(n-14*fps);
            if(frame>=0 && frame!=n) continue;
            if(!film.render(n,frame<0)) return 4;
            if(frame>=0) {
                if(!writePng(argv[2],film.pixels.data(),width,height)) return 5;
            } else if(fwrite(film.pixels.data(),1,film.pixels.size(),stdout)!=film.pixels.size()) return 6;
        }
    }
    CoUninitialize();
}
