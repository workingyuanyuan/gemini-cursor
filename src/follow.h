#pragma once
#include "motion.h"
#include <array>
#include <cstddef>
#include <deque>

class Follow {
public:
    // Call once per tick with monotonically increasing seconds, target monitor work area,
    // and nominal standing character height in physical pixels. Can reset via Follow{}.
    Companion tick(double now, const Pointer& p, Region bounds, float height, Look look=Look::Mist);
    // Choose monitor and DPI using the latched press through recovery.
    bool contactTarget(double now,float& x,float& y,bool incoming=false) const;
private:
    struct Point { float x=0, y=0; };
    struct Axis {
        int side=1, candidate=0;
        double candidateAt=0;
        int choose(double now, float negativeRoom, float positiveRoom, float offset, float height, int preferred);
    };
    struct Shake {
        int axis=0, direction=0, strokes=0, strongStrokes=0;
        float origin=0, farthest=0;
        double beganAt=0, farthestAt=0, lastMotionAt=0, firstTurnAt=0;
    };
    struct Gesture { Clip clip; double at; float direction; };
    struct Strike { Clip clip; Point target; double at; };

    void queue(Clip clip, double now, float direction=1);
    void discardLeft(double at);
    Clip detectShake(double now, float elapsed, const Pointer& p, float height);
    void enter(Clip clip, double now, float direction=1);
    void faceTravel(Point displacement, float elapsed, float height, bool snap);

    Companion companion_;
    Region bounds_;
    float height_=0;
    Point raw_, aim_, velocity_, travel_, leftOrigin_, lastClick_;
    double lastTick_=0, activeAt_=0, movedAt_=0, clipAt_=0, previousAt_=0;
    double phaseOffset_=0;
    double lastClickAt_=0, leftDownAt_=0, lastWheelAt_=0, shakeReadyAt_=0;
    float wheelDirection_=1;
    Axis horizontal_, vertical_;
    Shake shake_;
    Clip gait_=Clip::Idle;
    std::array<Gesture, 8> pending_{};
    std::deque<Strike> strikes_;
    std::size_t pendingCount_=0;
    bool initialized_=false, leftHeld_=false, rightHeld_=false, middleHeld_=false;
    Look look_=Look::Mist;
    bool dragging_=false, clickRecorded_=false, wheelRecorded_=false;
};
