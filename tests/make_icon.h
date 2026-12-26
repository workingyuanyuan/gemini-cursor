#pragma once
// A multi-resolution application icon from the very same 3D head as the pet.
#include <array>
#include <cstdio>
#include <vector>
#pragma pack(push,2)
struct IcoHeader { WORD reserved=0,kind=1,count=0; };
struct IcoEntry { BYTE w,h,colors=0,reserved=0; WORD planes=1,bpp=32; DWORD bytes,offset; };
#pragma pack(pop)
inline int makeIcon(Renderer& r,const wchar_t* file) {
    constexpr int sizes[]={16,20,24,32,40,48,64,96,128,256};
    constexpr int count=ARRAYSIZE(sizes);
    IcoHeader header{0,1,count};
    std::array<IcoEntry,count> entries{};
    Pose pose; pose.phase=.125f;
    const auto* image=r.draw(pose,{1024,1024,928,-.04f,.035f,true,false});
    if(!image) return 2;
    std::vector<unsigned char> contents;
    for(int i=0;i<count;i++) {
        int n=sizes[i], bytes=n*n*4, mask=((n+31)/32)*4*n;
        BITMAPINFOHEADER bmp{};
        bmp.biSize=sizeof(bmp); bmp.biWidth=n; bmp.biHeight=2*n;
        bmp.biPlanes=1; bmp.biBitCount=32; bmp.biSizeImage=bytes;
        DWORD length=DWORD(sizeof(bmp)+bytes+mask);
        entries[i]={BYTE(n),BYTE(n),0,0,1,32,length,DWORD(sizeof(header)+sizeof(entries)+contents.size())};
        size_t base=contents.size();
        contents.resize(base+length,0);
        std::memcpy(&contents[base],&bmp,sizeof(bmp));
        auto* pixels=contents.data()+base+sizeof(bmp);
        for(int y=0;y<n;y++) for(int x=0;x<n;x++) {
            int total[4]={},samples=0;
            for(int j=y*580/n;j<(y+1)*580/n;j++) for(int k=x*580/n;k<(x+1)*580/n;k++) {
                auto* q=image+((j+9)*1024+k+222)*4;
                for(int c=0;c<4;c++) total[c]+=q[c];
                ++samples;
            }
            auto* out=pixels+((n-1-y)*n+x)*4;
            out[3]=BYTE(total[3]/samples);
            if(out[3]) for(int c=0;c<3;c++) out[c]=BYTE(std::min(255,total[c]*255/total[3]));
        }
    }
    FILE* stream=nullptr;
    if(_wfopen_s(&stream,file,L"wb")) return 3;
    fwrite(&header,sizeof(header),1,stream);
    fwrite(entries.data(),sizeof(entries),1,stream);
    fwrite(contents.data(),contents.size(),1,stream);
    return fclose(stream);
}
