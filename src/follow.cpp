#include "follow.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace {
constexpr double sitAfter=4, dozeAfter=12, sleepAfter=22;
constexpr double doubleClickWindow=.38, wheelBurstWindow=.22;
constexpr double maxStrikeAge=.23;
constexpr float pointerClearanceX=.48f, pointerClearanceY=.56f;

float easing(float elapsed, float timeConstant) {
    return 1.f - std::exp(-elapsed/timeConstant);
}

bool oneShot(Clip clip) {
    switch (clip) {
    case Clip::Wake: case Clip::Left: case Clip::Right: case Clip::Both:
    case Clip::Scroll: case Clip::Meow: case Clip::Spin: case Clip::Tumble:
        return true;
    default:
        return false;
    }
}

bool travelClip(Clip clip) {
    return clip==Clip::Walk || clip==Clip::Run;
}

float smoothStep(double progress) {
    const float t=static_cast<float>(std::clamp(progress, 0., 1.));
    return t*t*(3.f-2.f*t);
}

float phaseAt(Clip clip, double age, Look look) {
    const double phase=age/info(clip).seconds;
    if (isFlat(look) && restIntro(clip)>0 && phase>=1) {
        const double start=restIntro(clip);
        return static_cast<float>(start+std::fmod(phase-1.,1.-start));
    }
    if (oneShot(clip) || clip==Clip::Sit || clip==Clip::Doze)
        return static_cast<float>(std::min(phase, 1.0));
    return static_cast<float>(std::fmod(phase, 1.0));
}

void clearPointer(float& x, float& y, float pointerX, float pointerY,
                  float goalX, float goalY, Region range, float height) {
    const float clearanceX=pointerClearanceX*height, clearanceY=pointerClearanceY*height;
    if (std::abs(x-pointerX)>=clearanceX || std::abs(y-pointerY)>=clearanceY)
        return;

    // Keep the pointer visible while the companion is crossing from one side to the other.
    // In a narrow work area, settle directly on the goal side when the other axis has no clearance.
    if (range.top>pointerY-clearanceY && range.bottom<pointerY+clearanceY &&
        std::abs(goalX-pointerX)>=clearanceX) {
        x=std::clamp(pointerX+(goalX>pointerX ? clearanceX : -clearanceX), range.left, range.right);
        return;
    }
    if (range.left>pointerX-clearanceX && range.right<pointerX+clearanceX &&
        std::abs(goalY-pointerY)>=clearanceY) {
        y=std::clamp(pointerY+(goalY>pointerY ? clearanceY : -clearanceY), range.top, range.bottom);
        return;
    }
    float best=std::numeric_limits<float>::infinity(), bestX=x, bestY=y;
    const auto consider=[&](float destination, float low, float high, float current,
                            float pointer, float goal, bool horizontal) {
        if (destination<low || destination>high)
            return;
        float distance=std::abs(destination-current);
        if ((destination-pointer)*(goal-pointer)<0)
            distance+=.08f*height;
        if (distance<best) {
            best=distance;
            bestX=horizontal ? destination : x;
            bestY=horizontal ? y : destination;
        }
    };
    consider(pointerX-clearanceX, range.left, range.right, x, pointerX, goalX, true);
    consider(pointerX+clearanceX, range.left, range.right, x, pointerX, goalX, true);
    consider(pointerY-clearanceY, range.top, range.bottom, y, pointerY, goalY, false);
    consider(pointerY+clearanceY, range.top, range.bottom, y, pointerY, goalY, false);
    x=bestX;
    y=bestY;
}

float aroundPointer(float current, float goal, float pointer, float clearance, float low, float high) {
    const bool canGoLower=low<=pointer-clearance;
    const bool canGoHigher=high>=pointer+clearance;
    if (canGoLower && (!canGoHigher || current<pointer))
        return std::max(low, pointer-clearance-2.f);
    if (canGoHigher)
        return std::min(high, pointer+clearance+2.f);
    return goal;
}
}

