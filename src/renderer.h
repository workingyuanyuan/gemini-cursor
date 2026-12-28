#pragma once
#include "motion.h"
#include <windows.h>
#include <memory>
#include <string>
#include <vector>

struct JointPoint { int parent; float x,y,z; std::string name; };
struct Shot {
    int width=0, height=0;
    float size=0; // projected standing character height
    float yaw=0, pitch=0;
    bool sticker=false, effects=true;
};
class Renderer {
public:
    Renderer();
    ~Renderer();
    bool init(HINSTANCE instance,bool forceSoftware=false);
    const uint8_t* draw(const Pose& pose, const Shot& view);
    bool exportSheet(const wchar_t* path, const Pose* poses, int count, int columns, const Shot& view);
    // Render directly into caller-owned premultiplied BGRA8 memory.
    // When dirty is non-null, pixels outside *dirty are assumed already zero
    // and *dirty is updated to the written bounding box.
    bool drawInto(const Pose& pose, const Shot& view, uint8_t* dstPixels, size_t dstPitch, RECT* dirty=nullptr);
    const std::vector<JointPoint>& joints() const;
    const std::wstring& error() const;
    bool software() const;
    void setLook(Look style);
    void releaseStudioTargets();
private:
    HINSTANCE module=nullptr;
    bool useSoftware=false;
    ULONGLONG retryAfter=0;
    struct Impl;
    std::unique_ptr<Impl> self;
};

// Translate the rendered overlay, keeping the pressed paw on the captured point.
void placeStrike(Companion& pet,const std::vector<JointPoint>& joints,float side,float pixelScale,Region bounds);
