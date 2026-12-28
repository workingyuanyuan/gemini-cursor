#include "renderer.h"
#include "export.h"
#include "resource.h"
#include "flat.h"
#include <d3d11.h>
#include <dxgi1_3.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <limits>
#include <stdexcept>
#include <utility>

#pragma comment(lib,"d3d11.lib")
#pragma comment(lib,"dxgi.lib")

using namespace DirectX;
using Microsoft::WRL::ComPtr;

namespace {
constexpr int jointLimit=64;
struct Blob {
    const uint8_t* ptr;
    size_t length;
    Blob(HINSTANCE module, int id) {
        auto resource=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
        if (!resource) throw std::runtime_error("Missing embedded resource");
        ptr=static_cast<const uint8_t*>(LockResource(LoadResource(module,resource)));
        length=SizeofResource(module,resource);
        if (!ptr || !length) throw std::runtime_error("Empty resource");
    }
    const uint8_t* take(size_t bytes) {
        if(bytes>length) throw std::runtime_error("Truncated character resource");
        const auto data=ptr;
        ptr+=bytes;
        length-=bytes;
        return data;
    }
    template<typename T> T read() {
        T v;
        std::memcpy(&v,take(sizeof(v)),sizeof(v));
        return v;
    }
};

struct DiskVertex {
    float pos[3], normal[3];
    uint8_t rgba[4], joints[4], skin[4], shade[4];
};
struct Joint { int parent; XMFLOAT3 bind; char name[32]; };
struct Sample { XMFLOAT3 delta; XMFLOAT4 rotation; XMFLOAT3 scale; };
static_assert(sizeof(DiskVertex)==40 && sizeof(Sample)==40 && sizeof(Joint)==48);

struct BoneBox {
    XMFLOAT3 low{std::numeric_limits<float>::max(),std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};
    XMFLOAT3 high{-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max(),-std::numeric_limits<float>::max()};
    bool valid=false;
    void include(const float p[3]) {
        low.x=std::min(low.x,p[0]); low.y=std::min(low.y,p[1]); low.z=std::min(low.z,p[2]);
        high.x=std::max(high.x,p[0]); high.y=std::max(high.y,p[1]); high.z=std::max(high.z,p[2]);
        valid=true;
    }
};

struct Track {
    unsigned frames;
    const Sample* data;
    Sample eval(int n, int bone, float phase) const {
        const auto index=std::clamp(phase,0.f,1.f)*(frames-1);
        const auto first=static_cast<unsigned>(index);
        const auto& a=data[first*n+bone];
        const auto& b=data[std::min(first+1,frames-1)*n+bone];
        return blend(a,b,index-first);
    }
    static Sample blend(const Sample& a,const Sample& b,float k) {
        Sample output;
        XMStoreFloat3(&output.delta,XMVectorLerp(XMLoadFloat3(&a.delta),XMLoadFloat3(&b.delta),k));
        XMStoreFloat3(&output.scale,XMVectorLerp(XMLoadFloat3(&a.scale),XMLoadFloat3(&b.scale),k));
        XMStoreFloat4(&output.rotation,XMQuaternionSlerp(XMLoadFloat4(&a.rotation),XMLoadFloat4(&b.rotation),k));
        return output;
    }
};

struct Frame {
    XMFLOAT3X4 transforms[jointLimit];
    XMFLOAT4 size,playback,feature,options,invDims;
};
static_assert(sizeof(Frame)==jointLimit*48+5*16);

void check(HRESULT hr,const char* stage) {
    if(FAILED(hr)) {
        char message[160];
        sprintf_s(message,"%s (0x%08lX)",stage,static_cast<unsigned long>(hr));
        throw std::runtime_error(message);
    }
}

void clearOutside(uint8_t* dst,size_t pitch,RECT prev,RECT curr) {
    if(prev.left>=prev.right || prev.top>=prev.bottom) return;
    const bool hasCurr=curr.left<curr.right && curr.top<curr.bottom;
    for(LONG y=prev.top;y<prev.bottom;++y) {
        uint8_t* row=dst+size_t(y)*pitch;
        if(!hasCurr || y<curr.top || y>=curr.bottom) {
            std::memset(row+size_t(prev.left)*4,0,size_t(prev.right-prev.left)*4);
        } else {
            if(prev.left<curr.left) {
                const LONG x1=std::min(prev.right,curr.left);
                std::memset(row+size_t(prev.left)*4,0,size_t(x1-prev.left)*4);
            }
            if(prev.right>curr.right) {
                const LONG x0=std::max(prev.left,curr.right);
                std::memset(row+size_t(x0)*4,0,size_t(prev.right-x0)*4);
            }
        }
    }
}

int bucket128(int value) {
    return std::min(4096, ((value + 127) / 128) * 128);
}

struct Target {
    int capW=0,capH=0;
    int aaCapW=0,aaCapH=0;
    int stagingW=0,stagingH=0;
    ComPtr<ID3D11RenderTargetView> albedo, output;
    ComPtr<ID3D11ShaderResourceView> pigment,depthRead;
    ComPtr<ID3D11DepthStencilView> depth;
    ComPtr<ID3D11Texture2D> result,staging;
    std::vector<uint8_t> bytes;
    int bytesW=0,bytesH=0; // layout of bytes
    RECT dirty{};
    static bool outgrown(int haveW,int haveH,int w,int h,bool exact) {
        return exact ? (haveW!=w || haveH!=h) : (haveW<w || haveH<h);
    }
    bool replacesAa(int w,int h,bool exact) const { return outgrown(aaCapW,aaCapH,w,h,exact); }
    void ensureGpu(ID3D11Device* d,int reqW,int reqH,int reqAaW,int reqAaH,bool exact) {
        auto texture=[&](int width,int height,DXGI_FORMAT format,UINT bind) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width=UINT(width); desc.Height=UINT(height);
            desc.MipLevels=1; desc.ArraySize=1;
            desc.SampleDesc.Count=1; desc.Format=format; desc.BindFlags=bind;
            ComPtr<ID3D11Texture2D> out;
            check(d->CreateTexture2D(&desc,nullptr,&out),"Create target texture");
            return out;
        };
        // Zero each capacity while its textures are missing, so a failed
        // allocation is retried instead of leaving null views behind.
        if(replacesAa(reqAaW,reqAaH,exact)) {
            const int nw=exact ? reqAaW : std::max(aaCapW,reqAaW);
            const int nh=exact ? reqAaH : std::max(aaCapH,reqAaH);
            aaCapW=aaCapH=0;
            albedo.Reset(); pigment.Reset(); depth.Reset(); depthRead.Reset();
            auto color=texture(nw,nh,DXGI_FORMAT_B8G8R8A8_UNORM,
                               D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
            check(d->CreateRenderTargetView(color.Get(),nullptr,&albedo),"Pigment target");
            check(d->CreateShaderResourceView(color.Get(),nullptr,&pigment),"Pigment texture");
            auto z=texture(nw,nh,DXGI_FORMAT_R32_TYPELESS,
                           D3D11_BIND_DEPTH_STENCIL|D3D11_BIND_SHADER_RESOURCE);
            D3D11_DEPTH_STENCIL_VIEW_DESC vd{};
            vd.Format=DXGI_FORMAT_D32_FLOAT; vd.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2D;
            check(d->CreateDepthStencilView(z.Get(),&vd,&depth),"Depth target");
            D3D11_SHADER_RESOURCE_VIEW_DESC sd{};
            sd.Format=DXGI_FORMAT_R32_FLOAT; sd.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2D; sd.Texture2D.MipLevels=1;
            check(d->CreateShaderResourceView(z.Get(),&sd,&depthRead),"Depth texture");
            aaCapW=nw; aaCapH=nh;
        }
        if(outgrown(capW,capH,reqW,reqH,exact)) {
            const int nw=exact ? reqW : std::max(capW,reqW);
            const int nh=exact ? reqH : std::max(capH,reqH);
            capW=capH=0;
            output.Reset(); result.Reset();
            result=texture(nw,nh,DXGI_FORMAT_B8G8R8A8_UNORM,
                           D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
            check(d->CreateRenderTargetView(result.Get(),nullptr,&output),"Output target");
            capW=nw; capH=nh;
        }
    }
    void ensureStaging(ID3D11Device* d,int reqW,int reqH,bool exact) {
        if(outgrown(stagingW,stagingH,reqW,reqH,exact)) {
            const int nw=exact ? reqW : std::max(stagingW,reqW);
            const int nh=exact ? reqH : std::max(stagingH,reqH);
            stagingW=stagingH=0;
            staging.Reset();
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width=UINT(nw); desc.Height=UINT(nh);
            desc.MipLevels=1; desc.ArraySize=1;
            desc.SampleDesc.Count=1; desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.Usage=D3D11_USAGE_STAGING; desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            check(d->CreateTexture2D(&desc,nullptr,&staging),"Create staging texture");
            stagingW=nw; stagingH=nh;
        }
    }
};
}

struct Renderer::Impl {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> skin,skinCat,canvas;
    ComPtr<ID3D11PixelShader> paint,paintCat,inkHuman,inkCat,inkWhale;
    ComPtr<ID3D11InputLayout> layout,layoutCat;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11RasterizerState> raster,rasterScissor;
    ComPtr<ID3D11SamplerState> depthSampler;
    Target targets[Renderer::TargetSlotCount]; // 0: desktop, 1: stage, 2: previews, 3: export
    struct Model {
        ComPtr<ID3D11Buffer> vertices,indices;
        int count=0, numIndices=0;
        Joint bones[jointLimit]{};
        BoneBox boxes[jointLimit]{};
        Track tracks[clipCount]{};
        std::vector<JointPoint> projected;
    } human,cat,dragon;
    HINSTANCE resources=nullptr;
    std::unique_ptr<FlatCanvas> flat;
    Model& current() { return look==Look::Dragon ? dragon : look==Look::Cat ? cat : human; }
    std::wstring message;
    bool warp=false, ready=false;
    Look look=Look::Mist;
    Look contactLook=Look::Count;

