#include "export.h"
#include <wincodec.h>
#include <wrl/client.h>
#include <algorithm>
#include <vector>
#pragma comment(lib,"ole32.lib")
#pragma comment(lib,"windowscodecs.lib")

bool writePng(const wchar_t* path,const uint8_t* pbgra,int w,int h) {
    using Microsoft::WRL::ComPtr;
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    if (!pbgra || w<1 || h<1 ||
        FAILED(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&factory))) ||
        FAILED(factory->CreateStream(&stream)) ||
        FAILED(stream->InitializeFromFilename(path,GENERIC_WRITE)) ||
        FAILED(factory->CreateEncoder(GUID_ContainerFormatPng,nullptr,&encoder)) ||
        FAILED(encoder->Initialize(stream.Get(),WICBitmapEncoderNoCache)) ||
        FAILED(encoder->CreateNewFrame(&frame,nullptr)) ||
        FAILED(frame->Initialize(nullptr)) ||
        FAILED(frame->SetSize(w,h))) return false;
    WICPixelFormatGUID fmt=GUID_WICPixelFormat32bppBGRA;
    if(FAILED(frame->SetPixelFormat(&fmt)) || !IsEqualGUID(fmt,GUID_WICPixelFormat32bppBGRA)) return false;
    std::vector<uint8_t> pixels(size_t(w)*h*4);
    for(size_t i=0;i<pixels.size();i+=4) {
        const int a=pbgra[i+3];
        pixels[i+3]=static_cast<uint8_t>(a);
        if(a) for(int j=0;j<3;j++) pixels[i+j]=static_cast<uint8_t>(std::min(255,(pbgra[i+j]*255+a/2)/a));
    }
    return SUCCEEDED(frame->WritePixels(h,w*4,static_cast<UINT>(pixels.size()),pixels.data())) &&
           SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit());
}
