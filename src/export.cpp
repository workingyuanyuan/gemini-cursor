#include "export.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <vector>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"windowscodecs.lib")

namespace {
const std::array<std::array<uint8_t,256>,256>& unpremulLut() {
    static const auto lut=[] {
        std::array<std::array<uint8_t,256>,256> table{};
        for(int a=1;a<256;++a)
            for(int v=0;v<256;++v)
                table[a][v]=static_cast<uint8_t>(std::min(255,(v*255+a/2)/a));
        return table;
    }();
    return lut;
}
}

using Microsoft::WRL::ComPtr;

struct PngWriter::Impl {
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    std::vector<uint8_t> row;
    int width=0, remaining=0;
};

PngWriter::PngWriter(): impl(std::make_unique<Impl>()) {}
PngWriter::~PngWriter()=default;

bool PngWriter::open(const wchar_t* path,int w,int h) {
    auto& s=*impl;
    s=Impl{};
    ComPtr<IPropertyBag2> props;
    if (!path || w<1 || h<1 ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&s.factory))) ||
        FAILED(s.factory->CreateStream(&s.stream)) ||
        FAILED(s.stream->InitializeFromFilename(path,GENERIC_WRITE)) ||
        FAILED(s.factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&s.encoder)) ||
        FAILED(s.encoder->Initialize(s.stream.Get(),WICBitmapEncoderNoCache)) ||
        FAILED(s.encoder->CreateNewFrame(&s.frame,&props))) return false;
    if(props) {
        PROPBAG2 option{};
        option.pstrName=const_cast<LPOLESTR>(L"FilterOption");
        VARIANT value{};
        value.vt=VT_UI1;
        value.bVal=WICPngFilterNone;
        props->Write(1,&option,&value);
    }
    WICPixelFormatGUID fmt=GUID_WICPixelFormat32bppBGRA;
    if(FAILED(s.frame->Initialize(props.Get())) ||
       FAILED(s.frame->SetSize(static_cast<UINT>(w),static_cast<UINT>(h))) ||
       FAILED(s.frame->SetPixelFormat(&fmt)) ||
       !IsEqualGUID(fmt,GUID_WICPixelFormat32bppBGRA)) return false;
    s.row.resize(size_t(w)*4);
    s.width=w;
    s.remaining=h;
    return true;
}

bool PngWriter::writeRows(const uint8_t* pbgra,int rows,int stride) {
    auto& s=*impl;
    if(!s.frame || !pbgra || rows<0 || rows>s.remaining) return false;
    const size_t rowBytes=size_t(s.width)*4;
    const size_t pitch=stride>0 ? size_t(stride) : rowBytes;
    if(pitch<rowBytes) return false;
    const auto& lut=unpremulLut();
    for(int y=0;y<rows;++y) {
        const uint8_t* src=pbgra+size_t(y)*pitch;
        uint8_t* dst=s.row.data();
        for(int x=0;x<s.width;++x,src+=4,dst+=4) {
            const uint8_t a=src[3];
            if(a==0) {
                dst[0]=dst[1]=dst[2]=dst[3]=0;
            } else if(a==255) {
                dst[0]=src[0]; dst[1]=src[1]; dst[2]=src[2]; dst[3]=255;
            } else {
                const auto& table=lut[a];
                dst[0]=table[src[0]];
                dst[1]=table[src[1]];
                dst[2]=table[src[2]];
                dst[3]=a;
            }
        }
        if(FAILED(s.frame->WritePixels(1,static_cast<UINT>(rowBytes),
                                       static_cast<UINT>(rowBytes),s.row.data()))) return false;
    }
    s.remaining-=rows;
    return true;
}

bool PngWriter::finish() {
    auto& s=*impl;
    return s.frame && s.remaining==0 &&
           SUCCEEDED(s.frame->Commit()) && SUCCEEDED(s.encoder->Commit());
}

bool writePng(const wchar_t* path,const uint8_t* pbgra,int w,int h,int stride) {
    if(!pbgra) return false;
    PngWriter writer;
    return writer.open(path,w,h) && writer.writeRows(pbgra,h,stride) && writer.finish();
}
