#pragma once
#include "renderer.h"
#include <d2d1_1.h>

class Dragon {
    struct Art;
    std::unique_ptr<Art> art;
    std::vector<JointPoint> hands;
public:
    Dragon(ID2D1Factory* factory,ID2D1DeviceContext* canvas,ID2D1StrokeStyle* round);
    ~Dragon();
    void draw(Look look,const Pose& pose,const Shot& shot,int samples);
    const std::vector<JointPoint>& contacts() const { return hands; }
};