    void createBuffer(UINT bytes,UINT bind,const void* data,ID3D11Buffer** b) {
        D3D11_BUFFER_DESC desc{};
        desc.ByteWidth=bytes; desc.BindFlags=bind; desc.Usage=data?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;
        D3D11_SUBRESOURCE_DATA d{data,0,0};
        check(device->CreateBuffer(&desc,data?&d:nullptr,b),"Create geometry buffer");
    }

    Model& ensureModel() {
        Model& asset=current();
        if(asset.vertices) return asset;
        Model loaded;
        Blob model(resources,look==Look::Dragon ? ID_DRAGON : look==Look::Cat ? ID_CAT : ID_MODEL);
        if(std::memcmp(model.take(4),"GMC2",4)!=0) throw std::runtime_error("Wrong model version");
        const auto vertexCount=model.read<unsigned>();
        loaded.numIndices=model.read<int>(); loaded.count=model.read<int>();
        if(model.read<int>()!=clipCount || loaded.count>jointLimit || loaded.count<=0)
            throw std::runtime_error("Rig mismatch");
        const uint8_t* vbytes=model.take(size_t(vertexCount)*sizeof(DiskVertex));
        createBuffer(vertexCount*sizeof(DiskVertex),D3D11_BIND_VERTEX_BUFFER,vbytes,&loaded.vertices);
        for(unsigned i=0;i<vertexCount;++i) {
            DiskVertex v;
            std::memcpy(&v,vbytes+size_t(i)*sizeof(DiskVertex),sizeof(DiskVertex));
            for(int k=0;k<4;++k)
                if(v.skin[k]>0 && v.joints[k]<loaded.count) loaded.boxes[v.joints[k]].include(v.pos);
        }
        createBuffer(loaded.numIndices*4,D3D11_BIND_INDEX_BUFFER,model.take(size_t(loaded.numIndices)*4),&loaded.indices);
        for(int i=0;i<loaded.count;i++) {
            loaded.bones[i]=model.read<Joint>();
            if(loaded.bones[i].parent>=i) throw std::runtime_error("Invalid joint order");
            loaded.projected.push_back({loaded.bones[i].parent,0,0,0,loaded.bones[i].name});
        }
        for(int i=0;i<clipCount;i++) {
            unsigned frames=model.read<unsigned>();
            if(frames<2 || fabsf(model.read<float>()-clips[i].seconds)>.001f)
                throw std::runtime_error("Animation length mismatch");
            loaded.tracks[i]={frames,reinterpret_cast<const Sample*>(model.take(size_t(loaded.count)*frames*sizeof(Sample)))};
        }
        asset=std::move(loaded);
        return asset;
    }

