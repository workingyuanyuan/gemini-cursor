#pragma once
#include "renderer.h"
#include <d3d11.h>
#include <d2d1_1.h>
#include <wrl/client.h>

class Whale;
class DragonGirl;

// A single D2D device and set of surface wrappers for all flat looks.
class FlatCanvas {
    template<class T> using Ptr=Microsoft::WRL::ComPtr<T>;
    HINSTANCE module;
    Ptr<ID2D1Factory1> factory;
    Ptr<ID2D1Device> drawing;
    Ptr<ID2D1DeviceContext> canvas;
    Ptr<ID2D1StrokeStyle> round;
    struct Slot {
        Ptr<ID3D11RenderTargetView> view;
        Ptr<ID2D1Bitmap1> bitmap;
    };
    std::array<Slot,Renderer::TargetSlotCount> targets{};
    size_t nextSlot=0;
    ID2D1Bitmap1* targetFor(ID3D11RenderTargetView* target);
    std::unique_ptr<Whale> whale;
    std::unique_ptr<DragonGirl> dragon;
public:
    FlatCanvas(HINSTANCE instance,ID3D11Device* device);
    ~FlatCanvas();
    void draw(Look look,ID3D11RenderTargetView* target,const Pose& pose,const Shot& shot,int samples);
    const std::vector<JointPoint>& contacts(Look look) const;
    void releaseTargets();
};