int Follow::Axis::choose(double now, float negativeRoom, float positiveRoom, float offset,
                         float height, int preferred) {
    const float currentRoom=side>0 ? positiveRoom : negativeRoom;
    const float otherRoom=side>0 ? negativeRoom : positiveRoom;
    if (currentRoom<offset-.05f*height && otherRoom>currentRoom+.18f*height) {
        side=-side;
        candidate=0;
    } else if (preferred==-side && otherRoom>=offset+.05f*height) {
        if (candidate!=preferred) {
            candidate=preferred;
            candidateAt=now;
        } else if (now-candidateAt>=.12) {
            side=preferred;
            candidate=0;
        }
    } else {
        candidate=0;
    }
    return side;
}

void Follow::queue(Clip clip, double now, float direction) {
    if (isQuadruped(look_))
        pendingCount_=0;
    // A burst of taps should end with one cheer, not a backlog of cheers.
    if (isFlat(look_) && clip==Clip::Meow && pendingCount_ && pending_[pendingCount_-1].clip==clip) {
        pending_[pendingCount_-1].at=now;
        return;
    }
    if (clip==Clip::Scroll && pendingCount_>0 && pending_[pendingCount_-1].clip==Clip::Scroll) {
        pending_[pendingCount_-1]={clip, now, direction};
        return;
    }
    if (pendingCount_==pending_.size()) {
        std::move(pending_.begin()+1, pending_.end(), pending_.begin());
        --pendingCount_;
    }
    pending_[pendingCount_++]={clip, now, direction};
}

void Follow::discardLeft(double at) {
    const auto end=pending_.begin()+pendingCount_;
    pendingCount_=static_cast<std::size_t>(std::remove_if(pending_.begin(), end,
        [at](const Gesture& gesture) { return gesture.clip==Clip::Left && gesture.at==at; })-pending_.begin());
}

Clip Follow::detectShake(double now, float elapsed, const Pointer& p, float height) {
    const float dx=p.x-raw_.x, dy=p.y-raw_.y;
    const bool moved=std::max(std::abs(dx), std::abs(dy))>=.014f*height;
    if (shake_.axis==0 || now-shake_.lastMotionAt>.24) {
        shake_={};
        if (!moved)
            return Clip::Idle;
        const bool horizontal=std::abs(dx)>=std::abs(dy);
        shake_.axis=horizontal ? 1 : 2;
        shake_.direction=(horizontal ? dx : dy)>0 ? 1 : -1;
        shake_.origin=horizontal ? raw_.x : raw_.y;
        shake_.farthest=horizontal ? p.x : p.y;
        shake_.beganAt=now-elapsed;
        shake_.farthestAt=shake_.lastMotionAt=now;
        return Clip::Idle;
    }
    if (moved)
        shake_.lastMotionAt=now;

    const float position=shake_.axis==1 ? p.x : p.y;
    const float retreat=(shake_.farthest-position)*static_cast<float>(shake_.direction);
    if (retreat<0) {
        shake_.farthest=position;
        shake_.farthestAt=now;
    }
    if (retreat<std::max(4.f, .10f*height))
        return Clip::Idle;

    const float extent=std::abs(shake_.farthest-shake_.origin);
    const double strokeTime=shake_.farthestAt-shake_.beganAt;
    if (extent<std::max(12.f, .20f*height) || strokeTime>.34 || now-shake_.firstTurnAt>.80) {
        shake_.strokes=shake_.strongStrokes=0;
    }
    if (extent>=std::max(12.f, .20f*height) && strokeTime<=.34) {
        if (shake_.strokes==0)
            shake_.firstTurnAt=now;
        ++shake_.strokes;
        if (extent>=.80f*height && extent>=6.25f*height*strokeTime)
            ++shake_.strongStrokes;
    }

    shake_.origin=shake_.farthest;
    shake_.beganAt=shake_.farthestAt;
    shake_.farthest=position;
    shake_.farthestAt=now;
    shake_.direction=-shake_.direction;
    if (shake_.strokes<3)
        return Clip::Idle;

    const Clip gesture=shake_.strongStrokes>=2 ? Clip::Tumble : Clip::Spin;
    shakeReadyAt_=now+info(gesture).seconds+.45;
    shake_={};
    return gesture;
}

