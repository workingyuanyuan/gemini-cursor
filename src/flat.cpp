#include "flat.h"
#include "whale.h"
#include "dragon.h"
#include <stdexcept>

namespace {
namespace D=D2D1;
using Microsoft::WRL::ComPtr;
void check(HRESULT result,const char* stage) {
    if(FAILED(result)) throw std::runtime_error(stage);
}
}

FlatCanvas::FlatCanvas(HINSTANCE instance,ID3D11Device* device) : module(instance) {
    ComPtr<IDXGIDevice> dxgi;
    check(device->QueryInterface(IID_PPV_ARGS(&dxgi)),"Flat DXGI");
    check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()),"Flat factory");
    check(factory->CreateDevice(dxgi.Get(),&drawing),"Flat Direct2D");
    check(drawing->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&canvas),"Flat canvas");
    auto stroke=D::StrokeStyleProperties();
    stroke.startCap=stroke.endCap=D2D1_CAP_STYLE_ROUND;
    stroke.lineJoin=D2D1_LINE_JOIN_ROUND;
    check(factory->CreateStrokeStyle(stroke,nullptr,0,round.GetAddressOf()),"Flat stroke");
}

FlatCanvas::~FlatCanvas()=default;

const std::vector<JointPoint>& FlatCanvas::contacts(Look look) const {
    static const std::vector<JointPoint> empty;
    if(look==Look::DragonGirl) return dragon ? dragon->contacts() : empty;
    return whale ? whale->contacts() : empty;
}

ID2D1Bitmap1* FlatCanvas::targetFor(ID3D11RenderTargetView* target) {
    for(auto& slot:targets) {
        if(slot.view.Get()==target) return slot.bitmap.Get();
    }
    ComPtr<ID3D11Resource> pixels;
    target->GetResource(&pixels);
    ComPtr<IDXGISurface> surface;
    check(pixels.As(&surface),"Flat surface");
    auto props=D::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                  D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> output;
    check(canvas->CreateBitmapFromDxgiSurface(surface.Get(),&props,&output),"Flat target");
    auto& slot=targets[nextSlot];
    nextSlot=(nextSlot+1)%targets.size();
    slot.view=target;
    slot.bitmap=output;
    return slot.bitmap.Get();
}

void FlatCanvas::releaseTargets() {
    for(auto& slot:targets) {
        slot.bitmap.Reset();
        slot.view.Reset();
    }
    nextSlot=0;
}

void FlatCanvas::draw(Look look,ID3D11RenderTargetView* target,const Pose& pose,const Shot& shot,int samples) {
    auto* output=targetFor(target);
    canvas->SetTarget(output);
    canvas->BeginDraw();
    canvas->SetTransform(D::Matrix3x2F::Identity());
    canvas->Clear(D::ColorF(0,0.f));
    canvas->PushAxisAlignedClip(D::RectF(0,0,float(shot.width*samples),float(shot.height*samples)),
                                D2D1_ANTIALIAS_MODE_ALIASED);
    try {
        if(look==Look::DragonGirl) {
            if(!dragon) dragon=std::make_unique<DragonGirl>(factory.Get(),canvas.Get(),round.Get());
            dragon->draw(pose,shot,samples);
        } else {
            if(!whale) whale=std::make_unique<Whale>(module,factory.Get(),canvas.Get(),round.Get());
            whale->draw(pose,shot,samples);
        }
    } catch(...) {
        canvas->PopAxisAlignedClip();
        canvas->EndDraw();
        canvas->SetTarget(nullptr);
        releaseTargets();
        throw;
    }
    canvas->PopAxisAlignedClip();
    auto result=canvas->EndDraw();
    canvas->SetTarget(nullptr);
    if(FAILED(result)) releaseTargets();
    check(result,"Flat draw");
}
