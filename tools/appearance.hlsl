// Offline only. Run the same material function as the Windows app on the
// bind-pose vertices to give each portable GLB a lighting-independent palette.
#include "../src/shading.hlsl"
ByteAddressBuffer source : register(t2);
RWBuffer<uint> colors : register(u0);

float4 rgba8(uint x) {
    return float4(x&255,(x>>8)&255,(x>>16)&255,x>>24)/255.;
}

[numthreads(64,1,1)]
void bake(uint3 id:SV_DispatchThreadID) {
    uint bytes;
    source.GetDimensions(bytes);
    uint count=bytes/40u;
    if(id.x>=count) return;
    uint offset=id.x*40;
    Fragment f=(Fragment)0;
    f.rest=asfloat(source.Load3(offset));
    f.normal=asfloat(source.Load3(offset+12));
    // Light the rear symmetrically. Keep highlights on the outside of the cap.
    f.normal.z=abs(f.normal.z);
    f.rgba=rgba8(source.Load(offset+24));
    f.ambient=rgba8(source.Load(offset+36)).xy;
    float3 c=paintSurface(f,id.y,640).rgb;
    uint3 rgb=(uint3)round(saturate(c)*255);
    colors[id.y*count+id.x]=rgb.x|(rgb.y<<8)|(rgb.z<<16)|0xff000000;
}