    void create(HINSTANCE module,bool forceSoftware) {
        resources=module;
        const UINT flags=D3D11_CREATE_DEVICE_BGRA_SUPPORT;
        D3D_FEATURE_LEVEL required=D3D_FEATURE_LEVEL_11_0;
        auto createDevice=[&](D3D_DRIVER_TYPE type) {
            return D3D11CreateDevice(nullptr,type,nullptr,flags,&required,1,D3D11_SDK_VERSION,
                                     device.ReleaseAndGetAddressOf(),nullptr,ctx.ReleaseAndGetAddressOf());
        };
        warp=forceSoftware || FAILED(createDevice(D3D_DRIVER_TYPE_HARDWARE));
        if (warp) check(createDevice(D3D_DRIVER_TYPE_WARP),"Direct3D 11");
        Blob vs(module,ID_VERTEX),vsCat(module,ID_VERTEX_CAT),quad(module,ID_CANVAS);
        Blob ps(module,ID_PIGMENT),psCat(module,ID_PIGMENT_CAT);
        Blob postHuman(module,ID_FINISH_HUMAN),postCat(module,ID_FINISH_CAT),postWhale(module,ID_FINISH_WHALE);
        check(device->CreateVertexShader(vs.ptr,vs.length,nullptr,&skin),"Skin vertex shader");
        check(device->CreateVertexShader(vsCat.ptr,vsCat.length,nullptr,&skinCat),"Cat vertex shader");
        check(device->CreateVertexShader(quad.ptr,quad.length,nullptr,&canvas),"Canvas vertex shader");
        check(device->CreatePixelShader(ps.ptr,ps.length,nullptr,&paint),"Colour shader");
        check(device->CreatePixelShader(psCat.ptr,psCat.length,nullptr,&paintCat),"Cat colour shader");
        check(device->CreatePixelShader(postHuman.ptr,postHuman.length,nullptr,&inkHuman),"Human outline shader");
        check(device->CreatePixelShader(postCat.ptr,postCat.length,nullptr,&inkCat),"Cat outline shader");
        check(device->CreatePixelShader(postWhale.ptr,postWhale.length,nullptr,&inkWhale),"Whale outline shader");
        const D3D11_INPUT_ELEMENT_DESC attrs[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDINDICES",0,DXGI_FORMAT_R8G8B8A8_UINT,0,28,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDWEIGHT",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,32,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,36,D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        check(device->CreateInputLayout(attrs,ARRAYSIZE(attrs),vs.ptr,vs.length,&layout),"Skin input");
        const D3D11_INPUT_ELEMENT_DESC catAttrs[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDINDICES",0,DXGI_FORMAT_R8G8B8A8_UINT,0,28,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDWEIGHT",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,32,D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        check(device->CreateInputLayout(catAttrs,ARRAYSIZE(catAttrs),vsCat.ptr,vsCat.length,&layoutCat),"Cat skin input");
        D3D11_RASTERIZER_DESC state{};
        state.FillMode=D3D11_FILL_SOLID; state.CullMode=D3D11_CULL_NONE; state.DepthClipEnable=TRUE;
        state.ScissorEnable=FALSE;
        check(device->CreateRasterizerState(&state,&raster),"Rasterizer");
        state.ScissorEnable=TRUE;
        check(device->CreateRasterizerState(&state,&rasterScissor),"Scissor rasterizer");
        D3D11_SAMPLER_DESC samp{};
        samp.Filter=D3D11_FILTER_MIN_MAG_MIP_POINT;
        samp.AddressU=D3D11_TEXTURE_ADDRESS_BORDER;
        samp.AddressV=D3D11_TEXTURE_ADDRESS_BORDER;
        samp.AddressW=D3D11_TEXTURE_ADDRESS_BORDER;
        samp.BorderColor[0]=samp.BorderColor[1]=samp.BorderColor[2]=samp.BorderColor[3]=1.f;
        samp.ComparisonFunc=D3D11_COMPARISON_NEVER;
        samp.MaxLOD=D3D11_FLOAT32_MAX;
        check(device->CreateSamplerState(&samp,&depthSampler),"Depth sampler");
        createBuffer(sizeof(Frame),D3D11_BIND_CONSTANT_BUFFER,nullptr,&constants);
        message.clear();
        ready=true;
    }

    void poseFrame(const Pose& pose, const Shot& shot, int ss, Frame& frame, D3D11_RECT& scissor) {
        auto& [vertices,indices,count,numIndices,bones,boxes,tracks,projected]=ensureModel();
        const bool quadruped=isQuadruped(look);
        XMMATRIX absolute[jointLimit];
        const float pixels=shot.size/820.f;
        const auto camera=XMMatrixTranslation(0,-410.f,0)*XMMatrixRotationY(shot.yaw)*XMMatrixRotationX(shot.pitch);
        frame.size={float(shot.width),float(shot.height),shot.size,float(ss)};
        frame.playback={float(int(pose.clip)),pose.phase,shot.height*.5f+shot.size*.495f,1.f};
        frame.options={float(shot.sticker),float(shot.effects),shot.width*.5f,float(int(look))};
        const auto& track=tracks[int(pose.clip)];
        // Preserve floor contact as the four figurine proportions change.
        const float headScale=look==Look::Cream?1.205f:look==Look::Paper?1.32f:look==Look::Mist?1.08f:1.f;
        const float bodyScale=820.f/(820.f+(headScale-1.f)*394.f);
        float minCamX=std::numeric_limits<float>::infinity();
        float maxCamX=-std::numeric_limits<float>::infinity();
        float minCamY=std::numeric_limits<float>::infinity();
        float maxCamY=-std::numeric_limits<float>::infinity();
        for(int i=0;i<count;i++) {
            auto sample=track.eval(count,i,pose.phase);
            if(pose.blend<1)
                sample=Track::blend(tracks[int(pose.previous)].eval(count,i,pose.previousPhase),sample,pose.blend);
            auto& point=projected[i];
            const int parent=bones[i].parent;
            const auto bind=XMLoadFloat3(&bones[i].bind);
            auto local=parent>=0?XMVectorSubtract(bind,XMLoadFloat3(&bones[parent].bind)):bind;
            XMMATRIX turn=XMMatrixRotationQuaternion(XMQuaternionNormalize(XMLoadFloat4(&sample.rotation)));
            if(parent<0) {
                sample.scale={bodyScale,bodyScale,bodyScale};
                sample.delta.y-=(1-bodyScale)*bones[i].bind.y;
                if(pose.clip==Clip::Scroll && pose.direction<0) turn=XMMatrixTranspose(turn);
                turn=turn*XMMatrixRotationY(pose.yaw)*XMMatrixRotationZ(-.084f*pose.lean);
            } else if(point.name=="Head") {
                if(!quadruped) sample.scale={headScale,headScale,headScale};
                turn=turn*XMMatrixRotationRollPitchYaw(pose.pitch*.80f,quadruped?-.51f*std::max(pose.gazeX,0.f):pose.gazeX*.10f,pose.lean*.038f);
            } else if(point.name=="Locks") {
                // Keep the skirt hem and tail visible under the larger heads.
                float inv=1.f/headScale;
                sample.scale={inv,inv,inv};
                sample.delta.y-=12.f*(headScale-1);
                turn=turn*XMMatrixRotationZ(-pose.lean*.115f);
            } else if(point.name=="Tail") {
                float x=1.f+(headScale-1)*.6f;
                sample.scale={x,1,1};
            } else if(point.name=="Iris.L" || point.name=="Iris.R") {
                sample.delta.x+=pose.gazeX*3.75f;
                sample.delta.y-=pose.gazeY*2.1f;
            } else if(point.name=="Ends" || point.name=="Tail.1") {
                turn=turn*XMMatrixRotationZ(-pose.lean*.115f);
            }
            local=XMVectorAdd(local,XMLoadFloat3(&sample.delta));
            auto m=XMMatrixScalingFromVector(XMLoadFloat3(&sample.scale))*turn*XMMatrixTranslationFromVector(local);
            absolute[i]=parent<0?m:m*absolute[parent];
            const auto absCam=absolute[i]*camera;
            const auto skinCam=XMMatrixTranslationFromVector(XMVectorNegate(bind))*absCam;
            // XMStoreFloat3x4 transposes the first 3 columns of skinCam into 3 float4 rows.
            XMStoreFloat3x4(&frame.transforms[i],skinCam);
            if(boxes[i].valid) {
                const auto& t=frame.transforms[i].m;
                const auto& lo=boxes[i].low;
                const auto& hi=boxes[i].high;
                auto projectAxis=[&](int row,float& outMin,float& outMax) {
                    const float x0=t[row][0]*lo.x, x1=t[row][0]*hi.x;
                    const float y0=t[row][1]*lo.y, y1=t[row][1]*hi.y;
                    const float z0=t[row][2]*lo.z, z1=t[row][2]*hi.z;
                    outMin=std::min(outMin,std::min(x0,x1)+std::min(y0,y1)+std::min(z0,z1)+t[row][3]);
                    outMax=std::max(outMax,std::max(x0,x1)+std::max(y0,y1)+std::max(z0,z1)+t[row][3]);
                };
                projectAxis(0,minCamX,maxCamX);
                projectAxis(1,minCamY,maxCamY);
            }
            XMFLOAT3 q;
            XMStoreFloat3(&q,XMVector3TransformCoord(XMVectorZero(),absCam));
            point.x=shot.width*.5f+q.x*pixels;
            point.y=shot.height*.5f-q.y*pixels;
            point.z=q.z;
            if(point.name=="Head") {
                // Use a point inside the skull. A single eye shifts sideways in
                // profile and retracts during a blink, carrying its effects away.
                XMFLOAT3 face;
                XMStoreFloat3(&face,XMVector3TransformCoord(XMVectorSet(0,quadruped?130.f:90.f,36,1),absCam));
                frame.feature.x=shot.width*.5f+face.x*pixels;
                frame.feature.y=shot.height*.5f-face.y*pixels;
            } else if(quadruped && (point.name=="Pad.R" || point.name=="Pad.L")) {
                if(pose.clip==Clip::Both) {
                    frame.feature.z+=point.x*.5f; frame.feature.w+=point.y*.5f;
                } else if(point.name==(pose.clip==Clip::Left?"Pad.R":"Pad.L")) {
                    frame.feature.z=point.x; frame.feature.w=point.y;
                }
            } else if(!quadruped && point.name==(pose.clip==Clip::Left?"Hand.R":"Hand.L")) {
                frame.feature.z=point.x; frame.feature.w=point.y;
            }
            if(point.name=="Hips")
                frame.playback.w=std::clamp(1.f-(q.y+105.f)/175.f,.15f,1.f);
        }

        // Compute conservative Pass 2 scissor bounds from skinned bone AABBs,
        // outline/keyline radius, ground shadow ellipse, and active clip VFX.
        int maxTexelRadius=0;
        if(quadruped) {
            maxTexelRadius=std::max(1,int(std::lround((.024f*shot.size+.18f)*ss)));
        } else if(look==Look::Paper) {
            const int width=std::clamp(int(std::lround((.0045f*shot.size+.225f)*ss)),1,12);
            const int w2=std::clamp(int(std::lround((.011f*shot.size+.40f)*ss)),1,28);
            maxTexelRadius=std::max(width,w2);
        } else {
            const float scale=look==Look::Mist?.00145f:look==Look::Cream?.0008f:.0020f;
            const int width=std::clamp(int(std::lround((scale*shot.size+.225f)*ss)),1,12);
            const int grow=shot.sticker?std::clamp(int(std::lround((.0033f*shot.size+.54f)*ss)),1,12):0;
            maxTexelRadius=std::max(width,grow);
        }
        const float pad=std::ceil(float(maxTexelRadius)/float(ss))+3.f;
        float minX=std::numeric_limits<float>::infinity();
        float minY=std::numeric_limits<float>::infinity();
        float maxX=-std::numeric_limits<float>::infinity();
        float maxY=-std::numeric_limits<float>::infinity();
        auto includeBox=[&](float x0,float y0,float x1,float y1) {
            minX=std::min(minX,x0); minY=std::min(minY,y0);
            maxX=std::max(maxX,x1); maxY=std::max(maxY,y1);
        };
        if(minCamX<=maxCamX && minCamY<=maxCamY) {
            includeBox(shot.width*.5f+minCamX*pixels-pad,shot.height*.5f-maxCamY*pixels-pad,
                       shot.width*.5f+maxCamX*pixels+pad,shot.height*.5f-minCamY*pixels+pad);
        }
        // Ground shadow ellipse: 0.21*exp(-R^2) < 0.23/255 outside [±0.39*size, ±0.07*size].
        includeBox(frame.options.z-.39f*shot.size-3.f,frame.playback.z-.07f*shot.size-3.f,
                   frame.options.z+.39f*shot.size+3.f,frame.playback.z+.07f*shot.size+3.f);
        if(shot.effects) {
            const int id=int(pose.clip);
            if(quadruped) {
                if(id>=7 && id<=9) {
                    const float r=240.f*pixels+3.f;
                    includeBox(frame.feature.z-r,frame.feature.w-r,frame.feature.z+r,frame.feature.w+r);
                }
            } else {
                if(id==7 || id==8 || id==9 || id==10 || id==13) {
                    includeBox(frame.feature.z-125.f*pixels-3.f,frame.feature.w-130.f*pixels-3.f,
                               frame.feature.z+125.f*pixels+3.f,frame.feature.w+75.f*pixels+3.f);
                    if(id==9 || id==13) {
                        includeBox(frame.feature.x-275.f*pixels-3.f,frame.feature.y-125.f*pixels-3.f,
                                   frame.feature.x-185.f*pixels+3.f,frame.feature.y+5.f*pixels+3.f);
                    }
                }
                if(id==4 || id==5) {
                    includeBox(frame.feature.x+155.f*pixels-3.f,frame.feature.y-270.f*pixels-3.f,
                               frame.feature.x+300.f*pixels+3.f,frame.feature.y-40.f*pixels+3.f);
                }
                if(id==11 || id==14 || id==15) {
                    const float rx=(id==14?315.f:215.f)*pixels+3.f;
                    const float ryTop=(id==14?205.f:285.f)*pixels+3.f;
                    const float ryBot=(id==14?205.f:-100.f)*pixels+3.f;
                    includeBox(frame.feature.x-rx,frame.feature.y-ryTop,
                               frame.feature.x+rx,frame.feature.y+ryBot);
                }
            }
        }
        scissor.left=std::clamp<LONG>(LONG(std::floor(minX)),0,shot.width);
        scissor.top=std::clamp<LONG>(LONG(std::floor(minY)),0,shot.height);
        scissor.right=std::clamp<LONG>(LONG(std::ceil(maxX)),scissor.left,shot.width);
        scissor.bottom=std::clamp<LONG>(LONG(std::ceil(maxY)),scissor.top,shot.height);
    }

    int resolveSlot(const Shot& shot,int requested) const {
        if(requested>=0 && requested<Renderer::TargetSlotCount) return requested;
        if(shot.sticker) return Renderer::DesktopSlot;
        return (shot.width<=300 && shot.height<=300) ? Renderer::StudioPreviewSlot : Renderer::ExportSlot;
    }

    Target& prepareTarget(const Shot& shot,int slot,int& ss) {
        if(!ready) throw std::runtime_error("Device unavailable");
        if(shot.width<=0 || shot.height<=0 || shot.width>4096 || shot.height>4096)
            throw std::runtime_error("Invalid render size");
        if(slot<0 || slot>=Renderer::TargetSlotCount)
            throw std::runtime_error("Invalid target slot");
        auto& target=targets[slot];
        ss=warp?(shot.width<=304?2:1):
                (shot.width<=300?4:(shot.width<=960?3:2));
        int reqW=shot.width, reqH=shot.height;
        if(slot==Renderer::StudioStageSlot) {
            reqW=bucket128(shot.width);
            reqH=bucket128(shot.height);
        } else if(slot==Renderer::StudioPreviewSlot) {
            reqW=std::max(256,bucket128(shot.width));
            reqH=std::max(256,bucket128(shot.height));
        }
        const bool exact=isExact(slot);
        // The D2D canvas wraps these textures. Drop its references before replacing them.
        if(flat && target.replacesAa(reqW*ss,reqH*ss,exact)) flat->releaseTargets();
        target.ensureGpu(device.Get(),reqW,reqH,reqW*ss,reqH*ss,exact);
        return target;
    }

    static bool isExact(int slot) {
        return slot==Renderer::DesktopSlot || slot==Renderer::ExportSlot;
    }
    void prepareStaging(Target& target,const Shot& shot,int slot) {
        const bool exact=isExact(slot);
        target.ensureStaging(device.Get(),exact?shot.width:target.capW,exact?shot.height:target.capH,exact);
    }

    // Draw into target.result. Pixels outside the returned region are transparent.
    D3D11_RECT renderToResult(const Pose& pose,const Shot& shot,Target& target,int ss) {
        Frame frame{};
        Shot view=shot;
        D3D11_RECT scissor{0,0,shot.width,shot.height};
        // The quadruped is as deep as it is wide. At high pitch the toes
        // project below the floor, so pull back smoothly as the camera tips.
        if(isQuadruped(look))
            view.size*=.95f-.28f*std::abs(std::sin(shot.pitch));
        if(isFlat(look)) {
            if(!flat) flat=std::make_unique<FlatCanvas>(resources,device.Get());
            flat->draw(look,target.albedo.Get(),pose,shot,ss);
            contactLook=look;
            frame.size={float(shot.width),float(shot.height),shot.size,float(ss)};
            frame.playback={float(int(pose.clip)),pose.phase,shot.height*.5f+shot.size*.495f,1.f};
            frame.options={float(shot.sticker),float(shot.effects),shot.width*.5f,float(int(look))};
        } else {
            poseFrame(pose,view,ss,frame,scissor);
        }
        frame.size.w=float(ss);
        // Texel size of the pooled texture, which can be larger than this shot.
        frame.invDims={1.f/float(target.aaCapW),1.f/float(target.aaCapH),0.f,0.f};
        ctx->UpdateSubresource(constants.Get(),0,nullptr,&frame,0,0);
        ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        ctx->RSSetState(raster.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D11_VIEWPORT vp{0,0,float(shot.width*ss),float(shot.height*ss),0,1};
        ctx->RSSetViewports(1,&vp);
        const float clear[4]={};
        if(!isFlat(look)) {
            ctx->ClearRenderTargetView(target.albedo.Get(),clear);
            ctx->ClearDepthStencilView(target.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
            ctx->OMSetRenderTargets(1,target.albedo.GetAddressOf(),target.depth.Get());
            auto& model=ensureModel();
            const UINT stride=40,offset=0;
            ctx->IASetInputLayout(isQuadruped(look)?layoutCat.Get():layout.Get());
            ctx->IASetVertexBuffers(0,1,model.vertices.GetAddressOf(),&stride,&offset);
            ctx->IASetIndexBuffer(model.indices.Get(),DXGI_FORMAT_R32_UINT,0);
            ctx->VSSetShader(isQuadruped(look)?skinCat.Get():skin.Get(),nullptr,0);
            ctx->PSSetShader(isQuadruped(look)?paintCat.Get():paint.Get(),nullptr,0);
            ctx->DrawIndexed(model.numIndices,0,0);
        }

        ctx->ClearRenderTargetView(target.output.Get(),clear);
        const bool hasWork=scissor.left<scissor.right && scissor.top<scissor.bottom;
        if(hasWork) {
            ctx->IASetInputLayout(nullptr);
            ctx->OMSetRenderTargets(1,target.output.GetAddressOf(),nullptr);
            vp.Width=float(shot.width); vp.Height=float(shot.height);
            ctx->RSSetViewports(1,&vp);
            if(!isFlat(look)) {
                ctx->RSSetState(rasterScissor.Get());
                ctx->RSSetScissorRects(1,&scissor);
            } else {
                ctx->RSSetState(raster.Get());
            }
            ctx->VSSetShader(canvas.Get(),nullptr,0);
            ctx->PSSetShader(isQuadruped(look)?inkCat.Get():isFlat(look)?inkWhale.Get():inkHuman.Get(),nullptr,0);
            ctx->PSSetSamplers(0,1,depthSampler.GetAddressOf());
            ID3D11ShaderResourceView* tex[]={target.pigment.Get(),target.depthRead.Get()};
            ctx->PSSetShaderResources(0,2,tex);
            ctx->Draw(3,0);
            ID3D11ShaderResourceView* none[2]={};
            ctx->PSSetShaderResources(0,2,none);
            ctx->OMSetRenderTargets(0,nullptr,nullptr);
        } else {
            ctx->OMSetRenderTargets(0,nullptr,nullptr);
        }
        return scissor;
    }

    // Copy the drawn region of the result into dst and clear what the previous frame left around it.
    void readInto(Target& target,const D3D11_RECT& region,const Shot& shot,
                  uint8_t* dstPixels,size_t dstPitch,RECT* dirty) {
        const bool hasWork=region.left<region.right && region.top<region.bottom;
        if(hasWork) {
            D3D11_BOX box{UINT(region.left),UINT(region.top),0,UINT(region.right),UINT(region.bottom),1};
            ctx->CopySubresourceRegion(target.staging.Get(),0,UINT(region.left),UINT(region.top),0,
                                       target.result.Get(),0,&box);
        }
        RECT prev=dirty?*dirty:RECT{0,0,shot.width,shot.height};
        prev.left=std::clamp<LONG>(prev.left,0,shot.width);
        prev.top=std::clamp<LONG>(prev.top,0,shot.height);
        prev.right=std::clamp<LONG>(prev.right,prev.left,shot.width);
        prev.bottom=std::clamp<LONG>(prev.bottom,prev.top,shot.height);
        const RECT curr=hasWork?RECT{region.left,region.top,region.right,region.bottom}:RECT{};
        clearOutside(dstPixels,dstPitch,prev,curr);

        if(hasWork) {
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check(ctx->Map(target.staging.Get(),0,D3D11_MAP_READ,0,&mapped),"Read skin surface");
            const size_t xOff=size_t(curr.left)*4;
            const size_t span=size_t(curr.right-curr.left)*4;
            const auto* srcBase=static_cast<const uint8_t*>(mapped.pData);
            for(LONG y=curr.top;y<curr.bottom;++y)
                std::memcpy(dstPixels+size_t(y)*dstPitch+xOff,srcBase+size_t(y)*mapped.RowPitch+xOff,span);
            ctx->Unmap(target.staging.Get(),0);
        }
        if(dirty) *dirty=curr;
    }

    const uint8_t* render(const Pose& pose,const Shot& shot,int requestedSlot) {
        const int slot=resolveSlot(shot,requestedSlot);
        int ss=1;
        auto& target=prepareTarget(shot,slot,ss);
        if(target.bytesW!=shot.width || target.bytesH!=shot.height) {
            target.bytes.assign(size_t(shot.width)*shot.height*4,0);
            target.bytesW=shot.width; target.bytesH=shot.height;
            target.dirty={};
        }
        const auto region=renderToResult(pose,shot,target,ss);
        prepareStaging(target,shot,slot);
        readInto(target,region,shot,target.bytes.data(),size_t(shot.width)*4,&target.dirty);
        return target.bytes.data();
    }

    void renderInto(const Pose& pose,const Shot& shot,uint8_t* dstPixels,size_t dstPitch,RECT* dirty) {
        if(!dstPixels || dstPitch<size_t(shot.width)*4)
            throw std::runtime_error("Invalid output buffer");
        int ss=1;
        auto& target=prepareTarget(shot,Renderer::DesktopSlot,ss);
        const auto region=renderToResult(pose,shot,target,ss);
        prepareStaging(target,shot,Renderer::DesktopSlot);
        readInto(target,region,shot,dstPixels,dstPitch,dirty);
    }

    // The caller reads this texture on the GPU before the slot is drawn again.
    ID3D11Texture2D* renderSurface(const Pose& pose,const Shot& shot,int slot) {
        int ss=1;
        auto& target=prepareTarget(shot,slot,ss);
        renderToResult(pose,shot,target,ss);
        return target.result.Get();
    }

    bool exportSheet(const wchar_t* path,const Pose* poses,int count,int columns,const Shot& shot) {
        if(!path || !poses || count<1 || columns<1) return false;
        int ss=1;
        auto& target=prepareTarget(shot,Renderer::ExportSlot,ss);
        columns=std::min(columns,count);
        const int rows=(count+columns-1)/columns;
        const int outW=columns*shot.width, outH=rows*shot.height;
        struct UnmapGuard {
            ID3D11DeviceContext* ctx;
            ID3D11Resource* res;
            ~UnmapGuard() { if(res) ctx->Unmap(res,0); }
        };
        if(count==1) {
            renderToResult(poses[0],shot,target,ss);
            prepareStaging(target,shot,Renderer::ExportSlot);
            ctx->CopyResource(target.staging.Get(),target.result.Get());
            D3D11_MAPPED_SUBRESOURCE mapped{};
            check(ctx->Map(target.staging.Get(),0,D3D11_MAP_READ,0,&mapped),"Read export surface");
            UnmapGuard unmap{ctx.Get(),target.staging.Get()};
            return writePng(path,static_cast<const uint8_t*>(mapped.pData),outW,outH,int(mapped.RowPitch));
        }
        if(!warp && outW<=16384 && outH<=16384) {
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width=static_cast<UINT>(outW); desc.Height=static_cast<UINT>(outH);
            desc.MipLevels=1; desc.ArraySize=1; desc.SampleDesc.Count=1;
            desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.Usage=D3D11_USAGE_STAGING; desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            ComPtr<ID3D11Texture2D> atlas;
            check(device->CreateTexture2D(&desc,nullptr,&atlas),"Create export atlas");
            for(int i=0;i<count;++i) {
                renderToResult(poses[i],shot,target,ss);
                ctx->CopySubresourceRegion(atlas.Get(),0,
                    static_cast<UINT>((i%columns)*shot.width),
                    static_cast<UINT>((i/columns)*shot.height),0,target.result.Get(),0,nullptr);
            }
            if(count<columns*rows) {
                const float zero[4]={};
                ctx->ClearRenderTargetView(target.output.Get(),zero);
                for(int i=count;i<columns*rows;++i)
                    ctx->CopySubresourceRegion(atlas.Get(),0,
                        static_cast<UINT>((i%columns)*shot.width),
                        static_cast<UINT>((i/columns)*shot.height),0,target.result.Get(),0,nullptr);
            }
            bool ok=false;
            {
                D3D11_MAPPED_SUBRESOURCE mapped{};
                check(ctx->Map(atlas.Get(),0,D3D11_MAP_READ,0,&mapped),"Read export atlas");
                UnmapGuard unmap{ctx.Get(),atlas.Get()};
                ok=writePng(path,static_cast<const uint8_t*>(mapped.pData),outW,outH,int(mapped.RowPitch));
            }
            atlas.Reset();
            ctx->Flush();
            return ok;
        }
        prepareStaging(target,shot,Renderer::ExportSlot);
        PngWriter writer;
        if(!writer.open(path,outW,outH)) return false;
        const size_t tilePitch=size_t(shot.width)*4, bandPitch=size_t(outW)*4;
        std::vector<uint8_t> band(bandPitch*size_t(shot.height));
        for(int r=0;r<rows;++r) {
            if((r+1)*columns>count) std::memset(band.data(),0,band.size());
            for(int c=0;c<columns;++c) {
                const int i=r*columns+c;
                if(i>=count) break;
                renderToResult(poses[i],shot,target,ss);
                ctx->CopyResource(target.staging.Get(),target.result.Get());
                D3D11_MAPPED_SUBRESOURCE mapped{};
                check(ctx->Map(target.staging.Get(),0,D3D11_MAP_READ,0,&mapped),"Read export tile");
                UnmapGuard unmap{ctx.Get(),target.staging.Get()};
                const auto* src=static_cast<const uint8_t*>(mapped.pData);
                for(int y=0;y<shot.height;++y)
                    std::memcpy(band.data()+size_t(y)*bandPitch+size_t(c)*tilePitch,
                                src+size_t(y)*mapped.RowPitch,tilePitch);
            }
            if(!writer.writeRows(band.data(),shot.height,int(bandPitch))) return false;
        }
        return writer.finish();
    }
};

Renderer::Renderer(): self(std::make_unique<Impl>()) {}
Renderer::~Renderer()=default;
bool Renderer::init(HINSTANCE instance,bool forceSoftware) {
    module=instance;
    useSoftware=forceSoftware;
    auto look=self->look;
    self=std::make_unique<Impl>();
    self->look=look;
    try { self->create(instance,useSoftware); ++generation; retryAfter=0; return true; }
    catch(const std::exception& e) {
        self->message.assign(e.what(),e.what()+std::strlen(e.what()));
        retryAfter=GetTickCount64()+1000;
        return false;
    }
}
const uint8_t* Renderer::draw(const Pose& pose,const Shot& view,int slot) {
    // The studio can be the only active consumer after a display-driver reset.
    // Recover here so hiding the desktop pet cannot prevent recreation.
    if(!self->ready && (!module || GetTickCount64()<retryAfter || !init(module,useSoftware))) return nullptr;
    try { return self->render(pose,view,slot); }
    catch(const std::exception& e) {
        self->message.assign(e.what(),e.what()+std::strlen(e.what()));
        if(self->device && FAILED(self->device->GetDeviceRemovedReason())) {
            self->ready=false;
            retryAfter=GetTickCount64()+500;
        }
        return nullptr;
    }
}
bool Renderer::exportSheet(const wchar_t* path,const Pose* poses,int count,int columns,const Shot& view) {
    if(!self->ready && (!module || GetTickCount64()<retryAfter || !init(module,useSoftware))) return false;
    try { return self->exportSheet(path,poses,count,columns,view); }
    catch(const std::exception& e) {
        self->message.assign(e.what(),e.what()+std::strlen(e.what()));
        if(self->device && FAILED(self->device->GetDeviceRemovedReason())) {
            self->ready=false;
            retryAfter=GetTickCount64()+500;
        }
        return false;
    }
}
bool Renderer::drawInto(const Pose& pose,const Shot& view,uint8_t* dstPixels,size_t dstPitch,RECT* dirty) {
    if(!self->ready && (!module || GetTickCount64()<retryAfter || !init(module,useSoftware))) return false;
    try { self->renderInto(pose,view,dstPixels,dstPitch,dirty); return true; }
    catch(const std::exception& e) {
        self->message.assign(e.what(),e.what()+std::strlen(e.what()));
        if(self->device && FAILED(self->device->GetDeviceRemovedReason())) {
            self->ready=false;
            retryAfter=GetTickCount64()+500;
        }
        return false;
    }
}
ID3D11Texture2D* Renderer::drawSurface(const Pose& pose,const Shot& view,int slot) {
    if(!self->ready && (!module || GetTickCount64()<retryAfter || !init(module,useSoftware))) return nullptr;
    try { return self->renderSurface(pose,view,slot); }
    catch(const std::exception& e) {
        self->message.assign(e.what(),e.what()+std::strlen(e.what()));
        if(self->device && FAILED(self->device->GetDeviceRemovedReason())) {
            self->ready=false;
            retryAfter=GetTickCount64()+500;
        }
        return nullptr;
    }
}
ID3D11Device* Renderer::d3dDevice() const { return self->ready ? self->device.Get() : nullptr; }
ID3D11DeviceContext* Renderer::d3dContext() const { return self->ready ? self->ctx.Get() : nullptr; }
uint64_t Renderer::deviceGeneration() const { return generation; }
bool Renderer::recover() {
    if(self->ready && self->device && SUCCEEDED(self->device->GetDeviceRemovedReason()))
        return true;
    self->ready=false;
    if(!module || GetTickCount64()<retryAfter) return false;
    return init(module,useSoftware);
}
const std::vector<JointPoint>& Renderer::joints() const {
    static const std::vector<JointPoint> none;
    if(isFlat(self->look)) return self->contactLook==self->look ? self->flat->contacts(self->look) : none;
    return self->current().projected;
}
const std::wstring& Renderer::error() const { return self->message; }
bool Renderer::software() const { return self->warp; }

void Renderer::setLook(Look style) {
    if(self->look!=style) self->contactLook=Look::Count;
    self->look=style;
}
void Renderer::releaseExportTarget() {
    if(self->flat) self->flat->releaseTargets();
    self->targets[ExportSlot]=Target{};
}
void Renderer::releaseStudioTargets() {
    if(self->flat) self->flat->releaseTargets();
    self->targets[StudioStageSlot]=Target{};
    self->targets[StudioPreviewSlot]=Target{};
    self->targets[ExportSlot]=Target{};
    if(self->ctx) {
        self->ctx->ClearState();
        self->ctx->Flush();
    }
    if(self->device) {
        ComPtr<IDXGIDevice3> dxgi;
        if(SUCCEEDED(self->device.As(&dxgi))) dxgi->Trim();
    }
}


void placeStrike(Companion& pet,const std::vector<JointPoint>& joints,float side,float pixelScale,Region bounds) {
    const bool previous=pet.previousWeight>pet.strikeWeight;
    const float weight=previous ? pet.previousWeight : pet.strikeWeight;
    if(weight<=0) return;
    const Clip clip=previous ? pet.pose.previous : pet.pose.clip;
    const int sideOfHit=previous ? pet.pose.previousStrikeSide : pet.pose.strikeSide;
    float x=0,y=0;
    int count=0;
    for(const auto& j:joints) {
        if((j.name=="Pad.R" && clip!=Clip::Right) ||
           (j.name=="Pad.L" && clip!=Clip::Left) ||
           (j.name=="Hand.L" && sideOfHit<0) ||
           (j.name=="Hand.R" && sideOfHit>0)) {
            x+=j.x; y+=j.y;
            ++count;
        }
    }
    if(!count) return;
    // Keep the face visible near monitor edges even if the paw cannot reach.
    auto place=[&](float origin,float target,float sum,float low,float high) {
        float center=target+side*.5f-sum*pixelScale/count;
        float inset=std::min(.31f*side,(high-low)*.5f);
        center=std::clamp(center,low+inset,std::max(low+inset,high-inset));
        return origin+(center-origin)*weight;
    };
    pet.x=place(pet.x,previous?pet.previousX:pet.strikeX,x,bounds.left,bounds.right);
    pet.y=place(pet.y,previous?pet.previousY:pet.strikeY,y,bounds.top,bounds.bottom);
}
