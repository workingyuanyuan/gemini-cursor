#pragma once
#include <windows.h>
#include <cstdint>
bool writePng(const wchar_t* path,const uint8_t* pbgra,int w,int h);