void Follow::enter(Clip clip, double now, float direction) {
    Pose& pose=companion_.pose;
    pose.previous=pose.clip;
    pose.previousStrikeSide=pose.strikeSide;
    pose.strikeSide=0;
    previousAt_=clipAt_-phaseOffset_;
    pose.previousPhase=phaseAt(pose.previous, now-previousAt_, look_);
    // Carry the gait cycle across speed changes while starting a fresh blend.
    phaseOffset_=isFlat(look_) && travelClip(pose.previous) && travelClip(clip)
        ? static_cast<double>(pose.previousPhase)*info(clip).seconds : 0;
    clipAt_=now;
    pose.clip=clip;
    pose.phase=0;
    pose.blend=0;
    if (clip==Clip::Scroll)
        pose.direction=direction;
    companion_.entered=true;
}

void Follow::faceTravel(Point displacement, float elapsed, float height, bool snap) {
    Pose& pose=companion_.pose;
    if (snap || !travelClip(pose.clip)) {
        travel_={};
        pose.facing=Facing::Front;
        return;
    }
    if (elapsed<=0)
        return;

    constexpr float minTravelSpeed=.05f;
    const Point measured{displacement.x/(elapsed*height), displacement.y/(elapsed*height)};
    const float speed=std::hypot(measured.x, measured.y);
    const float previousSpeed=std::hypot(travel_.x, travel_.y);
    const float alignment=travel_.x*measured.x+travel_.y*measured.y;
    // Follow a clear reversal immediately. Filter smaller turns and ignore near-stationary drift.
    if (speed<.35f && !travelClip(pose.previous) && pose.blend<.5f) {
        // Start the first step in the input direction while the follower is still
        // settling from its previous move or pinned against a screen edge.
        travel_={velocity_.x/height,velocity_.y/height};
    } else if (previousSpeed<minTravelSpeed || (speed>2*minTravelSpeed && alignment<-.5f*speed*previousSpeed)) {
        travel_=measured;
    } else {
        const float amount=easing(elapsed, .04f);
        travel_.x+=(measured.x-travel_.x)*amount;
        travel_.y+=(measured.y-travel_.y)*amount;
    }
    if (std::hypot(travel_.x, travel_.y)<minTravelSpeed)
        return;

    // Use wider exit angles for vertical and quarter poses to avoid flickering at their boundaries.
    const float x=std::abs(travel_.x);
    const bool left=travel_.x<0;
    const Facing vertical=travel_.y<0 ? Facing::Back : Facing::Front;
    const Facing quarter=left ? Facing::LeftQuarter : Facing::RightQuarter;
    if (x<std::abs(travel_.y)*(pose.facing==vertical ? .46f : .31f))
        pose.facing=vertical;
    else if (travel_.y>x*(pose.facing==quarter ? .44f : .62f))
        pose.facing=quarter;
    else
        pose.facing=left ? Facing::Left : Facing::Right;
}

bool Follow::contactTarget(double now,float& x,float& y,bool incoming) const {
    if(!tracksPress(look_)) return false;
    const bool recovering=aimedStrike(look_,companion_.pose.clip) && now<clipAt_+strikeRelease;
    if(!recovering || now>=clipAt_+strikeHold) {
        for(const auto& strike:strikes_) {
            if(now-strike.at>maxStrikeAge) continue;
            x=strike.target.x;
            y=strike.target.y;
            return true;
        }
        // A fresh press may interrupt recovery once the pad lifts.
        if(incoming || !recovering) return false;
    }
    x=companion_.strikeX;
    y=companion_.strikeY;
    return true;
}

