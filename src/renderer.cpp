#include "renderer.h"
#include "resource.h"
#include "whale.h"
#include <d3d11.h>
#include <dxgi1_3.h>
#include <DirectXMath.h>
#include <wrl/client.h>
#include <algorithm>
#include <cmath>
#include <cstring>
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

struct Joint { int parent; XMFLOAT3 bind; char name[32]; };
struct Sample { XMFLOAT3 delta; XMFLOAT4 rotation; XMFLOAT3 scale; };
static_assert(sizeof(Sample)==40 && sizeof(Joint)==48);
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
    XMFLOAT4X4 transforms[jointLimit],camera;
    XMFLOAT4 size,playback,feature,options;
};

void check(HRESULT hr,const char* stage) {
    if(FAILED(hr)) {
        char message[160];
        sprintf_s(message,"%s (0x%08lX)",stage,static_cast<unsigned long>(hr));
        throw std::runtime_error(message);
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
        const bool needAa=exact ? (aaCapW!=reqAaW || aaCapH!=reqAaH)
                                : (aaCapW<reqAaW || aaCapH<reqAaH);
        const bool needOut=exact ? (capW!=reqW || capH!=reqH)
                                 : (capW<reqW || capH<reqH);
        if(needAa) {
            albedo.Reset(); pigment.Reset(); depth.Reset(); depthRead.Reset();
            const int nw=exact ? reqAaW : std::max(aaCapW,reqAaW);
            const int nh=exact ? reqAaH : std::max(aaCapH,reqAaH);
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
        if(needOut) {
            output.Reset(); result.Reset();
            const int nw=exact ? reqW : std::max(capW,reqW);
            const int nh=exact ? reqH : std::max(capH,reqH);
            result=texture(nw,nh,DXGI_FORMAT_B8G8R8A8_UNORM,
                           D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE);
            check(d->CreateRenderTargetView(result.Get(),nullptr,&output),"Output target");
            capW=nw; capH=nh;
        }
    }
    void ensureStaging(ID3D11Device* d,int reqW,int reqH,bool exact) {
        const bool need=exact ? (stagingW!=reqW || stagingH!=reqH)
                              : (stagingW<reqW || stagingH<reqH);
        if(need) {
            staging.Reset();
            const int nw=exact ? reqW : std::max(stagingW,reqW);
            const int nh=exact ? reqH : std::max(stagingH,reqH);
            D3D11_TEXTURE2D_DESC desc{};
            desc.Width=UINT(nw); desc.Height=UINT(nh);
            desc.MipLevels=1; desc.ArraySize=1;
            desc.SampleDesc.Count=1; desc.Format=DXGI_FORMAT_B8G8R8A8_UNORM;
            desc.Usage=D3D11_USAGE_STAGING; desc.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
            check(d->CreateTexture2D(&desc,nullptr,&staging),"Create staging texture");
            stagingW=nw; stagingH=nh;
        }
        const size_t needed=size_t(reqW)*reqH*4;
        if(bytes.size()<needed) bytes.resize(needed);
    }
};
}

