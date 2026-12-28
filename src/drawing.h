#pragma once
#include <cstdint>
#include <d2d1_1.h>
#include <dwrite.h>
#include <wrl/client.h>
#include <cmath>
#include <vector>
#include <string>
#include <map>
#include <initializer_list>

#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"dwrite.lib")

namespace art {
using Microsoft::WRL::ComPtr;
using Point=D2D1_POINT_2F;
using Color=D2D1_COLOR_F;
using Rect=D2D1_RECT_F;
namespace D=D2D1;
inline Color color(unsigned rgb,float alpha=1) { return D::ColorF(rgb,alpha); }
inline Rect box(float x,float y,float w,float h) { return {x,y,x+w,y+h}; }
inline bool contains(Rect r, float x,float y) { return x>=r.left && x<r.right && y>=r.top && y<r.bottom; }
inline float midX(Rect r) { return (r.left+r.right)*.5f; }
inline float midY(Rect r) { return (r.top+r.bottom)*.5f; }
inline Rect inset(Rect r,float v) { return {r.left+v,r.top+v,r.right-v,r.bottom-v}; }

struct Typeface {
    ComPtr<ID2D1Factory1> shapes;
    ComPtr<IDWriteFactory> fonts;
    ComPtr<ID2D1StrokeStyle> smooth;
    ComPtr<ID2D1PathGeometry> starUnit;
    ComPtr<ID2D1PathGeometry> prismFacets[8];
    std::map<int,ComPtr<IDWriteTextFormat>> styles;
    bool start();
    IDWriteTextFormat* style(float size, int weight, bool center,bool latin);
};

class Canvas {
    Typeface& resources;
    ComPtr<ID2D1SolidColorBrush> ownedBrush;
    ID2D1SolidColorBrush* brush=nullptr;
    ID2D1Brush* pen(Color c);
public:
    ID2D1RenderTarget* rt;
    Canvas(Typeface& f, ID2D1RenderTarget* target, ID2D1SolidColorBrush* sharedBrush=nullptr);
    void rect(Rect r,Color c,float radius=0);
    void border(Rect r,float radius,Color c,float w=1);
    void dot(float x,float y,float rx,Color c,float ry=0);
    void ring(float x,float y,float rx,float ry,Color c,float w=1.f,float angle=0);
    void line(float x,float y,float x2,float y2, Color c,float w=1.5f);
    void path(std::initializer_list<Point> p, Color c,bool filled=true,float w=1.7f);
    void text(const std::wstring& str,Rect r,float size,Color c,int weight=400,bool center=false,bool latin=false);
    void wash(Rect r,Color top,Color bottom,float radius=0);
    void halo(float x,float y,float rx,float ry,Color middle);
    void star(float x,float y,float size,Color c);
    void prism(float x,float y,float size);
    void image(ID2D1Bitmap* b,Rect r,float opacity=1,const Rect* src=nullptr);
    ComPtr<ID2D1Bitmap> bitmap(const uint8_t* px,int w,int h);
};
}
