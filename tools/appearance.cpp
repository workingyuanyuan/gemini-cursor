// Write one RGBA8 swatch per vertex per look. This is an optional build tool,
// separate from the desktop runtime, invoked from the build directory.
#include <d3d11.h>
#include <wrl/client.h>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <vector>
#include "motion.h"
#include "appearance_shader.h"
#pragma comment(lib,"d3d11")
using Microsoft::WRL::ComPtr;

namespace {
void require(bool ok,const char* what) {
    if(!ok) throw std::runtime_error(what);
}
void generate() {
    std::ifstream input("gemini.bin",std::ios::binary);
    uint32_t header[5]{};
    input.read(reinterpret_cast<char*>(header),sizeof(header));
    const UINT count=header[1],bytes=count*40,words=count*humanLookCount;
    require(input.good() && !memcmp(header,"GMC2",4) && count>0 && count<=1000000,"Model header");
    std::vector<char> data(bytes);
    require(bool(input.read(data.data(),bytes)),"Model vertices");

    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    auto open=[&](D3D_DRIVER_TYPE driver) {
        const D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
        return SUCCEEDED(D3D11CreateDevice(nullptr,driver,nullptr,0,&level,1,D3D11_SDK_VERSION,
            device.ReleaseAndGetAddressOf(),nullptr,context.ReleaseAndGetAddressOf()));
    };
    require(open(D3D_DRIVER_TYPE_HARDWARE)||open(D3D_DRIVER_TYPE_WARP),"Direct3D 11");
    ComPtr<ID3D11ComputeShader> shader;
    require(SUCCEEDED(device->CreateComputeShader(g_bake,sizeof(g_bake),nullptr,&shader)),"Material shader");
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth=bytes;
    desc.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS;
    desc.BindFlags=D3D11_BIND_SHADER_RESOURCE;
    D3D11_SUBRESOURCE_DATA contents{data.data(),0,0};
    ComPtr<ID3D11Buffer> src,output,staging;
    require(SUCCEEDED(device->CreateBuffer(&desc,&contents,&src)),"Upload");
    D3D11_SHADER_RESOURCE_VIEW_DESC read{};
    read.Format=DXGI_FORMAT_R32_TYPELESS;
    read.ViewDimension=D3D11_SRV_DIMENSION_BUFFEREX;
    read.BufferEx.NumElements=bytes/4;
    read.BufferEx.Flags=D3D11_BUFFEREX_SRV_FLAG_RAW;
    ComPtr<ID3D11ShaderResourceView> srv;
    require(SUCCEEDED(device->CreateShaderResourceView(src.Get(),&read,&srv)),"Vertex view");
    desc={};desc.ByteWidth=words*4;desc.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
    require(SUCCEEDED(device->CreateBuffer(&desc,nullptr,&output)),"Output");
    D3D11_UNORDERED_ACCESS_VIEW_DESC write{};
    write.Format=DXGI_FORMAT_R32_UINT;
    write.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;
    write.Buffer.NumElements=words;
    ComPtr<ID3D11UnorderedAccessView> uav;
    require(SUCCEEDED(device->CreateUnorderedAccessView(output.Get(),&write,&uav)),"Colour view");
    desc.BindFlags=0;desc.Usage=D3D11_USAGE_STAGING;desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    require(SUCCEEDED(device->CreateBuffer(&desc,nullptr,&staging)),"Readback");
    context->CSSetShader(shader.Get(),nullptr,0);
    context->CSSetShaderResources(2,1,srv.GetAddressOf());
    context->CSSetUnorderedAccessViews(0,1,uav.GetAddressOf(),nullptr);
    context->Dispatch((count+63)/64,humanLookCount,1);
    context->ClearState();
    context->CopyResource(staging.Get(),output.Get());
    D3D11_MAPPED_SUBRESOURCE m{};
    require(SUCCEEDED(context->Map(staging.Get(),0,D3D11_MAP_READ,0,&m)),"Read colours");
    std::ofstream file("looks.rgba",std::ios::binary);
    file.write(static_cast<const char*>(m.pData),desc.ByteWidth);
    context->Unmap(staging.Get(),0);
    file.close();
    require(file.good(),"Save colours");
    printf("%u style palettes x %u vertices\n",unsigned(humanLookCount),count);
}
}

int main() {
    try { generate(); }
    catch(const std::exception& e) { fprintf(stderr,"%s\n",e.what());return 1; }
}