Companion Follow::tick(double now, const Pointer& p, Region bounds, float height, Look look) {
    const bool quadruped=isQuadruped(look);
    const bool aimed=tracksPress(look);
    if (initialized_ && look_!=look && (int(look_)>=humanLookCount || int(look)>=humanLookCount))
        *this=Follow{};
    look_=look;
    height=std::max(1.f, height);
    bounds.right=std::max(bounds.left, bounds.right);
    bounds.bottom=std::max(bounds.top, bounds.bottom);
    const bool first=!initialized_;
    if (first) {
        initialized_=true;
        lastTick_=activeAt_=clipAt_=previousAt_=now;
        movedAt_=now-1;
        raw_=aim_={p.x, p.y};
    }
    const float elapsed=static_cast<float>(now-lastTick_);
    const bool layoutChanged=height!=height_ || bounds.left!=bounds_.left || bounds.top!=bounds_.top ||
                             bounds.right!=bounds_.right || bounds.bottom!=bounds_.bottom;
    const float step=std::hypot(p.x-raw_.x, p.y-raw_.y);
    const float shortSide=std::min(bounds.right-bounds.left, bounds.bottom-bounds.top);
    const bool jumped=step>std::max(5.5f*height, .45f*shortSide) ||
                      (elapsed>.35f && step>.75f*height);
    const bool snap=first || layoutChanged || jumped;
    const bool moved=std::hypot(p.x-aim_.x, p.y-aim_.y)>=std::max(2.f, .018f*height);
    if (moved || snap)
        aim_={p.x, p.y};
    if (moved)
        movedAt_=now;

    const bool synthesizePress=!aimed || !p.rawButtons;
    const bool pressLeft=p.pressLeft || (synthesizePress && p.left && !leftHeld_);
    const bool pressRight=p.pressRight || (synthesizePress && p.right && !rightHeld_);
    const bool pressMiddle=p.pressMiddle || (synthesizePress && p.middle && !middleHeld_);
    const bool active=moved || pressLeft || pressRight || pressMiddle || p.left || p.right || p.middle ||
                      p.wheel!=0 || p.busy;
    if (active)
        activeAt_=now;

    if (snap) {
        bounds_=bounds;
        height_=height;
        velocity_={};
        horizontal_=vertical_={};
        if (quadruped)
            vertical_.side=-1;
        shake_={};
        if (!first)
            clickRecorded_=false;
    } else if (elapsed>0) {
        const float amount=easing(elapsed, .072f);
        const float limit=14.f*height;
        const bool tracking=now-movedAt_<=.10;
        const float vx=tracking ? std::clamp((p.x-raw_.x)/elapsed, -limit, limit) : 0;
        const float vy=tracking ? std::clamp((p.y-raw_.y)/elapsed, -limit, limit) : 0;
        velocity_.x+=(vx-velocity_.x)*amount;
        velocity_.y+=(vy-velocity_.y)*amount;
    }

    const Point pressPoint=aimed && p.hasPressPoint ? Point{p.pressX, p.pressY} : Point{p.x, p.y};
    if (pressLeft || (aimed && p.left && !leftHeld_)) {
        leftOrigin_=pressPoint;
        leftDownAt_=now;
        dragging_=false;
    }
    if (aimed) {
        // Preserve short button chords while preventing a long replay backlog.
        while (!strikes_.empty() && now-strikes_.front().at>maxStrikeAge)
            strikes_.pop_front();
        if (pressLeft) strikes_.push_back({Clip::Left,pressPoint,now});
        if (pressRight) strikes_.push_back({Clip::Right,pressPoint,now});
        if (quadruped && pressMiddle) strikes_.push_back({Clip::Both,pressPoint,now});
    }
    if (!quadruped && pressLeft) {
        if (clickRecorded_ && now-lastClickAt_<=doubleClickWindow &&
            std::hypot(pressPoint.x-lastClick_.x, pressPoint.y-lastClick_.y)<=std::max(5.f, .09f*height)) {
            if(!aimed) discardLeft(lastClickAt_);
            queue(Clip::Meow, now);
            clickRecorded_=false;
        } else {
            if(!aimed) queue(Clip::Left, now);
            lastClick_=pressPoint;
            lastClickAt_=now;
            clickRecorded_=true;
        }
    }
    if (!aimed && pressRight)
        queue(Clip::Right, now);
    if (!quadruped && pressMiddle)
        queue(Clip::Both, now);
    if (p.wheel!=0) {
        const float direction=p.wheel>0 ? 1.f : -1.f;
        if (!wheelRecorded_ || now-lastWheelAt_>wheelBurstWindow || direction!=wheelDirection_)
            queue(Clip::Scroll, now, direction);
        lastWheelAt_=now;
        wheelDirection_=direction;
        wheelRecorded_=true;
    }

    const bool dragStarted=p.left && !dragging_ &&
        std::hypot(p.x-leftOrigin_.x, p.y-leftOrigin_.y)>=std::max(6.f, .085f*height);
    if (dragStarted) {
        dragging_=true;
        clickRecorded_=false;
        if (!aimed)
            discardLeft(leftDownAt_);
        if (isFlat(look) && pendingCount_ && pending_[pendingCount_-1].clip==Clip::Meow)
            --pendingCount_;
    }
    if (!p.left)
        dragging_=false;

    if (snap || now<shakeReadyAt_ || p.busy || p.left || p.right || p.middle ||
        pressLeft || pressRight || pressMiddle || p.wheel!=0) {
        shake_={};
    } else {
        const Clip shake=detectShake(now, elapsed, p, height);
        if (shake!=Clip::Idle)
            queue(shake, now);
    }
    leftHeld_=p.left;
    rightHeld_=p.right;
    middleHeld_=p.middle;
    raw_={p.x, p.y};
    lastTick_=now;

    const float speed=std::hypot(velocity_.x, velocity_.y);
    // Walk even on a slow, deliberate move. Keep stepping as the follower
    // coasts to a stop, but never turn idle cursor noise into a new gait.
    const bool flatMoving=isFlat(look) && !snap &&
        ((now-movedAt_<=.10 && speed>.065f*height) ||
         (gait_!=Clip::Idle && (now-movedAt_<.08 || std::hypot(travel_.x,travel_.y)>.065f)));
    if (speed>(gait_==Clip::Run ? 1.85f : 2.80f)*height)
        gait_=Clip::Run;
    else if (speed>(gait_==Clip::Idle ? .29f : .16f)*height || flatMoving)
        gait_=Clip::Walk;
    else
        gait_=Clip::Idle;

    Pose& pose=companion_.pose;
    companion_.entered=false;
    const double inactive=now-activeAt_;
    const double age=now-clipAt_;
    const bool striking=aimedStrike(look,pose.clip);
    const bool doubleClick=!aimed && pose.clip==Clip::Left && pendingCount_>0 && pending_[0].clip==Clip::Meow;
    if (!strikes_.empty() && (!striking || now>=clipAt_+strikeHold)) {
        companion_.previousX=companion_.strikeX;
        companion_.previousY=companion_.strikeY;
        enter(strikes_.front().clip, now);
        companion_.strikeX=strikes_.front().target.x;
        companion_.strikeY=strikes_.front().target.y;
        strikes_.pop_front();
        if(quadruped) pendingCount_=0;
    } else if (active && (pose.clip==Clip::Sleep || pose.clip==Clip::Doze)) {
        enter(Clip::Wake, now);
    } else if (!oneShot(pose.clip) || age>=info(pose.clip).seconds || doubleClick ||
               (!aimed && dragStarted && pose.clip==Clip::Left) ||
               (striking && age>=strikeRelease &&
                (dragging_ || pendingCount_>0 || (isFlat(look) && gait_!=Clip::Idle)))) {
        const auto end=pending_.begin()+pendingCount_;
        pendingCount_=static_cast<std::size_t>(std::remove_if(pending_.begin(), end,
            [now, quadruped](const Gesture& gesture) { return now-gesture.at>(quadruped ? .35 : 2.65); })-pending_.begin());
        if (pendingCount_>0) {
            const Gesture next=pending_[0];
            std::move(pending_.begin()+1, pending_.begin()+pendingCount_, pending_.begin());
            --pendingCount_;
            enter(next.clip, now, next.direction);
        } else {
            Clip next=gait_;
            if (dragging_)
                next=Clip::Drag;
            else if (p.busy)
                next=Clip::Wait;
            else if (inactive>=sleepAfter)
                next=Clip::Sleep;
            else if (inactive>=dozeAfter)
                next=Clip::Doze;
            else if (inactive>=sitAfter)
                next=Clip::Sit;
            if (next!=pose.clip)
                enter(next, now);
        }
    }

    while (strikes_.size()>2)
        strikes_.pop_front();
    const double clipAge=now-clipAt_;
    pose.phase=phaseAt(pose.clip, clipAge+phaseOffset_, look_);
    pose.previousPhase=phaseAt(pose.previous, now-previousAt_, look_);
    const bool activeStrike=aimedStrike(look,pose.clip);
    const float blendTime=activeStrike ? .025f : oneShot(pose.clip) ? .10f : .17f;
    pose.blend=pose.clip==pose.previous && clipAt_==previousAt_ ? 1.f : smoothStep(clipAge/blendTime);

    companion_.previousWeight=activeStrike && aimedStrike(look,pose.previous)
        ? (1.f-pose.blend)*(1.f-smoothStep((now-previousAt_-strikeHold)/(strikeRelease-strikeHold))) : 0.f;
    const float anchor=activeStrike ? 1.f-smoothStep((clipAge-strikeHold)/(strikeRelease-strikeHold)) : 0.f;
    companion_.strikeWeight=anchor*smoothStep((clipAge-strikeWindup)/(strikeImpact-strikeWindup));
    const Point target{aim_.x+(companion_.strikeX-aim_.x)*anchor,
                       aim_.y+(companion_.strikeY-aim_.y)*anchor};
    const Point pointer{p.x+(companion_.strikeX-p.x)*anchor, p.y+(companion_.strikeY-p.y)*anchor};

    // The sideways roll and larger Paper silhouette extend beyond the upright
    // figure. Leave room up front so entering a gesture never pops it inward.
    const float insetX=std::min(.62f*height, .5f*(bounds.right-bounds.left));
    const float insetY=std::min(.62f*height, .5f*(bounds.bottom-bounds.top));
    const Region range{bounds.left+insetX, bounds.top+insetY,
                       std::max(bounds.left+insetX, bounds.right-insetX),
                       std::max(bounds.top+insetY, bounds.bottom-insetY)};
    const float offsetX=(quadruped ? .50f : .62f)*height, offsetY=(quadruped ? .30f : .62f)*height;
    const float speedX=std::abs(velocity_.x), speedY=std::abs(velocity_.y);
    const int preferX=anchor<1.f && speedX>.85f*height && speedX>=.68f*speedY ? (velocity_.x>0 ? -1 : 1) : 0;
    const int preferY=quadruped ? -1 :
        (speedY>1.20f*height && speedY>=.90f*speedX ? (velocity_.y>0 ? -1 : 1) : 0);
    // Don't cross the pointer on every reversal. The resulting short detour would
    // make a 2D character turn twice. Still switch sides when running out of room.
    const int sideX=horizontal_.choose(now, target.x-range.left, range.right-target.x, offsetX, height, isFlat(look)?0:preferX);
    const int sideY=vertical_.choose(now, target.y-range.top, range.bottom-target.y, offsetY, height, isFlat(look)?0:preferY);
    if (isFlat(look) && activeStrike && companion_.entered)
        pose.strikeSide=-sideX;
    float goalX=std::clamp(target.x+(sideX>0 ? offsetX : -offsetX), range.left, range.right);
    float goalY=std::clamp(target.y+(sideY>0 ? offsetY : -offsetY), range.top, range.bottom);
    clearPointer(goalX, goalY, pointer.x, pointer.y, goalX, goalY, range, height);

    // Use the other axis to get around the pointer when the final position only clears it on one axis.
    const float clearX=pointerClearanceX*height, clearY=pointerClearanceY*height;
    const float offsetFromPointerX=goalX-pointer.x, offsetFromPointerY=goalY-pointer.y;
    if (!snap && std::abs(offsetFromPointerX)>=clearX && std::abs(offsetFromPointerY)<clearY &&
        (companion_.x-pointer.x)*(offsetFromPointerX>0 ? 1.f : -1.f)<clearX) {
        goalY=aroundPointer(companion_.y, goalY, pointer.y, clearY, range.top, range.bottom);
    } else if (!snap && std::abs(offsetFromPointerY)>=clearY && std::abs(offsetFromPointerX)<clearX &&
               (companion_.y-pointer.y)*(offsetFromPointerY>0 ? 1.f : -1.f)<clearY) {
        goalX=aroundPointer(companion_.x, goalX, pointer.x, clearX, range.left, range.right);
    }
    const Point oldPosition{companion_.x, companion_.y};
    const float distance=std::hypot(goalX-companion_.x, goalY-companion_.y);
    const float follow=snap ? 1.f : easing(elapsed, distance>1.6f*height ? .060f : .12f);
    companion_.x=std::clamp(companion_.x+(goalX-companion_.x)*follow, range.left, range.right);
    companion_.y=std::clamp(companion_.y+(goalY-companion_.y)*follow, range.top, range.bottom);
    clearPointer(companion_.x, companion_.y, pointer.x, pointer.y, goalX, goalY, range, height);
    // Offsets and pointer clearance can send the companion against the pointer's direction.
    if (isFlat(look_))
        faceTravel({companion_.x-oldPosition.x, companion_.y-oldPosition.y}, elapsed, height, snap);

    const float attention=pose.clip==Clip::Sleep ? .12f : pose.clip==Clip::Doze ? .45f : 1.f;
    const float gx=attention*std::clamp((target.x-companion_.x)/(.75f*height), -1.f, 1.f);
    const float gy=attention*std::clamp((target.y-companion_.y)/(.85f*height), -1.f, 1.f);
    const float turn=snap ? 1.f : easing(elapsed, .11f);
    pose.gazeX+=(gx-pose.gazeX)*turn;
    pose.gazeY+=(gy-pose.gazeY)*turn;
    if (quadruped) {
        // The right paw swings across the chest in the rig. Turn back toward
        // the viewer for contact when approaching from the other direction,
        // keeping the leading paw outside the torso's flat silhouette.
        const float facing=std::clamp(.98f*pose.gazeX,-.68f,.68f);
        const float reach=activeStrike ? smoothStep(clipAge/strikeImpact)*anchor : 0.f;
        pose.yaw=facing-reach*std::max(0.f,facing-.24f);
    } else {
        pose.yaw+=(.58f*gx-pose.yaw)*turn;
    }
    pose.pitch+=(.23f*gy-pose.pitch)*turn;
    pose.lean+=(std::clamp(velocity_.x/(4.4f*height), -1.f, 1.f)-pose.lean)*turn;

    const bool catchingUp=std::hypot(goalX-companion_.x, goalY-companion_.y)>1.25f;
    if (pose.blend<1 || oneShot(pose.clip) || pose.clip==Clip::Drag || pose.clip==Clip::Walk ||
        pose.clip==Clip::Run || catchingUp || (inactive<.35 && !p.busy))
        companion_.fps=60;
    else if ((pose.clip==Clip::Sit || pose.clip==Clip::Doze) && pose.phase<1)
        companion_.fps=30;
    else if (pose.clip==Clip::Sleep)
        companion_.fps=10;
    else
        companion_.fps=20;
    return companion_;
}