struct Renderer::Impl {
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> ctx;
    ComPtr<ID3D11VertexShader> skin,canvas;
    ComPtr<ID3D11PixelShader> paint,ink;
    ComPtr<ID3D11InputLayout> layout;
    ComPtr<ID3D11Buffer> constants;
    ComPtr<ID3D11RasterizerState> raster;
    Target targets[Renderer::TargetSlotCount]; // 0: desktop, 1: stage, 2: previews, 3: export
    struct Model {
        ComPtr<ID3D11Buffer> vertices,indices;
        int count=0, numIndices=0;
        Joint bones[jointLimit]{};
        Track tracks[clipCount]{};
        std::vector<JointPoint> projected;
    } human,cat;
    HINSTANCE resources=nullptr;
    std::unique_ptr<Whale> whale;
    Model& current() { return look==Look::Cat ? cat : human; }
    std::wstring message;
    bool warp=false, ready=false;
    Look look=Look::Mist;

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
        Blob vs(module,ID_VERTEX),ps(module,ID_PIGMENT),quad(module,ID_CANVAS),post(module,ID_FINISH);
        check(device->CreateVertexShader(vs.ptr,vs.length,nullptr,&skin),"Skin vertex shader");
        check(device->CreateVertexShader(quad.ptr,quad.length,nullptr,&canvas),"Canvas vertex shader");
        check(device->CreatePixelShader(ps.ptr,ps.length,nullptr,&paint),"Colour shader");
        check(device->CreatePixelShader(post.ptr,post.length,nullptr,&ink),"Outline shader");
        const D3D11_INPUT_ELEMENT_DESC attrs[]={
            {"POSITION",0,DXGI_FORMAT_R32G32B32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"NORMAL",0,DXGI_FORMAT_R32G32B32_FLOAT,0,12,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"COLOR",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,24,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDINDICES",0,DXGI_FORMAT_R8G8B8A8_UINT,0,28,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"BLENDWEIGHT",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,32,D3D11_INPUT_PER_VERTEX_DATA,0},
            {"TEXCOORD",0,DXGI_FORMAT_R8G8B8A8_UNORM,0,36,D3D11_INPUT_PER_VERTEX_DATA,0}
        };
        check(device->CreateInputLayout(attrs,ARRAYSIZE(attrs),vs.ptr,vs.length,&layout),"Skin input");
        D3D11_RASTERIZER_DESC state{};
        state.FillMode=D3D11_FILL_SOLID; state.CullMode=D3D11_CULL_NONE; state.DepthClipEnable=TRUE;
        check(device->CreateRasterizerState(&state,&raster),"Rasterizer");
        auto buffer=[&](UINT bytes,UINT bind,const void* data,ID3D11Buffer** b) {
            D3D11_BUFFER_DESC desc{};
            desc.ByteWidth=bytes; desc.BindFlags=bind; desc.Usage=data?D3D11_USAGE_IMMUTABLE:D3D11_USAGE_DEFAULT;
            D3D11_SUBRESOURCE_DATA d{data,0,0};
            check(device->CreateBuffer(&desc,data?&d:nullptr,b),"Create geometry buffer");
        };
        buffer(sizeof(Frame),D3D11_BIND_CONSTANT_BUFFER,nullptr,&constants);
        auto load=[&](Model& asset,int id) {
            auto& [vertices,indices,count,numIndices,bones,tracks,projected]=asset;
            Blob model(module,id);
            if(std::memcmp(model.take(4),"GMC2",4)!=0) throw std::runtime_error("Wrong model version");
            const auto vertexCount=model.read<unsigned>();
            numIndices=model.read<int>(); count=model.read<int>();
            if(model.read<int>()!=clipCount || count>jointLimit || count<=0) throw std::runtime_error("Rig mismatch");
            buffer(vertexCount*40,D3D11_BIND_VERTEX_BUFFER,model.take(size_t(vertexCount)*40),&vertices);
            buffer(numIndices*4,D3D11_BIND_INDEX_BUFFER,model.take(size_t(numIndices)*4),&indices);
            projected.clear();
            for(int i=0;i<count;i++) {
                bones[i]=model.read<Joint>();
                if (bones[i].parent>=i) throw std::runtime_error("Invalid joint order");
                projected.push_back({bones[i].parent,0,0,0,bones[i].name});
            }
            for(int i=0;i<clipCount;i++) {
                unsigned frames=model.read<unsigned>();
                if(frames<2 || fabsf(model.read<float>()-clips[i].seconds)>.001f)
                    throw std::runtime_error("Animation length mismatch");
                tracks[i]={frames,reinterpret_cast<const Sample*>(model.take(size_t(count)*frames*sizeof(Sample)))};
            }
        };
        load(human,ID_MODEL);
        load(cat,ID_CAT);
        message.clear();
        ready=true;
    }

