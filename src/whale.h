#pragma once
#include "renderer.h"
#include <d3d11.h>
#include <d2d1_1.h>
#include <wrl/client.h>
#include <memory>

// The 2D layers share the D3D supersampling and output path with the figurines.
class Whale {
    using Bitmap = Microsoft::WRL::ComPtr<ID2D1Bitmap>;
    Microsoft::WRL::ComPtr<ID2D1DeviceContext> canvas;
    Microsoft::WRL::ComPtr<ID2D1Factory1> factory;
    Microsoft::WRL::ComPtr<ID2D1Device> drawing;
    Microsoft::WRL::ComPtr<ID2D1BitmapBrush> illustration,repose;
    Microsoft::WRL::ComPtr<ID2D1LinearGradientBrush> locks;
    Microsoft::WRL::ComPtr<ID2D1StrokeStyle> round;
    Bitmap front, rest, turn;
    struct Cache;
    std::unique_ptr<Cache> cache;
public:
    Whale(HINSTANCE module,ID3D11Device* device);
    ~Whale();
    void draw(ID3D11RenderTargetView* target,const Pose& pose,const Shot& shot,int samples);
    const std::vector<JointPoint>& contacts() const;
    void releaseTargets();
};
