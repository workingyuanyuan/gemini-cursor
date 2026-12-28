#include "studio.h"
#include "drawing.h"
#include "follow.h"
#include "export.h"
#include <d3d11.h>
#include <dxgi1_5.h>
#include <windowsx.h>
#include <dwmapi.h>
#include <commdlg.h>
#include <wtsapi32.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstring>
#include <cwchar>
#include <optional>

#pragma comment(lib,"dwmapi.lib")
#pragma comment(lib,"comdlg32.lib")
#pragma comment(lib,"dxgi.lib")
#pragma comment(lib,"wtsapi32.lib")
using namespace art;
namespace {
constexpr wchar_t studioClass[]=L"GeminiCursor.Studio";
constexpr float designW=1140,designH=790;
constexpr unsigned ink=0x242344,gray=0x64627e,muted=0x74728f,accent=0x6551d7,blue=0x4a50c5;
constexpr float rad=.01745329252f;
constexpr int samples=10;
constexpr float speeds[]={.25f,.5f,1.f,1.5f,2.f};
constexpr const wchar_t* speedNames[]={L"0.25×",L"0.5×",L"1×",L"1.5×",L"2×"};
enum Hit : int {
    none,library,playground,mute,desktop,settings,minimize,maximize,dismiss,
    orbit,bones,reset,background,turnLeft,turnRight,play,prev,next,speed,
    scrub,exportStill,exportSheet,smaller,larger,palette,closePalette,otherLooks,
    confidentWhale,sunnyWhale,humanoidForm,dragonForm,
    chooseLook=50,chooseCat=chooseLook+int(Look::Cat),
    chooseWhale=chooseLook+int(Look::Whale),
    chooseDragon=chooseLook+int(Look::Dragon),thumb=100
};
constexpr int mainLookItems[]={chooseCat,chooseWhale,chooseDragon,otherLooks};
constexpr int primaryLookCount=ARRAYSIZE(mainLookItems)-1;
enum class LookMenu { Closed, Main, Other };
struct RegionHit { int id; Rect rect; };
double clockTime() {
    using namespace std::chrono;
    return duration<double>(steady_clock::now().time_since_epoch()).count();
}
float frameCount(Clip c) { return roundf(info(c).seconds*30); }
std::wstring two(int n) { return (n<10?L"0":L"")+std::to_wstring(n); }

void soundIcon(Canvas& g,float x,float y,Color c,bool enabled) {
    g.path({{x-9,y-3},{x-5,y-3},{x,y-8},{x,y+8},{x-5,y+3},{x-9,y+3},{x-9,y-3}},c,false);
    if(enabled) {
        g.path({{x+4,y-4},{x+5.6f,y-2},{x+6,y},{x+5.6f,y+2},{x+4,y+4}},c,false);
        g.path({{x+7,y-7},{x+9,y-4},{x+10,y},{x+9,y+4},{x+7,y+7}},c,false);
    } else {
        g.line(x+4,y-3,x+10,y+3,c);
        g.line(x+4,y+3,x+10,y-3,c);
    }
}
void gear(Canvas& g,float x,float y,Color c) {
    g.ring(x,y,7,7,c,1.8f);
    g.ring(x,y,2.6f,2.6f,c,1.6f);
    for(int i=0;i<8;i++) {
        float a=i*.78539816f,dx=cosf(a),dy=sinf(a);
        g.line(x+7*dx,y+7*dy,x+9*dx,y+9*dy,c,2.4f);
    }
}
void skeletonIcon(Canvas& g,float x,float y,Color c) {
    g.line(x-6,y+6,x-1,y-5,c);
    g.line(x-1,y-5,x+7,y+3,c);
    for(auto p:{Point{x-6,y+6},Point{x-1,y-5},Point{x+7,y+3}}) g.dot(p.x,p.y,2.6f,c);
}
void cameraIcon(Canvas& g,float x,float y,Color c) {
    g.path({{x-9,y-5},{x-4,y-5},{x-2,y-8},{x+2,y-8},{x+4,y-5},{x+9,y-5},{x+9,y+7},
            {x-9,y+7},{x-9,y-5}},c,false);
    g.ring(x,y+1,3.5f,3.5f,c,1.6f);
}
void smallGrid(Canvas& g,float x,float y,Color c) {
    for(float i:{-4.5f,4.5f}) for(float j:{-4.5f,4.5f})
        g.border(box(x+i-3,y+j-3,6,6),1.4f,c,1.45f);
}
void arrow(Canvas& g,float x,float y,float sign, Color c) {
    g.path({{x-2*sign,y-5},{x+3*sign,y},{x-2*sign,y+5}},c,false,1.9f);
}
void pointerIcon(Canvas& g,float x,float y,Color c) {
    g.path({{x-7,y-9},{x+8,y},{x+2,y+1},{x+6,y+8},{x+2,y+10},{x-2,y+3},
            {x-6,y+7},{x-7,y-9}},c,false,1.55f);
}
}

struct Studio::State {
    HINSTANCE module=nullptr;
    HICON icon=nullptr;
    HWND hwnd=nullptr;
    Renderer* renderer=nullptr;
    Preferences* prefs=nullptr;
    std::function<void()> changed;
    std::function<void(Clip)> cue;
    std::function<void()> onLeave;

    Typeface style;
    ComPtr<ID2D1Device> d2dDevice;
    ComPtr<ID2D1DeviceContext> d2dContext;
    ComPtr<ID2D1SolidColorBrush> solidBrush;
    ComPtr<IDXGISwapChain1> swapChain;
    ComPtr<ID2D1Bitmap1> backBuffer;
    UINT swapW=0, swapH=0;
    bool swapTearing=false;
    uint64_t lastDeviceGen=0;

    ComPtr<ID2D1Bitmap1> thumbnails[clipCount], film[samples], stageBitmap, looks[lookCount];
    ComPtr<ID3D11Texture2D> stageTexture, previewTexture;
    ComPtr<ID2D1Bitmap1> previewWrapper;
    std::vector<JointPoint> stageJoints;

    struct StageKey {
        Look look=Look::Count;
        Pose pose{};
        int resolution=0;
        float size=0, yaw=0, pitch=0;
        bool valid=false;
        bool operator==(const StageKey& o) const {
            return valid && o.valid &&
                look==o.look && resolution==o.resolution && size==o.size &&
                yaw==o.yaw && pitch==o.pitch &&
                pose.clip==o.pose.clip && pose.previous==o.pose.previous &&
                pose.phase==o.pose.phase && pose.previousPhase==o.pose.previousPhase &&
                pose.blend==o.pose.blend && pose.yaw==o.pose.yaw &&
                pose.pitch==o.pose.pitch && pose.gazeX==o.pose.gazeX &&
                pose.gazeY==o.pose.gazeY && pose.lean==o.pose.lean &&
                pose.strikeSide==o.pose.strikeSide && pose.previousStrikeSide==o.pose.previousStrikeSide &&
                pose.direction==o.pose.direction && pose.facing==o.pose.facing && pose.sunny==o.pose.sunny;
        }
    } lastStageKey;
    struct StageDrawInfo {
        float side=0, cx=0, cy=0, step=1;
        int resolution=0;
    } stageDraw;
    bool stageFailed=false;

    Look lastLook=Look::Mist, viewLook=Look::Mist;
    bool lastSunny=false;
    static float defaultYaw(Look look) { return look==Look::Cat?-39.f:look==Look::Dragon?-19.f:-8.f; }
    LookMenu menu=LookMenu::Closed;
    float W=designW,H=designH,scale=1,split=407;
    Rect stage{}, timeline{};
    float lastX=0,lastY=0;
    Clip selected=Clip::Idle;
    int hover=none,held=none,speedIndex=2,theme=0,focus=none;
    float phase=.13f,yaw=-8,pitch=4,zoom=1;
    bool inPlay=false,playing=true,showBones=false,tracking=false,tabMode=false;
    bool modal=false, rightCapture=false, classRegistered=false, locked=false, wtsRegistered=false;
    UINT timerInterval=0;
    bool pointerWake=false;
    WPARAM carriedButtons=0;
    double tickAt=0,toastAt=0,lastSound=0,retryPaintAt=0,retryTilesAt=0;
    std::wstring toast;
    std::vector<RegionHit> hit;
    Follow experiment;
    Pointer probe{};
    Companion pet{};
    int demoHeight=172;
    std::optional<Clip> demo;
    double demoAt=0;

