#pragma once
#include "motion.h"
#include <windows.h>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11Texture2D;

struct JointPoint { int parent; float x,y,z; std::string name; };
struct Shot {
    int width=0, height=0;
    float size=0; // projected standing character height
    float yaw=0, pitch=0;
    bool sticker=false, effects=true;
};
class Renderer {
public:
    static constexpr int DesktopSlot=0;
    static constexpr int StudioStageSlot=1;
    static constexpr int StudioPreviewSlot=2;
    static constexpr int ExportSlot=3;
    static constexpr int TargetSlotCount=4;

    Renderer();
    ~Renderer();
    bool init(HINSTANCE instance,bool forceSoftware=false);
    const uint8_t* draw(const Pose& pose, const Shot& view, int slot=-1);
    bool exportSheet(const wchar_t* path, const Pose* poses, int count, int columns, const Shot& view);
    // Render directly into caller-owned premultiplied BGRA8 memory.
    // When dirty is non-null, pixels outside *dirty are assumed already zero
    // and *dirty is updated to the written bounding box.
    bool drawInto(const Pose& pose, const Shot& view, uint8_t* dstPixels, size_t dstPitch, RECT* dirty=nullptr);
    ID3D11Texture2D* drawSurface(const Pose& pose, const Shot& view, int slot);
    ID3D11Device* d3dDevice() const;
    ID3D11DeviceContext* d3dContext() const;
    uint64_t deviceGeneration() const;
    bool recover();
    const std::vector<JointPoint>& joints() const;
    const std::wstring& error() const;
    bool software() const;
    void setLook(Look style);
    void releaseStudioTargets();
    void releaseExportTarget();
private:
    HINSTANCE module=nullptr;
    bool useSoftware=false;
    ULONGLONG retryAfter=0;
    uint64_t generation=0;
    struct Impl;
    std::unique_ptr<Impl> self;
};

// Translate the rendered overlay, keeping the paw or hand on the captured point.
void placeStrike(Companion& pet,const std::vector<JointPoint>& joints,float side,float pixelScale,Region bounds);
