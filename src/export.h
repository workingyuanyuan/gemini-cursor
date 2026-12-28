#pragma once
#include <windows.h>
#include <cstdint>
#include <memory>

bool writePng(const wchar_t* path,const uint8_t* pbgra,int w,int h,int stride=0);

class PngWriter {
public:
    PngWriter();
    ~PngWriter();
    bool open(const wchar_t* path,int w,int h);
    bool writeRows(const uint8_t* pbgra,int rows,int stride=0);
    bool finish();
private:
    struct Impl;
    std::unique_ptr<Impl> impl;
};