    void releaseSwapChain() {
        if(d2dContext) d2dContext->SetTarget(nullptr);
        backBuffer.Reset();
        if(swapChain) {
            swapChain.Reset();
            // Flip-model destruction is deferred. Finish it before this window gets a new chain.
            if(auto* ctx=renderer->d3dContext()) { ctx->ClearState(); ctx->Flush(); }
        }
        swapW=swapH=0;
        swapTearing=false;
    }
    void releaseSurfaceWrappers() {
        stageBitmap.Reset();
        stageTexture.Reset();
        previewWrapper.Reset();
        previewTexture.Reset();
        lastStageKey.valid=false;
    }
    void releaseAllD2D() {
        releaseSwapChain();
        releaseSurfaceWrappers();
        for(auto& b:thumbnails) b.Reset();
        for(auto& b:looks) b.Reset();
        resetFilm();
        stageJoints.clear();
        solidBrush.Reset();
        if(d2dContext) d2dContext->SetTarget(nullptr);
        d2dContext.Reset();
        d2dDevice.Reset();
        lastDeviceGen=0;
    }
    void resetLookImages() {
        for(auto& b:thumbnails) b.Reset();
        resetFilm();
        lastStageKey.valid=false;
        stageJoints.clear();
    }
    void resetFilm() { for(auto& b:film) b.Reset(); }
    void invalidate() { if(hwnd && IsWindowVisible(hwnd)) InvalidateRect(hwnd,nullptr,FALSE); }
    void syncTimer(std::optional<bool> showing=std::nullopt) {
        if(!hwnd) { timerInterval=0; return; }
        const bool visible=showing.value_or(IsWindowVisible(hwnd)!=FALSE) && !IsIconic(hwnd);
        const bool active=visible && !locked && (playing || inPlay || !toast.empty() || retryPaintAt!=0 || hasPendingTiles());
        if(!active) {
            if(timerInterval!=0) { KillTimer(hwnd,1); timerInterval=0; }
            return;
        }
        UINT delay=renderer->software()?63:16;
        if(inPlay && !demo.has_value() && toast.empty() && retryPaintAt==0 && !hasPendingTiles()) {
            const UINT floorMs=renderer->software()?32:16;
            delay=pointerWake?floorMs:std::max(floorMs,UINT(1000/std::clamp(pet.fps,1,60)-1));
        }
        if(timerInterval!=delay) {
            if(timerInterval==0) tickAt=clockTime();
            if(SetTimer(hwnd,1,delay,nullptr)) timerInterval=delay;
        }
    }
    bool flatLook() const { return isFlat(prefs->look); }
    bool sunnyWhalePose() const { return prefs->look==Look::Whale && prefs->sunny; }
    float viewYaw() const { return flatLook()?0.f:yaw*rad; }
    float viewPitch() const { return flatLook()?0.f:pitch*rad; }
    Look menuLook(int id) const { return prefs->categoryLook(Look(id-chooseLook)); }
    bool hasPendingTiles() const {
        if(!inPlay) {
            for(int i=0;i<clipCount;++i) if(!thumbnails[i]) return true;
            for(int i=0;i<samples;++i) if(!film[i]) return true;
        }
        if(menu!=LookMenu::Closed) {
            for(int i=0;i<primaryLookCount;++i) if(!looks[int(menuLook(mainLookItems[i]))]) return true;
            if(menu==LookMenu::Other) {
                for(int i=0;i<humanLookCount;++i) if(!looks[i]) return true;
            }
        }
        return false;
    }
    bool ensureDevice() {
        if(!renderer->recover()) return false;
        ID3D11Device* dev=renderer->d3dDevice();
        const uint64_t gen=renderer->deviceGeneration();
        if(!dev) return false;
        if(d2dContext && lastDeviceGen==gen) return true;
        releaseAllD2D();
        ComPtr<IDXGIDevice> dxgi;
        if(FAILED(dev->QueryInterface(IID_PPV_ARGS(&dxgi)))) return false;
        if(FAILED(style.shapes->CreateDevice(dxgi.Get(),&d2dDevice))) return false;
        if(FAILED(d2dDevice->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&d2dContext))) {
            d2dDevice.Reset();
            return false;
        }
        d2dContext->SetUnitMode(D2D1_UNIT_MODE_DIPS);
        if(FAILED(d2dContext->CreateSolidColorBrush(color(0),&solidBrush))) {
            releaseAllD2D();
            return false;
        }
        lastDeviceGen=gen;
        return true;
    }
    bool bindBackBuffer() {
        ComPtr<IDXGISurface> surface;
        if(FAILED(swapChain->GetBuffer(0,IID_PPV_ARGS(&surface)))) return false;
        auto props=D::BitmapProperties1(
            D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
            D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_IGNORE),
            96.f,96.f);
        if(FAILED(d2dContext->CreateBitmapFromDxgiSurface(surface.Get(),&props,&backBuffer)))
            return false;
        d2dContext->SetTarget(backBuffer.Get());
        return true;
    }
    bool ensureSwapChain(UINT w,UINT h) {
        if(!w || !h || !hwnd) return false;
        if(!ensureDevice()) return false;
        if(swapChain) {
            if(swapW==w && swapH==h && backBuffer) return true;
            d2dContext->SetTarget(nullptr);
            backBuffer.Reset();
            const UINT flags=swapTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
            HRESULT hr=swapChain->ResizeBuffers(0,w,h,DXGI_FORMAT_UNKNOWN,flags);
            if(SUCCEEDED(hr) && bindBackBuffer()) {
                swapW=w; swapH=h;
                return true;
            }
            if(hr==DXGI_ERROR_DEVICE_REMOVED || hr==DXGI_ERROR_DEVICE_RESET) {
                releaseAllD2D();
                return false;
            }
            releaseSwapChain();
        }
        ID3D11Device* dev=renderer->d3dDevice();
        ComPtr<IDXGIDevice> dxgi;
        ComPtr<IDXGIAdapter> adapter;
        ComPtr<IDXGIFactory2> factory;
        if(FAILED(dev->QueryInterface(IID_PPV_ARGS(&dxgi))) ||
           FAILED(dxgi->GetAdapter(&adapter)) ||
           FAILED(adapter->GetParent(IID_PPV_ARGS(&factory)))) return false;
        swapTearing=false;
        if(!renderer->software()) {
            ComPtr<IDXGIFactory5> factory5;
            BOOL tearing=FALSE;
            if(SUCCEEDED(factory.As(&factory5)) &&
               SUCCEEDED(factory5->CheckFeatureSupport(DXGI_FEATURE_PRESENT_ALLOW_TEARING,&tearing,sizeof(tearing))) &&
               tearing)
                swapTearing=true;
        }
        DXGI_SWAP_CHAIN_DESC1 desc{};
        desc.Width=w; desc.Height=h;
        desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count=1;
        desc.BufferUsage=DXGI_USAGE_RENDER_TARGET_OUTPUT;
        desc.BufferCount=2;
        desc.Scaling=DXGI_SCALING_STRETCH;
        desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_DISCARD;
        desc.AlphaMode=DXGI_ALPHA_MODE_IGNORE;
        desc.Flags=swapTearing ? DXGI_SWAP_CHAIN_FLAG_ALLOW_TEARING : 0;
        HRESULT hr=factory->CreateSwapChainForHwnd(dev,hwnd,&desc,nullptr,nullptr,&swapChain);
        if(FAILED(hr) && swapTearing) {
            swapTearing=false;
            desc.Flags=0;
            hr=factory->CreateSwapChainForHwnd(dev,hwnd,&desc,nullptr,nullptr,&swapChain);
        }
        if(FAILED(hr)) {
            desc.SwapEffect=DXGI_SWAP_EFFECT_FLIP_SEQUENTIAL;
            hr=factory->CreateSwapChainForHwnd(dev,hwnd,&desc,nullptr,nullptr,&swapChain);
        }
        if(FAILED(hr)) return false;
        factory->MakeWindowAssociation(hwnd,DXGI_MWA_NO_ALT_ENTER);
        if(!bindBackBuffer()) {
            releaseSwapChain();
            return false;
        }
        swapW=w; swapH=h;
        return true;
    }
    bool renderTileToBitmap(int size,const Pose& pose,const Shot& shot,ComPtr<ID2D1Bitmap1>& dest) {
        ID3D11Texture2D* tex=renderer->drawSurface(pose,shot,Renderer::StudioPreviewSlot);
        if(!tex || renderer->deviceGeneration()!=lastDeviceGen) return false;
        if(previewTexture.Get()!=tex || !previewWrapper) {
            previewWrapper.Reset();
            previewTexture.Reset();
            ComPtr<IDXGISurface> surface;
            if(FAILED(tex->QueryInterface(IID_PPV_ARGS(&surface)))) return false;
            auto props=D::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_NONE,
                D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.f,96.f);
            if(FAILED(d2dContext->CreateBitmapFromDxgiSurface(surface.Get(),&props,&previewWrapper)))
                return false;
            previewTexture=tex;
        }
        if(!dest) {
            auto props=D::BitmapProperties1(
                D2D1_BITMAP_OPTIONS_NONE,
                D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),
                96.f,96.f);
            if(FAILED(d2dContext->CreateBitmap(D::SizeU(UINT(size),UINT(size)),nullptr,0,&props,&dest)))
                return false;
        }
        const D2D1_POINT_2U dstPt{0,0};
        const D2D1_RECT_U srcRect{0,0,UINT(size),UINT(size)};
        if(FAILED(dest->CopyFromBitmap(&dstPt,previewWrapper.Get(),&srcRect))) {
            dest.Reset();
            return false;
        }
        return true;
    }
    void prepareResources(bool syncAll) {
        if(!d2dContext) return;
        float h=stage.bottom-stage.top, w=stage.right-stage.left;
        float side=std::min(h,w), diameter=.76f*side*zoom;
        float cx=midX(stage), cy=midY(stage)+4;
        float angle=viewYaw(), tilt=viewPitch();
        Pose pose; pose.clip=selected; pose.phase=phase;
        if(inPlay) {
            diameter=float(demoHeight);
            side=diameter*1.58f;
            pose=pet.pose;
            cx=pet.x; cy=pet.y;
            if(demo) {
                pose={}; pose.clip=*demo;
                pose.phase=std::min(1.f,float((clockTime()-demoAt)/info(*demo).seconds));
            }
            angle=0; tilt=flatLook()?0.f:4*rad;
        }
        pose.sunny=sunnyWhalePose();
        int resolution=std::clamp(int(std::lround(side*scale)),120,renderer->software()?600:1120);
        float step=side/resolution;
        stageDraw={side,cx,cy,step,resolution};

        StageKey key{prefs->look,pose,resolution,diameter/step,angle,tilt,true};
        if(!(key==lastStageKey && stageBitmap)) {
            renderer->setLook(prefs->look);
            ID3D11Texture2D* tex=renderer->drawSurface(
                pose,{resolution,resolution,diameter/step,angle,tilt,false,true},Renderer::StudioStageSlot);
            if(!tex) {
                stageFailed=true;
                lastStageKey.valid=false;
                if(!retryPaintAt) retryPaintAt=clockTime()+1.05;
                return;
            }
            stageFailed=false;
            stageJoints=renderer->joints();
            if(renderer->deviceGeneration()!=lastDeviceGen) {
                lastStageKey.valid=false;
                return;
            }
            if(stageTexture.Get()!=tex || !stageBitmap) {
                stageBitmap.Reset();
                stageTexture.Reset();
                ComPtr<IDXGISurface> surface;
                auto props=D::BitmapProperties1(
                    D2D1_BITMAP_OPTIONS_NONE,
                    D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),
                    96.f,96.f);
                if(SUCCEEDED(tex->QueryInterface(IID_PPV_ARGS(&surface))) &&
                   SUCCEEDED(d2dContext->CreateBitmapFromDxgiSurface(surface.Get(),&props,&stageBitmap))) {
                    stageTexture=tex;
                } else {
                    stageFailed=true;
                    lastStageKey.valid=false;
                    if(!retryPaintAt) retryPaintAt=clockTime()+1.05;
                    return;
                }
            }
            retryPaintAt=0;
            lastStageKey=key;
        }

        if(!syncAll && clockTime()<retryTilesAt) return;
        int budget=syncAll ? 1000 : (renderer->software() ? 2 : 4);
        auto fill=[&](int size,const Pose& p,const Shot& shot,ComPtr<ID2D1Bitmap1>& tile) {
            --budget;
            if(!renderTileToBitmap(size,p,shot,tile)) {
                tile.Reset();
                retryTilesAt=clockTime()+1.05;
                budget=0;
            }
        };
        auto ensureLookTile=[&](Look lk) {
            if(budget<=0 || looks[int(lk)]) return;
            renderer->setLook(lk);
            Pose p; p.phase=.125f;
            p.sunny=lk==Look::Whale && prefs->sunny;
            const float lyaw=isFlat(lk)?0.f:defaultYaw(lk)*rad;
            const float lpitch=isFlat(lk)?0.f:4*rad;
            fill(206,p,{206,206,180,lyaw,lpitch,false,true},looks[int(lk)]);
        };
        if(menu!=LookMenu::Closed) {
            for(int i=0;i<primaryLookCount;++i) ensureLookTile(menuLook(mainLookItems[i]));
            if(menu==LookMenu::Other) {
                for(int i=0;i<humanLookCount;++i) ensureLookTile(Look(i));
            }
        }
        if(!inPlay && budget>0) {
            renderer->setLook(prefs->look);
            auto ensureThumb=[&](int i) {
                if(budget<=0 || thumbnails[i]) return;
                const Clip keyClip=Clip(i);
                Pose p; p.clip=keyClip; p.phase=poster(keyClip,prefs->look);
                p.sunny=sunnyWhalePose();
                const float view=flatLook()?0.f:keyClip==Clip::Run?-.62f:keyClip==Clip::Walk?.46f:
                    keyClip==Clip::Drag?-.43f:isQuadruped(prefs->look)?defaultYaw(prefs->look)*rad:-.09f;
                fill(176,p,{176,176,144,view,flatLook()?0.f:.06f,false,true},thumbnails[i]);
            };
            ensureThumb(int(selected));
            for(int i=0;i<clipCount && budget>0;++i) ensureThumb(i);
            for(int i=0;i<samples && budget>0;++i) {
                if(film[i]) continue;
                Pose p; p.clip=selected; p.phase=(i+.5f)/samples;
                p.sunny=sunnyWhalePose();
                fill(144,p,{144,144,112,viewYaw(),viewPitch(),false,true},film[i]);
            }
        }
        renderer->setLook(prefs->look);
    }
    void syncLook() {
        if(lastSunny!=prefs->sunny) {
            lastSunny=prefs->sunny;
            looks[int(Look::Whale)].Reset();
            if(lastLook==Look::Whale && lastLook==prefs->look) resetLookImages();
        }
        if(lastLook==prefs->look) return;
        lastLook=prefs->look;
        if(!flatLook()) {
            if(yaw==defaultYaw(viewLook)) yaw=defaultYaw(lastLook);
            viewLook=lastLook;
        }
        resetLookImages();
        if(menu!=LookMenu::Closed) showMenu(LookMenu::Closed);
        if(!available(focus)) focus=palette;
        hover=held=none;
        rightCapture=false;
        if(hwnd && GetCapture()==hwnd) ReleaseCapture();
        if(inPlay) {
            carriedButtons=MK_LBUTTON|MK_RBUTTON|MK_MBUTTON;
            probe={probe.x,probe.y};
            experiment=Follow{};
            demo.reset();
            updatePlay(clockTime());
        }
    }
    void message(const std::wstring& text) { toast=text; toastAt=clockTime(); syncTimer(); invalidate(); }
    bool hovered(int id) const { return hover==id || (tabMode && focus==id); }
    void hotspot(int id,Rect r) { hit.push_back({id,r}); }
    bool available(int id) const {
        if(id==confidentWhale || id==sunnyWhale) return prefs->look==Look::Whale;
        if(id==humanoidForm || id==dragonForm) return isDragon(prefs->look);
        if(flatLook() && (id==bones || id==turnLeft || id==turnRight)) return false;
        if(id==closePalette || id==otherLooks || (id>=chooseCat && id<chooseLook+lookCount))
            return menu!=LookMenu::Closed;
        if(id>=chooseLook && id<chooseLook+humanLookCount) return menu==LookMenu::Other;
        return true;
    }
    int which(float x,float y) const {
        const bool menuArea=menu!=LookMenu::Closed && y>=52;
        for(auto i=hit.rbegin();i!=hit.rend();++i) {
            if(menuArea && i->id!=otherLooks && i->id!=closePalette &&
               (i->id<chooseLook || i->id>=chooseLook+lookCount)) continue;
            if(available(i->id) && contains(i->rect,x,y)) return i->id;
        }
        return menuArea?closePalette:none;
    }
    void measure(int windowWidth,int windowHeight,float ui) {
        scale=std::min({ui,windowWidth/966.f,windowHeight/680.f});
        scale=std::max(.28f,scale);
        W=windowWidth/scale; H=windowHeight/scale;
        split=std::clamp(W*.3525f,355.f,455.f);
        stage=box(split+22,82,W-split-44,H-246);
        timeline=box(231,H-125,W-450,96);
        if(inPlay) stage=box(22,82,W-44,H-196);
    }
    void shell(Canvas& g) {
        g.rt->Clear(color(0xf7f7fc));
        g.rect(box(0,0,W,62),color(0xffffff));
        g.rect(box(0,61,W,1),color(0xe6e5f1));
        g.prism(36,31,18);
        g.star(52,17,4.4f,color(0xf2ae54));
        g.text(L"Gemini cursor",box(62,9,183,42),23,color(ink),700,false,true);
        const float center=W*.476f;
        const auto lookButton=box(228,14,108,34);
        hotspot(palette,lookButton);
        g.rect(lookButton,color(hovered(palette)||menu!=LookMenu::Closed?0xe5dfff:0xf0edff),11);
        g.text(categoryName(prefs->look),box(235,14,73,34),13.5f,color(accent),700,true);
        g.path({{312,29},{316,33},{320,29}},color(accent),false,1.65f);
        Rect tabs=box(center-114,11,228,40);
        g.rect(tabs,color(0xf2f2f9),13);
        for(int i=0;i<2;i++) {
            int id=i?playground:library;
            auto b=box(tabs.left+3+i*111,tabs.top+3,111,34);
            hotspot(id,b);
            bool active=bool(i)==inPlay;
            if(active) {
                g.rect(box(b.left,b.top+1,111,35),color(0xdcdcec,.8f),10);
                g.rect(b,color(0xffffff),10);
            } else if(hovered(id)) g.rect(b,color(0xe9e8f9),10);
            auto col=color(active?accent:gray);
            if(i) pointerIcon(g,midX(b)-28,30,col);
            else smallGrid(g,midX(b)-34,31,col);
            g.text(i?L"游標試玩":L"動作圖鑑",box(b.left+28,b.top,76,34),14,col,700,true);
        }
        const float right=W-149;
        float sx=right-237;
        auto sw=box(sx,13,116,36);
        hotspot(desktop,sw);
        if(hovered(desktop)) g.rect(sw,color(0xf1effe),11);
        g.text(L"桌面顯示",box(sx+7,13,61,36),13,color(gray),700);
        g.rect(box(sx+72,21,36,20),color(prefs->visible?accent:0xc4c3d8),10);
        g.dot(sx+(prefs->visible?98:82),31,7.1f,color(0xffffff));
        for(int id:{mute,settings}) {
            float x=right-(id==mute?76:34);
            hotspot(id,box(x-18,13,36,36));
            if(hovered(id)) g.dot(x,31,18,color(0xf0edfc));
            Color tint=color(hovered(id)?accent:0x4a4968);
            if(id==mute) soundIcon(g,x,31,tint,prefs->sound);
            else gear(g,x,31,tint);
        }
        g.line(right,21,right,41,color(0xe5e5f0),1);
        for(int id:{minimize,maximize,dismiss}) {
            float x=W-117+46*(id-minimize);
            auto r=box(x-23,0,46,61);
            hotspot(id,r);
            if(hovered(id)) g.rect(r,color(id==dismiss?0xde4053:0xeeeef7));
            auto c=color(hovered(id)&&id==dismiss?0xffffff:0x524f6b);
            if(id==minimize) g.line(x-5,31,x+5,31,c,1.3f);
            if(id==maximize) {
                if(hwnd && IsZoomed(hwnd)) {
                    g.border(box(x-3,25,9,9),1,c,1.25f);
                    g.rect(box(x-6,28,9,9),color(hovered(id)?0xeeeef7:0xffffff));
                    g.border(box(x-6,28,9,9),1,c,1.25f);
                } else g.border(box(x-5,26,10,10),1,c,1.25f);
            }
            if(id==dismiss) { g.line(x-5,26,x+5,36,c,1.3f); g.line(x+5,26,x-5,36,c,1.3f); }
        }
    }

    void wardrobe(Canvas& g) {
        auto panel=[&](Rect r) {
            for(int i=6;i>=1;i--)
                g.rect({r.left-i,r.top+5-i,r.right+i,r.bottom+6+i},color(0x241949,.012f),18.f+i);
            g.rect(r,color(0xffffff),18);
            g.border(r,18,color(0xe4e1f4));
        };
        auto preview=[&](Look look) {
            return looks[int(look)].Get();
        };
        hotspot(closePalette,box(0,52,W,H-52));
        const float otherRow=64.f+56*primaryLookCount;
        panel(box(220,56,200,otherRow+4));
        const bool expanded=menu==LookMenu::Other;
        const bool human=int(prefs->look)<humanLookCount;
        auto item=[&](int id,Rect b,bool active) {
            hotspot(id,b);
            g.rect(b,color(active?0xeeeaff:hovered(id)?0xf1effc:0xf9f9fc),11);
        };
        for(int i=0;i<primaryLookCount;i++) {
            const int id=mainLookItems[i];
            const Look look=menuLook(id);
            const bool active=prefs->look==look;
            const float y=64.f+56*i;
            item(id,box(228,y,184,52),active);
            g.image(preview(look),box(233,y+1,50,50));
            g.text(categoryName(look),box(292,y+1,90,50),15,color(active?accent:ink),700);
            if(active) g.path({{382,y+26},{387,y+31},{396,y+21}},color(accent),false,2);
            else g.text(std::to_wstring(humanLookCount+i+1),box(379,y+1,21,50),11,color(muted),600,true,true);
        }
        item(otherLooks,box(228,otherRow,184,52),expanded || human);
        const auto tint=color(expanded || human?accent:gray);
        for(int i=0;i<4;i++)
            g.rect(box(247+13.f*(i%2),otherRow+15+13.f*(i/2),9,9),tint,2.5f);
        g.text(L"其他",box(292,otherRow+1,90,50),15,tint,700);
        g.path({{386,otherRow+21},{391,otherRow+26},{386,otherRow+31}},tint,false,1.8f);

        if(expanded) {
            panel(box(432,56,117+101*(humanLookCount-1),171));
            for(int i=0;i<humanLookCount;i++) {
                bool active=prefs->look==Look(i);
                auto b=box(443+101.f*i,67,96,149);
                item(chooseLook+i,b,active);
                if(active) g.border(b,11,color(0x8370d8),1.6f);
                g.image(preview(Look(i)),box(b.left-2,b.top+4,100,100));
                g.text(lookNames[i],box(b.left,b.top+101,96,24),14,color(active?accent:ink),700,true);
                g.text(std::to_wstring(i+1),box(b.left,b.top+124,96,18),11,color(muted),600,true,true);
            }
        }
    }

    void catalogue(Canvas& g) {
        auto panel=box(22,82,split-18,H-246);
        g.rect(panel,color(0xffffff),19);
        g.border(panel,19,color(0xe6e5f1));
        g.text(L"動作庫",box(42,94,104,38),19,color(ink),700);
        g.text(L"16",box(105,99,32,29),14,color(accent),700,true,true);
        float left=33,top=143;
        float tileW=(panel.right-left-11-3*6)/4;
        float tileH=(panel.bottom-top-12-3*7)/4;
        for(int i=0;i<clipCount;i++) {
            const Clip key=Clip(i);
            float x=left+(i%4)*(tileW+6),y=top+(i/4)*(tileH+7);
            auto tile=box(x,y,tileW,tileH);
            hotspot(thumb+i,tile);
            const bool current=selected==key;
            bool active=hovered(thumb+i);
            g.rect(tile,color(current?0xeeebff:active?0xf3f1fc:0xf9f9fd),13);
            if(current) {
                g.border(inset(tile,.65f),12.5f,color(0x8170e6),1.65f);
                g.dot(x+tileW-11,y+11,3.1f,color(accent));
            }
            const float diameter=std::min((tileH-25)*1.06f,tileW+3);
            float cy=y+(tileH-20)*.50f+(key>=Clip::Sit&&key<=Clip::Sleep?-5:0);
            g.image(thumbnails[i].Get(),box(midX(tile)-diameter/2,cy-diameter/2,diameter,diameter));
            g.text(clipName(key,prefs->look),box(x+1,y+tileH-29,tileW-2,24),13.5f,color(current?accent:0x45445f),current?700:500,true);
        }
    }

    void scenery(Canvas& g,Rect r) {
        bool dark=theme==2;
        g.wash(r,color(dark?0x222446:(theme?0xffffff:0xe8edff)),
                 color(dark?0x302748:(theme?0xfafafd:0xf8eaff)),20);
        const float x=midX(r), y=midY(r);
        const float w=r.right-r.left,h=r.bottom-r.top;
        if(theme!=1) {
            g.halo(x,y,w*.48f,h*.49f,color(dark?0x6355a4:0xffffff,dark?.38f:.82f));
            float orbitX=std::min(w*.37f,h*.48f);
            float orbitY=orbitX*.77f;
            auto orbitTint=color(0xffffff,dark?.10f:.77f);
            g.ring(x,y+5,orbitX,orbitY,orbitTint,1.25f,-18);
            g.ring(x,y+5,orbitX*1.11f,orbitY*.77f,orbitTint,1.f,24);
            for(int i=0;i<37;i++) {
                float fx=r.left+37+fmodf(53.7f+i*173.37f,w-72);
                float fy=r.top+67+fmodf(81.6f+i*67.9f,h-128);
                if(fabsf(fx-x)<w*.2f && fabsf(fy-y)<h*.4f) continue;
                g.dot(fx,fy,(i%3)*.4f+1,color(dark?0xdeccff:0x9989db,dark?.42f:.23f));
            }
            for(auto v:{Point{-.355f,-.10f},Point{.33f,-.196f},Point{-.273f,.22f},Point{.276f,.303f}}) {
                const float px=x+w*v.x, py=y+h*v.y;
                const auto hue=dark?0xa89cfe:(v.x<0?0xa594f6:0xe590c1);
                float size=v.y<0?9.5f:6;
                g.star(px,py,size,color(hue,.65f));
                g.star(px,py,size*.45f,color(0xffffff));
                g.star(px+size*1.6f,py-size,3.6f,color(0xffffff));
            }
        }
        g.border(r,20,color(dark?0x443d60:(theme?0xe5e5ef:0xe1dff7)));
    }

    void boneOverlay(Canvas& g,float left,float top,float pp) {
        const auto& j=stageJoints;
        for(size_t i=0;i<j.size();i++) {
            const auto& b=j[i];
            if(b.parent<0) continue;
            const auto& a=j[b.parent];
            const Point u{left+a.x*pp,top+a.y*pp},v{left+b.x*pp,top+b.y*pp};
            if(std::hypot(v.x-u.x,v.y-u.y)<3) continue;
            bool loose=b.name.find("Tail")==0 || b.name.find("Wave")==0 ||
                       b.name.find("Curl")==0 || b.name.find("Ends")==0 || b.name.find("Ear")==0;
            g.line(u.x,u.y,v.x,v.y,color(0x211735,.85f),4.1f);
            g.line(u.x,u.y,v.x,v.y,color(loose?0xffcf6b:0x78f6ff),1.9f);
        }
        for(const auto& b:j) {
            float x=left+b.x*pp,y=top+b.y*pp;
            g.dot(x,y,4,color(0x372959));
            g.dot(x,y,2.4f,color(0xffffff));
        }
    }

    Region playBounds() const { return {stage.left+9,stage.top+12,stage.right-9,stage.bottom-29}; }

    void renderModel(Canvas& g) {
        if(stageFailed || !stageBitmap) {
            g.text(L"無法繪製角色",stage,18,color(0xb5446a),700,true);
            return;
        }
        float side=stageDraw.side, cx=stageDraw.cx, cy=stageDraw.cy, step=stageDraw.step;
        if(inPlay && !demo && tracksPress(prefs->look)) {
            auto displayed=pet;
            placeStrike(displayed,stageJoints,side,step,playBounds());
            cx=displayed.x; cy=displayed.y;
        }
        auto dest=box(cx-side*.5f,cy-side*.5f,side,side);
        auto src=box(0,0,float(stageDraw.resolution),float(stageDraw.resolution));
        g.rt->PushAxisAlignedClip(inset(stage,6),D2D1_ANTIALIAS_MODE_ALIASED);
        const bool skeletal=showBones && !flatLook();
        g.image(stageBitmap.Get(),dest,skeletal?.64f:1.f,&src);
        if(skeletal) boneOverlay(g,dest.left,dest.top,step);
        g.rt->PopAxisAlignedClip();
    }

    void viewport(Canvas& g) {
        scenery(g,stage);
        float x=stage.left,top=stage.top,end=stage.right,bottom=stage.bottom;
        bool dark=theme==2;
        auto mainColor=color(dark?0xffffff:ink), hint=color(dark?0xc8c6e3:gray);
        hotspot(orbit,stage);
        renderModel(g);
        const Clip shown=inPlay?demo.value_or(pet.pose.clip):selected;
        const auto name=clipName(shown,prefs->look);
        auto label=inPlay?L"游標試玩":name;
        g.text(label,box(x+25,top+20,172,36),24,mainColor,700);
        const bool dragon=isDragon(prefs->look);
        if(dragon || prefs->look==Look::Whale) {
            const bool second=dragon?prefs->look==Look::Dragon:prefs->sunny;
            const wchar_t* const forms[]={L"人形",L"龍形"};
            const float optionWidth=dragon?57.f:84.f;
            g.text(dragon?L"形態":L"表情",box(x+144,top+23,35,30),13,mainColor,700);
            g.rect(box(x+182,top+22,2*optionWidth+3,32),color(dark?0x534c72:0xffffff,.89f),10);
            for(int i=0;i<2;++i) {
                int id=(dragon?humanoidForm:confidentWhale)+i;
                auto r=box(x+184+i*optionWidth,top+24,optionWidth-1,28);
                hotspot(id,r);
                bool active=second==(i!=0);
                if(active || hovered(id)) g.rect(r,color(active?accent:dark?0x756894:0xece8ff),8);
                g.text(dragon?forms[i]:whaleExpressions[i],r,13,active?color(0xffffff):mainColor,700,true);
            }
        }
        if(inPlay) {
            auto notice=box(midX(stage)-61,bottom-52,122,32);
            g.rect(notice,color(dark?0x19162f:0xffffff,.89f),16);
            g.dot(notice.left+20,midY(notice),4,color(0x50b998));
            g.text(name,box(notice.left+21,notice.top,93,32),14,mainColor,700,true);
        }
        auto tool=[&](int id,Rect r,bool active=false) {
            hotspot(id,r);
            g.rect(r,color(active?accent:(dark?0x4c4669:0xffffff),hovered(id)||active?1.f:.81f),10);
            if(hovered(id)) g.border(r,10,color(0x9584e1),1);
            return active?color(0xffffff):mainColor;
        };
        if(!flatLook()) {
            auto r=box(end-183,top+20,80,35);
            auto tint=tool(bones,r,showBones);
            skeletonIcon(g,r.left+19,midY(r),tint);
            g.text(L"骨架",box(r.left+33,r.top,42,35),13.5f,tint,700,true);
        }
        auto c=tool(background,box(end-96,top+20,35,35));
        g.ring(end-78.5f,top+37.5f,8,8,c,1.45f);
        g.dot(end-78.5f,top+37.5f,5.55f,color(theme==0?0xb4a9fc:(theme==1?0xe0e3ef:0x25253e)));
        c=tool(reset,box(end-54,top+20,35,35));
        float a=end-36,b=top+37.5f;
        g.path({{a-7,b-5},{a-3,b-8},{a+3,b-8},{a+7,b-4},{a+7,b+3},{a+3,b+7},
                {a-3,b+7},{a-7,b+3}},c,false,1.6f);
        g.path({{a-7,b-9},{a-7,b-3},{a-1,b-3}},c,false,1.6f);
        if(!inPlay && !flatLook()) {
            auto turns=box(midX(stage)-64,bottom-50,128,32);
            g.rect(turns,color(dark?0x534c72:0xffffff,.86f),16);
            float y=midY(turns);
            for(int i=-1;i<=1;i+=2) {
                int id=i<0?turnLeft:turnRight;
                float cx=midX(turns)+i*46;
                hotspot(id,box(cx-17,y-16,34,32));
                if(hovered(id)) g.dot(cx,y,14,color(dark?0x756894:0xece8ff));
                arrow(g,cx,y,float(i),mainColor);
            }
            int degrees=int(std::lround(std::remainder(yaw,360.f)));
            g.text(std::to_wstring(degrees)+L"°",turns,14,mainColor,600,true,true);
        }
        if(!inPlay && showBones && !flatLook())
            g.text(std::to_wstring(stageJoints.size())+L" 個關節",box(end-106,bottom-49,88,32),13,mainColor,700,true);
        else if(!inPlay)
            g.text(std::to_wstring(int(std::round(zoom*100)))+L"%",box(end-88,bottom-49,70,32),13,hint,500,true,true);
    }

    void player(Canvas& g) {
        const float top=H-149;
        const auto panel=box(22,top,W-44,128);
        g.rect(panel,color(0xffffff),19);
        g.border(panel,19,color(0xe6e5f1));
        float cx=104,y=top+49;
        for(int i=-1;i<=1;i++) {
            int id=i<0?prev:(i==0?play:next);
            float x=cx+i*47;
            hotspot(id,box(x-(i?17:23),y-21,i?34.f:46.f,42));
            if(i==0) {
                g.dot(x,y,23,color(hovered(play)?0x5143c6:accent));
                if(playing) {
                    g.rect(box(x-7,y-8,5,16),color(0xffffff),1.4f);
                    g.rect(box(x+2,y-8,5,16),color(0xffffff),1.4f);
                } else g.path({{x-5,y-9},{x+9,y},{x-5,y+9}},color(0xffffff));
            } else {
                if(hovered(id)) g.dot(x,y,16,color(0xf1efff));
                Color c=color(hovered(id)?accent:0x4b4866);
                g.line(x+i*5.5f,y-6,x+i*5.5f,y+6,c,2.1f);
                g.path({{x-i*5,y-6},{x+i*3,y},{x-i*5,y+6}},c);
            }
        }
        int n=int(frameCount(selected)), current=std::clamp(int(phase*n+.0001f),0,n-1);
        g.text(two(current+1)+L"  /  "+two(n),box(45,top+79,118,28),14,color(gray),600,true,true);
        Rect rate=box(173,top+39,47,39);
        hotspot(speed,rate);
        g.rect(rate,color(hovered(speed)?0xe6e1ff:0xf2f0fc),10);
        g.text(speedNames[speedIndex],rate,14,color(accent),700,true,true);
        g.line(235,top+23,235,top+104,color(0xe7e6f2),1);
        timeline=box(254,top+17,W-470,94);
        const float strip=timeline.right-timeline.left;
        const float frameW=strip/samples;
        const float h=std::min(frameW-5,65.f);
        hotspot(scrub,timeline);
        for(int i=0;i<samples;i++) {
            float x=timeline.left+frameW*i;
            auto tile=box(x+1,timeline.top+1,frameW-4,65);
            bool marked=std::min(int(phase*samples+.0001f),samples-1)==i;
            g.rect(tile,color(marked?0xedeaff:0xf6f6fc),8);
            g.image(film[i].Get(),box(midX(tile)-h*.5f,midY(tile)-h*.5f,h,h));
            if(marked) g.border(inset(tile,.6f),7.5f,color(0x9b8be4),1.2f);
        }
        float lineY=top+101,left=timeline.left+3,right=timeline.right-5;
        float knob=left+phase*(right-left);
        g.line(left,lineY,right,lineY,color(0xe4e4f0),4);
        g.line(left,lineY,knob,lineY,color(0x7461db),4);
        g.dot(knob,lineY,7.5f,color(0xe0dbfa));
        g.dot(knob,lineY,5.3f,color(accent));
        g.line(W-202,top+23,W-202,top+104,color(0xe7e6f2),1);
        for(int i=0;i<2;i++) {
            int id=i?exportSheet:exportStill;
            auto r=box(W-184,top+20+i*48,144,40);
            hotspot(id,r);
            g.rect(r,color(hovered(id)?0xece9fc:0xf6f5fc),11);
            auto col=color(hovered(id)?0x4939ad:0x514c77);
            if(i) smallGrid(g,r.left+23,midY(r),col);
            else cameraIcon(g,r.left+23,midY(r),col);
            g.text(i?L"匯出序列圖":L"儲存單格",box(r.left+37,r.top,99,40),14,col,700,true);
        }
    }

    void playControls(Canvas& g) {
        auto bg=box(22,H-99,W-44,78);
        g.rect(bg,color(0xffffff),17);
        g.border(bg,17,color(0xe6e5f1));
        float cy=midY(bg);
        g.text(L"試玩大小",box(44,cy-18,75,36),14,color(ink),700);
        for(int k:{-1,1}) {
            float x=184.f+k*49.f;
            int id=k<0?smaller:larger;
            hotspot(id,box(x-17,cy-17,34,34));
            g.dot(x,cy,16,color(hovered(id)?0xe3ddff:0xf0edff));
            g.line(x-5,cy,x+5,cy,color(accent),1.6f);
            if(k>0) g.line(x,cy-5,x,cy+5,color(accent),1.6f);
        }
        g.text(std::to_wstring(demoHeight),box(156,cy-17,56,34),16,color(ink),600,true,true);
        g.line(275,cy-17,275,cy+17,color(0xe7e6f2),1);
        const Clip demoClips[]={Clip::Left,Clip::Right,Clip::Both,Clip::Drag,Clip::Meow,Clip::Spin,Clip::Tumble,Clip::Sleep};
        float w=(W-340)/8;
        for(int i=0;i<8;i++) {
            Clip key=demoClips[i];
            auto r=box(294+w*i,cy-20,w-5,40);
            auto id=thumb+int(key);
            hotspot(id,r);
            if(hovered(id) || demo==key) g.rect(r,color(0xeeeaff),11);
            g.text(clipName(key,prefs->look),r,14,color(hovered(id)||demo==key?accent:gray),700,true);
        }
    }

    void draw(ID2D1RenderTarget* rt,ID2D1SolidColorBrush* sharedBrush=nullptr) {
        hit.clear();
        Canvas g(style,rt,sharedBrush);
        shell(g);
        if(!inPlay) catalogue(g);
        viewport(g);
        if(inPlay) playControls(g);
        else player(g);
        if(menu!=LookMenu::Closed) wardrobe(g);
        if(tabMode) for(auto& h:hit)
            if(h.id==focus) g.border(inset(h.rect,1.3f),8,color(accent),1.8f);
        if(!toast.empty() && clockTime()-toastAt<2.6) {
            auto label=box(W/2-142,H-200,284,39);
            g.rect(label,color(0x31294a,.95f),15);
            g.text(toast,label,14,color(0xffffff),700,true);
        } else if(hovered(mute)||hovered(settings)||hovered(background)||hovered(reset)||hovered(dismiss)) {
            int id=tabMode?focus:hover;
            const wchar_t* resetLabel=inPlay?L"重設試玩":flatLook()?L"重設縮放":L"重設視角";
            const wchar_t* explain=id==mute?(prefs->sound?L"關閉音效":L"開啟音效"):id==settings?L"桌面設定":
                                   id==background?L"切換背景":id==dismiss?L"縮至系統匣":resetLabel;
            for(auto& h:hit) if(h.id==id) {
                Rect r=box(std::min(W-113,midX(h.rect)-52),h.rect.bottom+8,104,28);
                g.rect(r,color(0x332e50,.94f),7);
                g.text(explain,r,12,color(0xffffff),500,true);
            }
        }
    }

    bool exportFrames(const wchar_t* name, bool sheet, Look look, bool sunny, float angle, float tilt) {
        renderer->setLook(look);
        const int n=sheet?int(frameCount(selected)):1;
        const int columns=std::min(n,10);
        const int side=sheet?256:1200;
        std::vector<Pose> poses(n);
        for(int i=0;i<n;i++) {
            poses[i].clip=selected;
            poses[i].phase=sheet?float(i)/n:phase;
            poses[i].sunny=sunny;
        }
        const bool ok=renderer->exportSheet(name,poses.data(),n,columns,{side,side,side*.82f,angle,tilt,false,true});
        renderer->releaseExportTarget();
        return ok;
    }
    void save(bool sheet) {
        wchar_t file[32768];
        const Look look=prefs->look;
        const bool sunny=sunnyWhalePose();
        const float angle=viewYaw(),tilt=viewPitch();
        if(isDragon(look) || flatLook())
            swprintf_s(file,L"%ls-%ls%ls%ls.png",lookNames[int(look)],sunny?L"開心笑臉-":L"",
                       clipName(selected,look),sheet?L"-序列":L"");
        else swprintf_s(file,L"Gemini-%ls%ls.png",clipName(selected,look),sheet?L"-序列":L"");
        OPENFILENAMEW dialog{};
        dialog.lStructSize=sizeof(dialog); dialog.hwndOwner=hwnd;
        dialog.lpstrFilter=L"PNG 圖片 (*.png)\0*.png\0";
        dialog.lpstrFile=file; dialog.nMaxFile=ARRAYSIZE(file);
        dialog.lpstrDefExt=L"png";
        dialog.lpstrTitle=sheet?L"匯出透明序列圖":L"儲存透明圖片";
        dialog.Flags=OFN_OVERWRITEPROMPT|OFN_PATHMUSTEXIST|OFN_NOCHANGEDIR|OFN_EXPLORER;
        modal=true;
        if(GetSaveFileNameW(&dialog)) {
            auto old=SetCursor(LoadCursorW(nullptr,IDC_WAIT));
            bool ok=exportFrames(file,sheet,look,sunny,angle,tilt);
            renderer->setLook(prefs->look);
            SetCursor(old);
            message(ok?(sheet?L"已儲存透明序列圖":L"已儲存透明 PNG"):L"無法儲存圖片，請檢查路徑");
        }
        modal=false; tickAt=clockTime();
    }
    void preferencesMenu() {
        const HMENU m=CreatePopupMenu();
        if(!m) return;
        AppendMenuW(m,MF_STRING|MF_DISABLED,0,L"桌面角色高度");
        for(int v:{80,104,128,160,200}) {
            auto name=std::to_wstring(v)+L" px";
            AppendMenuW(m,MF_STRING|(v==prefs->height?MF_CHECKED:0),v,name.c_str());
        }
        AppendMenuW(m,MF_SEPARATOR,0,nullptr);
        AppendMenuW(m,MF_STRING|(prefs->hideFullscreen?MF_CHECKED:0),300,L"全螢幕時自動隱藏");
        AppendMenuW(m,MF_SEPARATOR,0,nullptr);
        AppendMenuW(m,MF_STRING,301,L"結束 Gemini cursor");
        POINT p{LONG((W-183)*scale),LONG(54*scale)};
        ClientToScreen(hwnd,&p);
        modal=true;
        auto id=TrackPopupMenu(m,TPM_RIGHTALIGN|TPM_TOPALIGN|TPM_RETURNCMD|TPM_NONOTIFY,p.x,p.y,0,hwnd,nullptr);
        DestroyMenu(m);
        modal=false;
        hover=none;
        tickAt=clockTime();
        if(id==301) PostQuitMessage(0);
        else if(id) {
            if(id==300) prefs->hideFullscreen=!prefs->hideFullscreen;
            else prefs->height=id;
            changed();
        }
    }
    void sound(Clip key,bool repeat=false) {
        double now=clockTime();
        if(prefs->sound && (repeat || now>lastSound+.16)) { cue(key); lastSound=now; }
    }
    void changePage(bool toPlay) {
        if(inPlay==toPlay) return;
        inPlay=toPlay;
        if(toPlay) {
            experiment=Follow{};
            demo.reset();
            probe={W*.42f,H*.42f};
            pet={};
            carriedButtons=0;
        }
        tickAt=clockTime();
        RECT r{};
        GetClientRect(hwnd,&r);
        measure(r.right,r.bottom,GetDpiForWindow(hwnd)/96.f);
        if(inPlay) updatePlay(tickAt);
        syncTimer();
        invalidate();
    }
    void select(Clip key) {
        if(inPlay) {
            demo=key;
            demoAt=clockTime();
        } else {
            selected=key;
            phase=0;
            playing=true;
            tickAt=clockTime();
            resetFilm();
        }
        syncTimer();
        sound(key);
    }
    void step(int direction) {
        playing=false;
        int n=int(frameCount(selected));
        int frame=std::clamp(int(phase*n+.0001f),0,n-1);
        phase=float((frame+direction+n)%n)/n;
        syncTimer();
    }
    void seek(float x) {
        float amount=(x-timeline.left-3)/(timeline.right-timeline.left-8);
        const float n=frameCount(selected);
        phase=std::clamp(floorf(amount*n),0.f,n-1)/n;
        playing=false;
        syncTimer();
    }
    void showMenu(LookMenu level) {
        menu=level;
        focus=level==LookMenu::Closed ? palette :
              level==LookMenu::Main ? chooseCat :
              int(prefs->look)<humanLookCount ? chooseLook+int(prefs->look) : chooseLook;
        invalidate();
    }
    void invoke(int id) {
        if(id==palette) {
            showMenu(menu==LookMenu::Closed?LookMenu::Main:LookMenu::Closed);
            return;
        }
        if(id==otherLooks) {
            if(menu!=LookMenu::Closed)
                showMenu(menu==LookMenu::Main?LookMenu::Other:LookMenu::Main);
            return;
        }
        if(id>=chooseLook && id<chooseLook+lookCount) {
            if(id<chooseLook+humanLookCount && menu!=LookMenu::Other) return;
            showMenu(LookMenu::Closed);
            prefs->look=menuLook(id);
            changed();
            return;
        }
        if(!available(id)) return;
        if(menu!=LookMenu::Closed) showMenu(LookMenu::Closed);
        if(id>=thumb && id<thumb+clipCount) select(Clip(id-thumb));
        switch(id) {
        case library:changePage(false);break;
        case playground:changePage(true);break;
        case desktop:
            prefs->visible=!prefs->visible;
            changed();
            message(prefs->visible?L"移出工作室即可看見桌面角色":L"已隱藏桌面角色");
            break;
        case mute:
            prefs->sound=!prefs->sound;
            changed();
            if(prefs->sound) cue(Clip::Left);
            break;
        case settings:preferencesMenu();break;
        case confidentWhale:case sunnyWhale:
            if(prefs->sunny!=(id==sunnyWhale)) {
                prefs->sunny=id==sunnyWhale;
                changed();
            }
            break;
        case humanoidForm:case dragonForm: {
            const auto look=id==humanoidForm?Look::DragonGirl:Look::Dragon;
            if(prefs->look!=look) {
                prefs->look=prefs->dragonLook=look;
                changed();
            }
            break;
        }
        case minimize:ShowWindow(hwnd,SW_MINIMIZE);break;
        case maximize:ShowWindow(hwnd,IsZoomed(hwnd)?SW_RESTORE:SW_MAXIMIZE);break;
        case dismiss:ShowWindow(hwnd,SW_HIDE);break;
        case play:playing=!playing;tickAt=clockTime();break;
        case prev:step(-1);break;
        case next:step(1);break;
        case speed:speedIndex=(speedIndex+1)%int(ARRAYSIZE(speeds));break;
        case bones:showBones=!showBones;break;
        case reset:
            if(!flatLook()) {
                yaw=isQuadruped(prefs->look)?defaultYaw(prefs->look):0;
                pitch=4;
                resetFilm();
            }
            zoom=1;
            if(inPlay) { demoHeight=172; demo.reset(); experiment=Follow{}; }
            break;
        case background:theme=(theme+1)%3;break;
        case turnLeft:case turnRight:yaw=std::remainder(yaw+(id==turnLeft?-45.f:45.f),360.f);resetFilm();break;
        case smaller:case larger:demoHeight=std::clamp(demoHeight+(id==smaller?-24:24),76,292);break;
        case exportStill:save(false);break;
        case exportSheet:save(true);break;
        }
        syncTimer();
        invalidate();
    }
    void updatePlay(double now) {
        auto previous=pet.pose.clip;
        pet=experiment.tick(now,probe,playBounds(),float(demoHeight),prefs->look);
        if(demo && now-demoAt>info(*demo).seconds) demo.reset();
        const bool repeat=aimedStrike(prefs->look,pet.pose.clip);
        if(!demo && pet.entered && (repeat || previous!=pet.pose.clip)) sound(pet.pose.clip,repeat);
        probe.pressLeft=probe.pressRight=probe.pressMiddle=false;
        probe.hasPressPoint=false;
        probe.wheel=0;
    }
    void tick() {
        if(!IsWindowVisible(hwnd) || IsIconic(hwnd) || locked || modal) {
            if(!modal) syncTimer();
            return;
        }
        double now=clockTime();
        const double elapsed=std::clamp(now-tickAt,0.,.15);
        tickAt=now;
        // A paused timeline has no other source of paints after a driver reset.
        if(retryPaintAt && now>=retryPaintAt) {
            retryPaintAt=0;
            lastStageKey.valid=false;
            invalidate();
        }
        if(inPlay) updatePlay(now);
        else if(playing)
            phase=std::fmod(phase+float(elapsed)*speeds[speedIndex]/info(selected).seconds,1.f);
        pointerWake=false;
        if(!toast.empty() && now-toastAt>2.6) { toast.clear(); invalidate(); }
        if(inPlay || playing || !toast.empty() || (now>=retryTilesAt && hasPendingTiles())) invalidate();
        syncTimer();
    }
    void pointer(UINT msg, WPARAM wp, LPARAM lp) {
        POINT pt{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        if(msg==WM_MOUSEWHEEL || msg==WM_MOUSEHWHEEL) ScreenToClient(hwnd,&pt);
        float x=pt.x/scale,y=pt.y/scale;
        int id=which(x,y);
        if(msg==WM_MOUSEMOVE && !tracking) {
            TRACKMOUSEEVENT event{sizeof(event),TME_LEAVE,hwnd,0};
            TrackMouseEvent(&event);tracking=true;
        }
        tabMode=false;
        if(hover!=id) { hover=id;invalidate(); }
        // A shortcut can switch pages or looks before the captured button is released.
        if(rightCapture && msg==WM_RBUTTONUP) {
            rightCapture=false;
            held=none;
            probe.left=false;
            if(GetCapture()==hwnd) ReleaseCapture();
            invalidate();
            return;
        }
        // A release can arrive over a toolbar after a press in the playground.
        // Raw input on the desktop reports the physical sides of the mouse.
        const bool swapped=inPlay && tracksPress(prefs->look) && GetSystemMetrics(SM_SWAPBUTTON);
        bool& left=swapped?probe.right:probe.left;
        bool& right=swapped?probe.left:probe.right;
        if(msg==WM_LBUTTONUP) left=false;
        if(msg==WM_RBUTTONUP) right=false;
        if(msg==WM_MBUTTONUP) probe.middle=false;
        if(inPlay && (id==orbit || held==orbit)) {
            const bool pointerMoved=msg!=WM_MOUSEMOVE || fabsf(probe.x-x)>1 || fabsf(probe.y-y)>1;
            if(pointerMoved) demo.reset();
            probe.x=std::clamp(x,stage.left,stage.right);
            probe.y=std::clamp(y,stage.top,stage.bottom);
            left=(wp&MK_LBUTTON)!=0;
            probe.middle=(wp&MK_MBUTTON)!=0;
            right=(wp&MK_RBUTTON)!=0;
            const bool pressLeft=msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK;
            const bool pressRight=msg==WM_RBUTTONDOWN || msg==WM_RBUTTONDBLCLK;
            const bool pressMiddle=msg==WM_MBUTTONDOWN || msg==WM_MBUTTONDBLCLK;
            // Require a fresh press after a look switch released a captured drag.
            carriedButtons&=wp;
            if(pressLeft) carriedButtons&=~WPARAM(MK_LBUTTON);
            if(pressRight) carriedButtons&=~WPARAM(MK_RBUTTON);
            if(pressMiddle) carriedButtons&=~WPARAM(MK_MBUTTON);
            left=left && !(carriedButtons&MK_LBUTTON);
            right=right && !(carriedButtons&MK_RBUTTON);
            probe.middle=probe.middle && !(carriedButtons&MK_MBUTTON);
            probe.pressLeft|=swapped?pressRight:pressLeft;
            probe.pressRight|=swapped?pressLeft:pressRight;
            probe.pressMiddle|=pressMiddle;
            if(tracksPress(prefs->look) && (pressLeft || pressRight || pressMiddle)) {
                // Consume this edge before the next message can overwrite its position.
                updatePlay(clockTime());
                syncTimer();
                invalidate();
            } else if(pointerMoved) {
                // Stay fast until the next tick, even if a paint comes first.
                pointerWake=true;
                syncTimer();
            }
            if(msg==WM_MOUSEWHEEL || msg==WM_MOUSEHWHEEL) probe.wheel=GET_WHEEL_DELTA_WPARAM(wp);
            // Only the physical left button starts a pet drag. Other controls
            // continue to use the primary button chosen in Windows.
            if(swapped && (held==orbit || held==none)) {
                if(pressRight) {
                    held=focus=orbit;
                    rightCapture=true;
                    SetCapture(hwnd);
                }
                return;
            }
        }
        if(msg==WM_LBUTTONDOWN || msg==WM_LBUTTONDBLCLK) {
            held=id;
            if(menu==LookMenu::Closed) focus=id;
            lastX=x;lastY=y;
            if(held!=none && (held!=orbit || inPlay || !flatLook())) SetCapture(hwnd);
            if(id==scrub) { seek(x);invalidate(); }
            if(id==orbit&&!inPlay&&msg==WM_LBUTTONDBLCLK) invoke(reset);
        } else if(msg==WM_MOUSEMOVE) {
            if(held==scrub) { seek(x);invalidate(); }
            if(held==orbit && !inPlay && !flatLook()) {
                yaw=std::remainder(yaw+(x-lastX)*.57f,360.f);
                pitch=std::clamp(pitch-(y-lastY)*.28f,-18.f,30.f);
                lastX=x;lastY=y;invalidate();
            }
        } else if(msg==WM_LBUTTONUP) {
            int old=held;
            held=none;
            if(GetCapture()==hwnd) ReleaseCapture();
            if(old==orbit && !inPlay && !flatLook()) resetFilm();
            else if(id==old && id!=scrub) invoke(id);
            invalidate();
        } else if(msg==WM_MOUSEWHEEL && id==orbit && !inPlay) {
            zoom=std::clamp(zoom+.05f*GET_WHEEL_DELTA_WPARAM(wp)/120.f,.6f,1.23f);
            invalidate();
        }
    }
    void key(WPARAM vk) {
        if(vk>=VK_NUMPAD1 && vk<=VK_NUMPAD9) vk='1'+vk-VK_NUMPAD1;
        constexpr WPARAM firstPrimary='1'+humanLookCount;
        if(vk>=firstPrimary && vk<firstPrimary+primaryLookCount) {
            invoke(mainLookItems[vk-firstPrimary]);
            return;
        }
        if(menu!=LookMenu::Closed) {
            const bool other=menu==LookMenu::Other;
            if(other && vk>='1' && vk<WPARAM('1'+humanLookCount))
                invoke(chooseLook+int(vk-'1'));
            else if(vk==VK_ESCAPE || (other && vk==VK_LEFT && focus==chooseLook)) {
                showMenu(other?LookMenu::Main:LookMenu::Closed);
                if(other) focus=otherLooks;
                tabMode=true;
            } else if(vk==VK_RETURN || vk==VK_SPACE || (vk==VK_RIGHT && focus==otherLooks)) {
                tabMode=true;
                invoke(focus);
            } else if(vk==VK_TAB || vk==VK_UP || vk==VK_DOWN || vk==VK_LEFT || vk==VK_RIGHT) {
                bool reverse=vk==VK_UP || vk==VK_LEFT || (vk==VK_TAB && (GetKeyState(VK_SHIFT)&0x8000));
                if(other)
                    focus=chooseLook+(focus-chooseLook+humanLookCount+(reverse?-1:1))%humanLookCount;
                else {
                    const int n=ARRAYSIZE(mainLookItems);
                    const int i=int(std::find(std::begin(mainLookItems),std::end(mainLookItems),focus)-std::begin(mainLookItems));
                    focus=mainLookItems[(i+n+(reverse?-1:1))%n];
                }
                tabMode=true;
                invalidate();
            }
            return;
        }
        if(vk==VK_TAB) {
            auto it=std::find_if(hit.begin(),hit.end(),[&](const RegionHit& h) { return h.id==focus; });
            bool reverse=(GetKeyState(VK_SHIFT)&0x8000)!=0;
            if(hit.empty()) return;
            int n=int(hit.size()),i=it==hit.end()?(reverse?0:-1):int(it-hit.begin());
            do i=(i+(reverse?-1:1)+n)%n;
            while(!available(hit[i].id));
            focus=hit[i].id;
            tabMode=true;
        } else if(vk==VK_RETURN && tabMode) invoke(focus);
        else if(vk==VK_ESCAPE) {
            if(inPlay) changePage(false);
            else ShowWindow(hwnd,SW_HIDE);
        } else if(vk=='B') invoke(bones);
        else if(vk=='R') invoke(reset);
        else if(vk=='M') invoke(mute);
        else if(vk=='P') changePage(!inPlay);
        else if(!inPlay) {
            if(vk==VK_SPACE) invoke(play);
            if(vk==VK_LEFT || vk==VK_RIGHT) {
                bool rotate=(GetKeyState(VK_SHIFT)&0x8000)!=0;
                invoke(vk==VK_LEFT?(rotate?turnLeft:prev):(rotate?turnRight:next));
            }
            if(vk==VK_UP || vk==VK_DOWN) select(Clip((int(selected)+(vk==VK_UP?-1:1)+clipCount)%clipCount));
            if(vk=='S' && (GetKeyState(VK_CONTROL)&0x8000)) save((GetKeyState(VK_SHIFT)&0x8000)!=0);
        }
        invalidate();
    }
    void present() {
        RECT r{}; GetClientRect(hwnd,&r);
        if(locked || !r.right || !r.bottom) {
            return;
        }
        measure(r.right,r.bottom,GetDpiForWindow(hwnd)/96.f);
        syncLook();
        if(!ensureSwapChain(UINT(r.right),UINT(r.bottom))) {
            if(!retryPaintAt) retryPaintAt=clockTime()+1.05;
            return;
        }
        prepareResources(false);
        if(renderer->deviceGeneration()!=lastDeviceGen) {
            if(!ensureSwapChain(UINT(r.right),UINT(r.bottom))) {
                if(!retryPaintAt) retryPaintAt=clockTime()+1.05;
                return;
            }
            prepareResources(false);
        }
        d2dContext->SetTarget(backBuffer.Get());
        d2dContext->SetDpi(96.f*scale,96.f*scale);
        d2dContext->BeginDraw();
        draw(d2dContext.Get(),solidBrush.Get());
        HRESULT hr=d2dContext->EndDraw();
        if(SUCCEEDED(hr))
            hr=swapChain->Present(0,swapTearing ? DXGI_PRESENT_ALLOW_TEARING : 0);
        if(hr==D2DERR_RECREATE_TARGET ||
           hr==DXGI_ERROR_DEVICE_REMOVED ||
           hr==DXGI_ERROR_DEVICE_RESET) {
            releaseAllD2D();
            if(!retryPaintAt) retryPaintAt=clockTime()+1.05;
        } else if(FAILED(hr)) {
            releaseSwapChain();
            if(!retryPaintAt) retryPaintAt=clockTime()+1.05;
        }
    }
    void paint() {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd,&ps);
        present();
        EndPaint(hwnd,&ps);
        syncTimer();
    }
    LRESULT hitTest(LPARAM lp) {
        POINT p{GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};
        ScreenToClient(hwnd,&p);
        RECT rc{};GetClientRect(hwnd,&rc);
        int edge=std::max(5,MulDiv(6,GetDpiForWindow(hwnd),96));
        if(!IsZoomed(hwnd)) {
            bool l=p.x<edge,r=p.x>=rc.right-edge,t=p.y<edge,b=p.y>=rc.bottom-edge;
            if(t) return l?HTTOPLEFT:r?HTTOPRIGHT:HTTOP;
            if(b) return l?HTBOTTOMLEFT:r?HTBOTTOMRIGHT:HTBOTTOM;
            if(l) return HTLEFT;
            if(r) return HTRIGHT;
        }
        if(p.y/scale<62 && which(p.x/scale,p.y/scale)==none) return HTCAPTION;
        return HTCLIENT;
    }
    static LRESULT CALLBACK dispatch(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp) {
        State* s=reinterpret_cast<State*>(GetWindowLongPtrW(hwnd,GWLP_USERDATA));
        if(msg==WM_NCCREATE) {
            s=static_cast<State*>(reinterpret_cast<CREATESTRUCTW*>(lp)->lpCreateParams);
            SetWindowLongPtrW(hwnd,GWLP_USERDATA,reinterpret_cast<LONG_PTR>(s));
            s->hwnd=hwnd;
        }
        if(!s) return DefWindowProcW(hwnd,msg,wp,lp);
        switch(msg) {
        case WM_NCCALCSIZE:
            if(wp) return 0;
            break;
        case WM_NCHITTEST: return s->hitTest(lp);
        case WM_GETMINMAXINFO: {
            auto* m=reinterpret_cast<MINMAXINFO*>(lp);
            UINT dpi=GetDpiForWindow(hwnd);
            MONITORINFO mi{sizeof(mi),{},{},0};
            if(GetMonitorInfoW(MonitorFromWindow(hwnd,MONITOR_DEFAULTTONEAREST),&mi)) {
                m->ptMaxPosition={mi.rcWork.left-mi.rcMonitor.left,mi.rcWork.top-mi.rcMonitor.top};
                m->ptMaxSize={mi.rcWork.right-mi.rcWork.left,mi.rcWork.bottom-mi.rcWork.top};
                m->ptMinTrackSize={std::min<LONG>(m->ptMaxSize.x,MulDiv(858,dpi,96)),
                                   std::min<LONG>(m->ptMaxSize.y,MulDiv(595,dpi,96))};
            }
            return 0;
        }
        case WM_DPICHANGED: {
            const RECT& r=*reinterpret_cast<RECT*>(lp);
            SetWindowPos(hwnd,nullptr,r.left,r.top,r.right-r.left,r.bottom-r.top,SWP_NOZORDER|SWP_NOACTIVATE);
            s->invalidate();return 0;
        }
        case WM_SIZE:
            if(wp==SIZE_MINIMIZED) {
                s->syncTimer(false);
                if(s->onLeave) s->onLeave();
            } else {
                s->syncTimer();
                s->invalidate();
            }
            return 0;
        case WM_ACTIVATE:
            if(LOWORD(wp)==WA_INACTIVE && s->menu!=LookMenu::Closed)
                s->showMenu(LookMenu::Closed);
            break;
        case WM_SHOWWINDOW:
            if(wp) {
                s->tickAt=clockTime();
                s->syncTimer(true);
            } else {
                s->syncTimer(false);
                s->releaseSwapChain();
                s->releaseSurfaceWrappers();
                s->renderer->releaseStudioTargets();
                s->showMenu(LookMenu::Closed);
                if(s->onLeave) s->onLeave();
            }
            return 0;
        case WM_WTSSESSION_CHANGE:
            switch(wp) {
            case WTS_SESSION_LOCK:
            case WTS_REMOTE_DISCONNECT:
            case WTS_CONSOLE_DISCONNECT:
                s->locked=true;
                break;
            case WTS_SESSION_UNLOCK:
            case WTS_REMOTE_CONNECT:
            case WTS_CONSOLE_CONNECT:
                s->locked=false;
                s->tickAt=clockTime();
                s->invalidate();
                break;
            }
            s->syncTimer();
            return 0;
        case WM_DESTROY:
            if(s->wtsRegistered) {
                WTSUnRegisterSessionNotification(hwnd);
                s->wtsRegistered=false;
            }
            if(s->timerInterval!=0) {
                KillTimer(hwnd,1);
                s->timerInterval=0;
            }
            s->releaseAllD2D();
            s->renderer->releaseStudioTargets();
            return 0;
        case WM_CLOSE: ShowWindow(hwnd,SW_HIDE);return 0;
        case WM_PAINT: s->paint();return 0;
        case WM_ERASEBKGND:return 1;
        case WM_TIMER: if(wp==1) s->tick();return 0;
        case WM_LBUTTONDOWN: case WM_LBUTTONUP: case WM_LBUTTONDBLCLK:
        case WM_MBUTTONDOWN: case WM_MBUTTONUP: case WM_MBUTTONDBLCLK:
        case WM_RBUTTONDOWN: case WM_RBUTTONUP: case WM_RBUTTONDBLCLK:
        case WM_MOUSEMOVE: case WM_MOUSEWHEEL: case WM_MOUSEHWHEEL:
            s->pointer(msg,wp,lp);return 0;
        case WM_CAPTURECHANGED:
            s->rightCapture=false;
            // Frames drawn during an interrupted orbit can have different angles.
            if(s->held==orbit && !s->inPlay) { s->resetFilm();s->invalidate(); }
            s->held=none;
            s->probe.left=s->probe.middle=s->probe.right=false;
            // A drag released outside the window sends no WM_MOUSELEAVE.
            if(s->onLeave) s->onLeave();
            return 0;
        case WM_MOUSELEAVE:
            s->hover=none; s->tracking=false;
            if(s->held!=orbit) s->probe.left=s->probe.right=s->probe.middle=false;
            s->invalidate();
            if(s->onLeave) s->onLeave();
            return 0;
        case WM_SETCURSOR:
            if(LOWORD(lp)==HTCLIENT) {
                LPCWSTR cursor=IDC_ARROW;
                if(s->hover==orbit) { if(!s->inPlay && !s->flatLook()) cursor=IDC_SIZEALL; }
                else if(s->hover==scrub) cursor=IDC_SIZEWE;
                else if(s->hover!=none) cursor=IDC_HAND;
                SetCursor(LoadCursorW(nullptr,cursor));return TRUE;
            }
            break;
        case WM_KEYDOWN:
            if(!(lp&(1<<30)) || wp==VK_LEFT || wp==VK_RIGHT) s->key(wp);
            return 0;
        case WM_APP+1:
            s->reveal();
            return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    bool ensureResources() {
        if(style.shapes) return true;
        // Keep a half-started set of fonts from passing the check on a retry.
        Typeface fresh;
        if(!fresh.start()) return false;
        style=std::move(fresh);
        return true;
    }
    bool ensureClass() {
        if(classRegistered) return true;
        WNDCLASSW wc{};
        wc.style=CS_DBLCLKS|CS_HREDRAW|CS_VREDRAW;
        wc.lpfnWndProc=State::dispatch;
        wc.hIcon=icon; wc.hInstance=module; wc.lpszClassName=studioClass;
        classRegistered=RegisterClassW(&wc)!=0 || GetLastError()==ERROR_CLASS_ALREADY_EXISTS;
        return classRegistered;
    }
    void reveal() {
        if(!hwnd) {
            if(!ensureResources() || !ensureClass()) {
                MessageBoxW(nullptr,L"無法啟動 Direct2D 工作室。",L"Gemini cursor",MB_ICONERROR);
                return;
            }
            POINT cursor{}; GetCursorPos(&cursor);
            MONITORINFO monitor{sizeof(monitor),{},{},0};
            GetMonitorInfoW(MonitorFromPoint(cursor,MONITOR_DEFAULTTONEAREST),&monitor);
            RECT work=monitor.rcWork;
            float dpi=GetDpiForSystem()/96.f;
            int width=std::min<int>(int(designW*dpi),work.right-work.left-32);
            int height=std::min<int>(int(designH*dpi),work.bottom-work.top-32);
            HWND h=CreateWindowExW(WS_EX_APPWINDOW,studioClass,L"Gemini cursor · 動作工作室",
                        WS_OVERLAPPEDWINDOW|WS_CLIPCHILDREN,work.left+(work.right-work.left-width)/2,
                        work.top+(work.bottom-work.top-height)/2,width,height,nullptr,nullptr,module,this);
            if(!h) {
                hwnd=nullptr;
                MessageBoxW(nullptr,L"無法開啟動作工作室。",L"Gemini cursor",MB_ICONERROR);
                return;
            }
            int corner=2;
            DwmSetWindowAttribute(hwnd,33,&corner,sizeof(corner));
            MARGINS margins{1,1,1,1};
            DwmExtendFrameIntoClientArea(hwnd,&margins);
            wtsRegistered=WTSRegisterSessionNotification(hwnd,NOTIFY_FOR_THIS_SESSION)!=FALSE;
        }
        ShowWindow(hwnd,IsIconic(hwnd)?SW_RESTORE:SW_SHOW);
        SetForegroundWindow(hwnd);
        invalidate();
    }
};

Studio::Studio():state(std::make_unique<State>()) {}
Studio::~Studio() { close(); }
bool Studio::init(HINSTANCE instance,HICON icon,Renderer& renderer,Preferences& prefs,
                  std::function<void()> changed,std::function<void(Clip)> sound,
                  std::function<void()> onLeave) {
    State& s=*state;
    s.module=instance; s.icon=icon; s.renderer=&renderer; s.prefs=&prefs;
    s.changed=std::move(changed);s.cue=std::move(sound);s.onLeave=std::move(onLeave);
    return true;
}
void Studio::show() { state->reveal(); }
void Studio::update() { if(!state->hwnd) return; state->syncLook(); state->invalidate(); }
HWND Studio::window() const { return state->hwnd; }
void Studio::close() {
    if(state->hwnd) { DestroyWindow(state->hwnd);state->hwnd=nullptr; }
    if(state->classRegistered && state->module) UnregisterClassW(studioClass,state->module);
    state->classRegistered=false;
    state->module=nullptr;
}
bool Studio::containsPointer() const {
    const auto w=state->hwnd;
    if(!w||!IsWindowVisible(w)||IsIconic(w)) return false;
    if(state->modal || GetCapture()==w) return true;
    POINT p{};
    return GetCursorPos(&p) && GetAncestor(WindowFromPoint(p),GA_ROOT)==w;
}

#ifdef GEMINI_TEST
bool Studio::snapshot(const wchar_t* filename,int mode,int clip,float time,int magnification,Look look) {
    if(clip<0 || clip>=clipCount || magnification<1 || magnification>3 || !(time>=0&&time<=1))
        return false;
    auto& s=*state;
    if(look!=Look::Count) {
        if(int(look)>=lookCount) return false;
        s.prefs->look=look;
        if(isDragon(look)) s.prefs->dragonLook=look;
    } else if(mode>=5 && mode<10) s.prefs->look=Look(mode-5);
    wchar_t sunny[2]{};
    if(GetEnvironmentVariableW(L"GEMINI_TEST_WHALE_SUNNY",sunny,ARRAYSIZE(sunny))==1)
        s.prefs->sunny=sunny[0]==L'1';
    s.syncLook();
    int w=int(designW)*magnification,h=int(designH)*magnification;
    s.selected=Clip(clip);
    s.phase=time;
    s.inPlay=mode==2;
    s.theme=mode==3?2:0;
    s.showBones=mode==1;
    s.menu=mode==4?LookMenu::Main:mode==12?LookMenu::Other:LookMenu::Closed;
    s.yaw=s.defaultYaw(s.prefs->look);
    if(mode==10 || mode==11)
        return s.exportFrames(filename,mode==11,s.prefs->look,s.sunnyWhalePose(),s.viewYaw(),s.viewPitch());
    if(!s.ensureResources()) return false;
    s.measure(w,h,float(magnification));
    if(s.inPlay) {
        s.probe={s.W*.38f,s.H*.36f};
        s.updatePlay(clockTime());
    }
    s.releaseAllD2D();
    if(!s.ensureDevice()) return false;
    s.prepareResources(true);
    if(s.stageFailed || !s.stageBitmap || s.hasPendingTiles()) return false;
    ID3D11Device* dev=s.renderer->d3dDevice();
    ID3D11DeviceContext* ctx=s.renderer->d3dContext();
    if(!dev || !ctx) return false;

    D3D11_TEXTURE2D_DESC desc{};
    desc.Width=UINT(w); desc.Height=UINT(h);
    desc.MipLevels=1; desc.ArraySize=1;
    desc.SampleDesc.Count=1;
    desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.BindFlags=D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> offscreen,staging;
    if(FAILED(dev->CreateTexture2D(&desc,nullptr,&offscreen))) return false;
    desc.BindFlags=0;
    desc.Usage=D3D11_USAGE_STAGING;
    desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    if(FAILED(dev->CreateTexture2D(&desc,nullptr,&staging))) return false;

    ComPtr<IDXGISurface> surface;
    ComPtr<ID2D1Bitmap1> targetBmp;
    if(FAILED(offscreen.As(&surface))) return false;
    auto props=D::BitmapProperties1(
        D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
        D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED),
        96.f,96.f);
    if(FAILED(s.d2dContext->CreateBitmapFromDxgiSurface(surface.Get(),&props,&targetBmp))) return false;

    s.d2dContext->SetTarget(targetBmp.Get());
    s.d2dContext->SetDpi(s.scale*96.f,s.scale*96.f);
    s.d2dContext->BeginDraw();
    s.draw(s.d2dContext.Get(),s.solidBrush.Get());
    const HRESULT drawHr=s.d2dContext->EndDraw();
    s.d2dContext->SetTarget(nullptr);
    targetBmp.Reset();
    surface.Reset();
    if(FAILED(drawHr)) {
        s.releaseAllD2D();
        return false;
    }

    ctx->CopyResource(staging.Get(),offscreen.Get());
    D3D11_MAPPED_SUBRESOURCE mapped{};
    if(FAILED(ctx->Map(staging.Get(),0,D3D11_MAP_READ,0,&mapped))) {
        s.releaseAllD2D();
        return false;
    }
    std::vector<uint8_t> pixels(size_t(w)*h*4);
    const size_t pitch=size_t(w)*4;
    for(int y=0;y<h;++y)
        std::memcpy(pixels.data()+y*pitch,static_cast<const uint8_t*>(mapped.pData)+y*mapped.RowPitch,pitch);
    ctx->Unmap(staging.Get(),0);
    s.releaseAllD2D();
    s.renderer->releaseStudioTargets();
    return writePng(filename,pixels.data(),w,h);
}
#endif
