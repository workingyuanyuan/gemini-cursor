#include "drawing.h"
#include <cstdint>
#include <algorithm>

namespace art {
namespace {
bool buildPolygon(ID2D1Factory* factory,std::initializer_list<Point> points,ComPtr<ID2D1PathGeometry>& out) {
    ComPtr<ID2D1GeometrySink> sink;
    if(!points.size() || FAILED(factory->CreatePathGeometry(&out)) || FAILED(out->Open(&sink))) return false;
    sink->BeginFigure(*points.begin(),D2D1_FIGURE_BEGIN_FILLED);
    sink->AddLines(points.begin()+1,static_cast<UINT32>(points.size()-1));
    sink->EndFigure(D2D1_FIGURE_END_CLOSED);
    return SUCCEEDED(sink->Close());
}
}

bool Typeface::start() {
    if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,shapes.GetAddressOf())) ||
        FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED,__uuidof(IDWriteFactory),
                                  reinterpret_cast<IUnknown**>(fonts.GetAddressOf())))) return false;
    D2D1_STROKE_STYLE_PROPERTIES p=D::StrokeStyleProperties();
    p.startCap=p.endCap=D2D1_CAP_STYLE_ROUND;
    p.lineJoin=D2D1_LINE_JOIN_ROUND;
    if(FAILED(shapes->CreateStrokeStyle(p,nullptr,0,&smooth))) return false;

    constexpr float sw=.27f;
    if(!buildPolygon(shapes.Get(),{{0,-1.14f},{sw,-sw},{1,0},{sw,sw},{0,1.14f},
                                   {-sw,sw},{-1,0},{-sw,-sw}},starUnit)) return false;
    const Point c{0,0},n{0,-1.1f},e{1,0},s{0,1.1f},w{-1,0};
    const Point ne{.28f,-.28f},nw{-.28f,-.28f},se{.28f,.28f},swp{-.28f,.28f};
    const std::initializer_list<Point> facets[8]={
        {c,n,ne},{c,ne,e},{c,e,se},{c,se,s},
        {c,s,swp},{c,swp,w},{c,w,nw},{c,nw,n}
    };
    for(int i=0;i<8;++i) {
        if(!buildPolygon(shapes.Get(),facets[i],prismFacets[i])) return false;
    }
    return true;
}
IDWriteTextFormat* Typeface::style(float size,int weight,bool center,bool latin) {
    const int key=int(std::round(size*10))*10000+weight*4+center*2+latin;
    auto& f=styles[key];
    if(!f) {
        if(FAILED(fonts->CreateTextFormat(latin?L"Segoe UI":L"Microsoft JhengHei UI",nullptr,
               DWRITE_FONT_WEIGHT(weight),DWRITE_FONT_STYLE_NORMAL,DWRITE_FONT_STRETCH_NORMAL,
               size,L"zh-TW",&f))) return nullptr;
        f->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        f->SetTextAlignment(center?DWRITE_TEXT_ALIGNMENT_CENTER:DWRITE_TEXT_ALIGNMENT_LEADING);
        f->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    return f.Get();
}
Canvas::Canvas(Typeface& f,ID2D1RenderTarget* target,ID2D1SolidColorBrush* sharedBrush)
    : resources(f),brush(sharedBrush),rt(target) {
    if(!brush && rt) {
        rt->CreateSolidColorBrush(color(0),&ownedBrush);
        brush=ownedBrush.Get();
    }
}
ID2D1Brush* Canvas::pen(Color c) { if(brush) brush->SetColor(c); return brush; }
void Canvas::rect(Rect r,Color c,float radius) {
    if(radius>0) rt->FillRoundedRectangle(D::RoundedRect(r,radius,radius),pen(c));
    else rt->FillRectangle(r,pen(c));
}
void Canvas::border(Rect r,float radius,Color c,float w) {
    rt->DrawRoundedRectangle(D::RoundedRect(r,radius,radius),pen(c),w);
}
void Canvas::dot(float x,float y,float rx,Color c,float ry) {
    rt->FillEllipse(D::Ellipse({x,y},rx,ry?ry:rx),pen(c));
}
void Canvas::ring(float x,float y,float rx,float ry,Color c,float w,float angle) {
    D::Matrix3x2F old;
    if(angle!=0) {
        rt->GetTransform(&old);
        rt->SetTransform(D::Matrix3x2F::Rotation(angle,{x,y})*old);
    }
    rt->DrawEllipse(D::Ellipse({x,y},rx,ry),pen(c),w);
    if(angle!=0) rt->SetTransform(old);
}
void Canvas::line(float x,float y,float x2,float y2, Color c,float w) {
    rt->DrawLine({x,y},{x2,y2},pen(c),w,resources.smooth.Get());
}
void Canvas::path(std::initializer_list<Point> points,Color c,bool filled,float w) {
    ComPtr<ID2D1PathGeometry> shape;
    ComPtr<ID2D1GeometrySink> sink;
    if(!points.size() || FAILED(resources.shapes->CreatePathGeometry(&shape)) || FAILED(shape->Open(&sink))) return;
    sink->BeginFigure(*points.begin(),filled?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
    sink->AddLines(points.begin()+1,static_cast<UINT32>(points.size()-1));
    sink->EndFigure(filled?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
    if(FAILED(sink->Close())) return;
    if(filled) rt->FillGeometry(shape.Get(),pen(c));
    else rt->DrawGeometry(shape.Get(),pen(c),w,resources.smooth.Get());
}
void Canvas::text(const std::wstring& s,Rect r,float size,Color c,int weight,bool center,bool latin) {
    auto* f=resources.style(size,weight,center,latin);
    if(f) rt->DrawTextW(s.c_str(),UINT32(s.size()),f,r,pen(c),D2D1_DRAW_TEXT_OPTIONS_CLIP);
}
void Canvas::wash(Rect r,Color top,Color bottom,float radius) {
    D2D1_GRADIENT_STOP stops[]={{0,top},{1,bottom}};
    ComPtr<ID2D1GradientStopCollection> coll;
    ComPtr<ID2D1LinearGradientBrush> grad;
    if(SUCCEEDED(rt->CreateGradientStopCollection(stops,2,&coll)) &&
       SUCCEEDED(rt->CreateLinearGradientBrush(D::LinearGradientBrushProperties({r.left,r.top},{r.right,r.bottom}),coll.Get(),&grad)))
        rt->FillRoundedRectangle(D::RoundedRect(r,radius,radius),grad.Get());
}
void Canvas::halo(float x,float y,float rx,float ry,Color middle) {
    auto fade=middle;
    fade.a=0;
    D2D1_GRADIENT_STOP stops[]={{0,middle},{1,fade}};
    ComPtr<ID2D1GradientStopCollection> coll;
    ComPtr<ID2D1RadialGradientBrush> grad;
    if(SUCCEEDED(rt->CreateGradientStopCollection(stops,2,&coll)) &&
       SUCCEEDED(rt->CreateRadialGradientBrush(D::RadialGradientBrushProperties({x,y},{0,0},rx,ry),coll.Get(),&grad)))
        rt->FillEllipse(D::Ellipse({x,y},rx,ry),grad.Get());
}
void Canvas::star(float x,float y,float size,Color c) {
    if(!resources.starUnit) return;
    D::Matrix3x2F old;
    rt->GetTransform(&old);
    rt->SetTransform(D::Matrix3x2F::Scale(size,size)*D::Matrix3x2F::Translation(x,y)*old);
    rt->FillGeometry(resources.starUnit.Get(),pen(c));
    rt->SetTransform(old);
}
void Canvas::prism(float x,float y,float r) {
    star(x,y,r*1.09f,color(0x5542ba));
    static constexpr unsigned facetColors[8]={
        0xc6a6ff,0xf194ec,0x9a64fb,0x6064fc,
        0x5299fc,0x4ad9ef,0x7daeff,0xa392ff
    };
    D::Matrix3x2F old;
    rt->GetTransform(&old);
    rt->SetTransform(D::Matrix3x2F::Scale(r,r)*D::Matrix3x2F::Translation(x,y)*old);
    for(int i=0;i<8;++i) {
        if(resources.prismFacets[i])
            rt->FillGeometry(resources.prismFacets[i].Get(),pen(color(facetColors[i])));
    }
    rt->SetTransform(old);
    star(x,y,r*.46f,color(0xffffff,.92f));
}
void Canvas::image(ID2D1Bitmap* b,Rect r,float opacity,const Rect* src) {
    if(b) rt->DrawBitmap(b,r,opacity,D2D1_BITMAP_INTERPOLATION_MODE_LINEAR,src);
}
ComPtr<ID2D1Bitmap> Canvas::bitmap(const uint8_t* px,int w,int h) {
    ComPtr<ID2D1Bitmap> b;
    if(!px) return b;
    auto props=D::BitmapProperties(D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    rt->CreateBitmap(D::SizeU(w,h),px,w*4,props,&b);
    return b;
}
}