    void poseFrame(const Pose& pose, const Shot& shot, Frame& frame) {
        auto& [vertices,indices,count,numIndices,bones,tracks,projected]=current();
        const bool kitten=look==Look::Cat;
        XMMATRIX absolute[jointLimit];
        const float pixels=shot.size/820.f;
        const auto camera=XMMatrixTranslation(0,-410.f,0)*XMMatrixRotationY(shot.yaw)*XMMatrixRotationX(shot.pitch);
        XMStoreFloat4x4(&frame.camera,camera);
        frame.size={float(shot.width),float(shot.height),shot.size,0};
        frame.playback={float(int(pose.clip)),pose.phase,shot.height*.5f+shot.size*.495f,1.f};
        frame.options={float(shot.sticker),float(shot.effects),shot.width*.5f,float(int(look))};
        const auto& track=tracks[int(pose.clip)];
        // Preserve floor contact as the four figurine proportions change.
        const float headScale=look==Look::Cream?1.205f:look==Look::Paper?1.32f:look==Look::Mist?1.08f:1.f;
        const float bodyScale=820.f/(820.f+(headScale-1.f)*394.f);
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
                if(!kitten) sample.scale={headScale,headScale,headScale};
                turn=turn*XMMatrixRotationRollPitchYaw(pose.pitch*.80f,kitten?-.51f*std::max(pose.gazeX,0.f):pose.gazeX*.10f,pose.lean*.038f);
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
            XMStoreFloat4x4(&frame.transforms[i],XMMatrixTranslationFromVector(XMVectorNegate(bind))*absolute[i]);
            XMFLOAT3 q;
            XMStoreFloat3(&q,XMVector3TransformCoord(XMVectorZero(),absolute[i]*camera));
            point.x=shot.width*.5f+q.x*pixels;
            point.y=shot.height*.5f-q.y*pixels;
            point.z=q.z;
            if(point.name=="Head") {
                // Use a point inside the skull. A single eye shifts sideways in
                // profile and retracts during a blink, carrying its effects away.
                XMFLOAT3 face;
                XMStoreFloat3(&face,XMVector3TransformCoord(XMVectorSet(0,kitten?130.f:90.f,36,1),absolute[i]*camera));
                frame.feature.x=shot.width*.5f+face.x*pixels;
                frame.feature.y=shot.height*.5f-face.y*pixels;
            } else if(kitten && (point.name=="Pad.R" || point.name=="Pad.L")) {
                if(pose.clip==Clip::Both) {
                    frame.feature.z+=point.x*.5f; frame.feature.w+=point.y*.5f;
                } else if(point.name==(pose.clip==Clip::Left?"Pad.R":"Pad.L")) {
                    frame.feature.z=point.x; frame.feature.w=point.y;
                }
            } else if(!kitten && point.name==(pose.clip==Clip::Left?"Hand.R":"Hand.L")) {
                frame.feature.z=point.x; frame.feature.w=point.y;
            }
            if(point.name=="Hips")
                frame.playback.w=std::clamp(1.f-(q.y+105.f)/175.f,.15f,1.f);
        }
    }

    int resolveSlot(const Shot& shot,int requested) const {
        if(requested>=0 && requested<Renderer::TargetSlotCount) return requested;
        if(shot.sticker) return Renderer::DesktopSlot;
        return (shot.width<=300 && shot.height<=300) ? Renderer::StudioPreviewSlot : Renderer::ExportSlot;
    }

    Target& renderGpu(const Pose& pose,const Shot& shot,int slot) {
        if(!ready) throw std::runtime_error("Device unavailable");
        if(shot.width<=0 || shot.height<=0 || shot.width>4096 || shot.height>4096)
            throw std::runtime_error("Invalid render size");
        if(slot<0 || slot>=Renderer::TargetSlotCount)
            throw std::runtime_error("Invalid target slot");
        auto& target=targets[slot];
        const int ss=warp?(shot.width<=304?2:1):
                     (shot.width<=300?4:(shot.width<=960?3:2));
        const bool exact=(slot==Renderer::DesktopSlot || slot==Renderer::ExportSlot);
        int reqW=shot.width, reqH=shot.height;
        if(slot==Renderer::StudioStageSlot) {
            reqW=bucket128(shot.width);
            reqH=bucket128(shot.height);
        } else if(slot==Renderer::StudioPreviewSlot) {
            reqW=std::max(256,bucket128(shot.width));
            reqH=std::max(256,bucket128(shot.height));
        }
        target.ensureGpu(device.Get(),reqW,reqH,reqW*ss,reqH*ss,exact);

        Frame frame{};
        Shot view=shot;
        // The kitten is as deep as it is wide. At high pitch the toes
        // project below the floor, so pull back smoothly as the camera tips.
        if(look==Look::Cat)
            view.size*=.95f-.28f*std::abs(std::sin(shot.pitch));
        if(look==Look::Whale) {
            if(!whale) whale=std::make_unique<Whale>(resources,device.Get());
            whale->draw(target.albedo.Get(),pose,shot,ss);
            frame.size={float(shot.width),float(shot.height),shot.size,0};
            frame.playback={float(int(pose.clip)),pose.phase,shot.height*.5f+shot.size*.495f,1.f};
            frame.options={float(shot.sticker),float(shot.effects),shot.width*.5f,float(int(look))};
        } else {
            poseFrame(pose,view,frame);
        }
        frame.size.w=float(ss);
        ctx->UpdateSubresource(constants.Get(),0,nullptr,&frame,0,0);
        ctx->VSSetConstantBuffers(0,1,constants.GetAddressOf());
        ctx->PSSetConstantBuffers(0,1,constants.GetAddressOf());
        ctx->RSSetState(raster.Get());
        ctx->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        D3D11_VIEWPORT vp{0,0,float(shot.width*ss),float(shot.height*ss),0,1};
        ctx->RSSetViewports(1,&vp);
        const float clear[4]={};
        if(look!=Look::Whale) {
            ctx->ClearRenderTargetView(target.albedo.Get(),clear);
            ctx->ClearDepthStencilView(target.depth.Get(),D3D11_CLEAR_DEPTH,1,0);
            ctx->OMSetRenderTargets(1,target.albedo.GetAddressOf(),target.depth.Get());
            auto& model=current();
            const UINT stride=40,offset=0;
            ctx->IASetInputLayout(layout.Get());
            ctx->IASetVertexBuffers(0,1,model.vertices.GetAddressOf(),&stride,&offset);
            ctx->IASetIndexBuffer(model.indices.Get(),DXGI_FORMAT_R32_UINT,0);
            ctx->VSSetShader(skin.Get(),nullptr,0);
            ctx->PSSetShader(paint.Get(),nullptr,0);
            ctx->DrawIndexed(model.numIndices,0,0);
        }

        if(target.capW!=shot.width || target.capH!=shot.height)
            ctx->ClearRenderTargetView(target.output.Get(),clear);
        ctx->IASetInputLayout(nullptr);
        ctx->OMSetRenderTargets(1,target.output.GetAddressOf(),nullptr);
        vp.Width=float(shot.width); vp.Height=float(shot.height);
        ctx->RSSetViewports(1,&vp);
        ctx->VSSetShader(canvas.Get(),nullptr,0);
        ctx->PSSetShader(ink.Get(),nullptr,0);
        ID3D11ShaderResourceView* tex[]={target.pigment.Get(),target.depthRead.Get()};
        ctx->PSSetShaderResources(0,2,tex);
        ctx->Draw(3,0);
        ID3D11ShaderResourceView* none[2]={};
        ctx->PSSetShaderResources(0,2,none);
        ctx->OMSetRenderTargets(0,nullptr,nullptr);
        return target;
    }

    const uint8_t* render(const Pose& pose,const Shot& shot,int requestedSlot) {
        const int slot=resolveSlot(shot,requestedSlot);
        auto& target=renderGpu(pose,shot,slot);
        const bool exact=(slot==Renderer::DesktopSlot || slot==Renderer::ExportSlot);
        target.ensureStaging(device.Get(),exact?shot.width:target.capW,exact?shot.height:target.capH,exact);
        D3D11_BOX srcBox{0,0,0,UINT(shot.width),UINT(shot.height),1};
        ctx->CopySubresourceRegion(target.staging.Get(),0,0,0,0,target.result.Get(),0,&srcBox);
        D3D11_MAPPED_SUBRESOURCE mapped{};
        check(ctx->Map(target.staging.Get(),0,D3D11_MAP_READ,0,&mapped),"Read skin surface");
        const size_t pitch=size_t(shot.width)*4;
        for(int i=0;i<shot.height;i++)
            std::memcpy(&target.bytes[i*pitch],static_cast<const uint8_t*>(mapped.pData)+i*mapped.RowPitch,pitch);
        ctx->Unmap(target.staging.Get(),0);
        return target.bytes.data();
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
ID3D11Texture2D* Renderer::drawSurface(const Pose& pose,const Shot& view,int slot) {
    if(!self->ready && (!module || GetTickCount64()<retryAfter || !init(module,useSoftware))) return nullptr;
    try { return self->renderGpu(pose,view,slot).result.Get(); }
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
    return self->look==Look::Whale ? none : self->current().projected;
}
const std::wstring& Renderer::error() const { return self->message; }
bool Renderer::software() const { return self->warp; }

void Renderer::setLook(Look style) { self->look=style; }
void Renderer::releaseExportTarget() {
    self->targets[ExportSlot]=Target{};
}
void Renderer::releaseStudioTargets() {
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
    float x=0,y=0;
    int count=0;
    for(const auto& j:joints) {
        if((j.name=="Pad.R" && clip!=Clip::Right) ||
           (j.name=="Pad.L" && clip!=Clip::Left)) {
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
