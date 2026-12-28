#include "../src/follow.h"

#include <cmath>
#include <cstdlib>
#include <iostream>

namespace {
void require(bool passed, const char* expression, int line) {
    if (passed)
        return;
    std::cerr << "Follow test failed at line " << line << ": " << expression << '\n';
    std::exit(EXIT_FAILURE);
}

#define CHECK(expression) require((expression), #expression, __LINE__)

constexpr float height=128;

struct Simulation {
    Follow follow;
    Pointer p{900, 500};
    Region bounds{0, 0, 1920, 1040};
    float size=height;
    double now=100;
    Look look=Look::Mist;

    Companion tick(double dt=0) {
        now+=dt;
        const Companion result=follow.tick(now, p, bounds, size, look);
        // The host consumes all edges and wheel deltas after each call.
        p.pressLeft=p.pressRight=p.pressMiddle=false;
        p.hasPressPoint=false;
        p.wheel=0;
        CHECK(result.pose.phase>=0 && result.pose.phase<=1);
        CHECK(result.pose.previousPhase>=0 && result.pose.previousPhase<=1);
        CHECK(result.pose.blend>=0 && result.pose.blend<=1);
        CHECK(result.pose.lean>=-1 && result.pose.lean<=1);
        CHECK(result.x>=bounds.left && result.x<=bounds.right);
        CHECK(result.y>=bounds.top && result.y<=bounds.bottom);
        return result;
    }
};

bool near(float observed, float expected, float tolerance=.01f) {
    return std::abs(observed-expected)<=tolerance;
}

void verifyClear(Companion result, const Pointer& pointer, float size) {
    CHECK(std::abs(result.x-pointer.x)>=.48f*size-.002f ||
          std::abs(result.y-pointer.y)>=.56f*size-.002f);
}

void positioning() {
    Simulation sim;
    const auto initial=sim.tick();
    CHECK(initial.pose.clip==Clip::Idle && !initial.entered && initial.pose.blend==1);
    CHECK(near(initial.x-sim.p.x, .62f*height));
    CHECK(near(initial.y-sim.p.y, .62f*height));
    CHECK(initial.pose.yaw<0 && initial.pose.gazeX<0 && initial.pose.pitch<0 && initial.pose.gazeY<0);
    for (int i=0; i<40; ++i) {
        sim.p.x=900+(i%2==0 ? 1.f : -1.f);
        const auto jitter=sim.tick(.016);
        CHECK(jitter.pose.clip==Clip::Idle && !jitter.entered);
        CHECK(near(jitter.x, initial.x) && near(jitter.y, initial.y));
        verifyClear(jitter, sim.p, sim.size);
    }
    CHECK(sim.tick().fps<initial.fps);

    // Each corner has at least one direction that keeps the mouse clear.
    for (const Pointer corner : {Pointer{0, 0}, Pointer{1919, 0}, Pointer{0, 1039}, Pointer{1919, 1039}}) {
        Simulation fromCorner;
        fromCorner.p=corner;
        const auto result=fromCorner.tick();
        CHECK(result.x>=.62f*height && result.x<=1920-.62f*height);
        CHECK(result.y>=.62f*height && result.y<=1040-.62f*height);
        verifyClear(result, fromCorner.p, fromCorner.size);
        fromCorner.p.wheel=-120;
        for(int frame=0;frame<48;++frame) {
            const auto roll=fromCorner.tick(1./60);
            CHECK(roll.pose.clip==Clip::Scroll);
            CHECK(roll.x>=.62f*height && roll.x<=1920-.62f*height);
            CHECK(roll.y>=.62f*height && roll.y<=1040-.62f*height);
        }
    }

    sim.bounds={-2560, -1440, 0, -40};
    sim.p={-2490, -1400};
    sim.size=192;
    const auto switched=sim.tick(.016);
    CHECK(near(switched.x-sim.p.x, .62f*sim.size));
    CHECK(near(switched.y-sim.p.y, .62f*sim.size));
    CHECK(switched.pose.clip==Clip::Idle && switched.pose.lean==0);
    verifyClear(switched, sim.p, sim.size);

    // A narrow work area centers the oversized model within the available space.
    sim.bounds={-91, -64, -1, -4};
    sim.p={-46, -34};
    const auto tiny=sim.tick(.016);
    CHECK(near(tiny.x, -46) && near(tiny.y, -34));

    // A size larger than the work area's height still tracks and clears the pointer horizontally.
    Simulation narrow;
    narrow.bounds={0, 0, 1500, 180};
    narrow.size=192;
    narrow.p={600, 90};
    CHECK(narrow.tick().x>narrow.p.x);
    for (int i=0; i<45; ++i) {
        narrow.p.x+=9;
        verifyClear(narrow.tick(.016), narrow.p, narrow.size);
    }
    auto settled=narrow.tick(1);
    CHECK(near(narrow.p.x-settled.x, .62f*narrow.size, .025f));
    CHECK(settled.pose.clip==Clip::Idle && narrow.tick(.2).fps==20);
}

void locomotion() {
    Simulation sim;
    sim.tick();
    Companion result;
    for (int i=0; i<25; ++i) {
        sim.p.x+=1;
        result=sim.tick(.016);
        verifyClear(result, sim.p, sim.size);
    }
    CHECK(result.pose.clip==Clip::Walk && result.fps==60);
    for (int i=0; i<30; ++i) {
        sim.p.x+=8;
        sim.p.y+=8;
        result=sim.tick(.016);
        verifyClear(result, sim.p, sim.size);
    }
    CHECK(result.pose.clip==Clip::Run && result.fps==60);
    CHECK(result.x<sim.p.x && result.y<sim.p.y && result.pose.lean>.5f);
    CHECK(result.pose.gazeX>0 && result.pose.yaw>0);
    for (int i=0; i<75; ++i)
        result=sim.tick(.016);
    CHECK(result.pose.clip==Clip::Idle && result.fps==20);
    CHECK(near(result.pose.lean, 0));

    sim.p={20, 20};
    result=sim.tick(.016);
    CHECK(near(result.x-sim.p.x, .62f*height));
    verifyClear(result, sim.p, sim.size);
}

void whaleLocomotion() {
    struct Direction { float x, y; Facing facing; };
    const Direction directions[]={
        {-1, 0, Facing::Left}, {1, 0, Facing::Right},
        {0, -1, Facing::Back}, {0, 1, Facing::Front},
        {-1, 1, Facing::LeftQuarter}, {1, 1, Facing::RightQuarter},
        {-1, -1, Facing::Left}, {1, -1, Facing::Right}
    };
    constexpr double frame=1./60;
    for (const auto& direction : directions) {
        for (const float speed : {1.f, 8.f}) {
            Simulation sim;
            sim.look=Look::Whale;
            CHECK(sim.tick().pose.facing==Facing::Front);
            Companion result;
            for (int i=0; i<34; ++i) {
                sim.p.x+=speed*direction.x;
                sim.p.y+=speed*direction.y;
                result=sim.tick(frame);
            }
            CHECK(result.pose.clip==(speed==1.f ? Clip::Walk : Clip::Run));
            CHECK(result.pose.facing==direction.facing);
        }
    }

    Simulation sim;
    sim.look=Look::Whale;
    auto previous=sim.tick();
    bool spedUp=false, slowedDown=false, sawOppositeTravel=false;
    for (int i=0; i<75; ++i) {
        const float dx=i<32 ? -8.f : 8.f;
        sim.p.x+=dx;
        const auto result=sim.tick(frame);
        if ((result.pose.clip==Clip::Walk && previous.pose.clip==Clip::Run) ||
            (result.pose.clip==Clip::Run && previous.pose.clip==Clip::Walk)) {
            CHECK(result.entered && near(result.pose.phase, result.pose.previousPhase));
            spedUp|=result.pose.clip==Clip::Run;
            slowedDown|=result.pose.clip==Clip::Walk;
        }
        if (dx>0 && result.x<previous.x-1 && result.pose.clip!=Clip::Idle) {
            // The companion can backtrack while moving to the other side of the pointer.
            CHECK(result.pose.facing==Facing::Left);
            sawOppositeTravel=true;
        }
        previous=result;
    }
    CHECK(spedUp && slowedDown && sawOppositeTravel);
    CHECK(previous.pose.clip==Clip::Run && previous.pose.facing==Facing::Right);
    sim.p.pressLeft=true;
    auto result=sim.tick(frame);
    CHECK(result.pose.clip==Clip::Left && result.pose.facing==Facing::Front);
    result=sim.tick(1.);
    CHECK(result.pose.clip==Clip::Idle && result.pose.facing==Facing::Front);
    for (int i=0; i<34; ++i) {
        sim.p.x-=8;
        result=sim.tick(frame);
    }
    CHECK(result.pose.clip==Clip::Run && result.pose.facing==Facing::Left);
    sim.size=160;
    result=sim.tick(frame);
    CHECK(result.pose.clip==Clip::Idle && result.pose.facing==Facing::Front);

    // Slow travel still needs a gait at 30 Hz. When the mouse stops, the
    // body must finish catching up before returning to the front-facing pose.
    for(float pixels:{1.f,15.f}) {
        Simulation coast;
        coast.look=Look::Whale;
        coast.tick();
        for(int i=0; i<40; ++i) {
            coast.p.x-=pixels;
            result=coast.tick(1./30);
            if(i>=5) {
                CHECK(result.pose.clip==(pixels==1.f?Clip::Walk:Clip::Run));
                CHECK(result.pose.facing==Facing::Left);
            }
        }
        for(int i=0; i<30 && result.pose.clip!=Clip::Idle; ++i)
            result=coast.tick(1./30);
        CHECK(result.pose.clip==Clip::Idle && result.pose.facing==Facing::Front);
        CHECK(std::abs(result.x-coast.tick(.5).x)<1.5f);
    }

    // A single reversal in open space must not produce a second, spurious turn
    // when the follower changes its offset relative to the pointer.
    Simulation reverse;
    reverse.look=Look::Whale;
    reverse.tick();
    int turns=0;
    Facing facing=Facing::Left;
    for(int i=0; i<80; ++i) {
        reverse.p.x+=i<30 ? -8.f : 8.f;
        result=reverse.tick(frame);
        verifyClear(result, reverse.p, reverse.size);
        CHECK(result.pose.facing==Facing::Left || result.pose.facing==Facing::Right);
        if(result.pose.facing!=facing) ++turns;
        facing=result.pose.facing;
    }
    CHECK(turns==1);

    // The same shallow diagonal jitter keeps the existing pose near the boundary.
    for (const bool quarter : {false, true}) {
        Simulation jitter;
        jitter.look=Look::Whale;
        jitter.tick();
        const Facing expected=quarter ? Facing::RightQuarter : Facing::Right;
        for (int i=0; i<16; ++i) {
            jitter.p.x+=1;
            jitter.p.y+=quarter ? 1.f : 0.f;
            result=jitter.tick(frame);
        }
        CHECK(result.pose.clip==Clip::Walk && result.pose.facing==expected);
        for (int i=0; i<30; ++i) {
            jitter.p.x+=1;
            jitter.p.y+=i%2==0 ? .67f : .39f;
            result=jitter.tick(frame);
            CHECK(result.pose.clip==Clip::Walk && result.pose.facing==expected);
        }
    }
}

void clicksAndDragging() {
    Simulation sim;
    sim.tick();
    sim.p.pressLeft=true;
    auto result=sim.tick(.016);
    CHECK(result.entered && result.pose.clip==Clip::Left);
    CHECK(result.pose.previous==Clip::Idle && result.pose.phase==0 && result.pose.blend==0);
    result=sim.tick(.05);
    CHECK(!result.entered && near(result.pose.phase, .05f/info(Clip::Left).seconds));
    CHECK(near(result.pose.blend, .5f));
    sim.p.pressLeft=true;
    result=sim.tick(.09);
    CHECK(result.entered && result.pose.clip==Clip::Meow && result.pose.previous==Clip::Left);
    CHECK(near(result.pose.previousPhase, .14f/info(Clip::Left).seconds));
    result=sim.tick(.4);
    CHECK(!result.entered && near(result.pose.phase, .4f/info(Clip::Meow).seconds));
    CHECK(result.pose.blend==1);
    CHECK(sim.tick(.81).pose.clip==Clip::Idle);

    sim.p.pressRight=true;
    sim.p.pressMiddle=true;
    CHECK(sim.tick(.015).pose.clip==Clip::Right);
    CHECK(sim.tick(.61).pose.clip==Clip::Both);
    CHECK(sim.tick(.71).pose.clip==Clip::Idle);

    // A quick press survives while another animation is playing.
    sim.p.pressRight=true;
    CHECK(sim.tick(.015).pose.clip==Clip::Right);
    sim.p.pressLeft=true;
    CHECK(sim.tick(.015).pose.clip==Clip::Right);
    CHECK(sim.tick(.610).pose.clip==Clip::Left);

    Simulation drag;
    drag.p.left=true;
    CHECK(drag.tick().pose.clip==Clip::Left);
    CHECK(!drag.tick(.08).entered);
    drag.p.x+=20;
    result=drag.tick(.016);
    CHECK(result.entered && result.pose.clip==Clip::Drag);
    CHECK(!drag.tick(1.1).entered && drag.tick().pose.clip==Clip::Drag);
    drag.p.left=false;
    CHECK(drag.tick(.016).pose.clip==Clip::Idle);
    drag.p.pressLeft=true;
    CHECK(drag.tick(.016).pose.clip==Clip::Left);

    Simulation farClicks;
    farClicks.p.pressLeft=true;
    CHECK(farClicks.tick().pose.clip==Clip::Left);
    farClicks.p.x+=45;
    farClicks.p.pressLeft=true;
    CHECK(farClicks.tick(.15).pose.clip==Clip::Left);
    CHECK(farClicks.tick(.46).pose.clip==Clip::Left);
    CHECK(farClicks.tick(.61).pose.clip==Clip::Idle);
}

void quadrupedPositionAndContact(Look look) {
    Simulation sim;
    sim.look=look;
    sim.p.rawButtons=true;
    const auto resting=sim.tick();
    CHECK(near(resting.x-sim.p.x, .50f*height) && near(resting.y-sim.p.y, -.30f*height));
    verifyClear(resting, sim.p, sim.size);

    // Raw edges own strike entry even if a frame samples the hold before the raw message.
    sim.p.left=true;
    CHECK(sim.tick(.016).pose.clip==Clip::Idle);
    sim.p.pressLeft=true;
    sim.p.hasPressPoint=true;
    sim.p.pressX=sim.p.x;
    sim.p.pressY=sim.p.y;
    sim.p.x+=100;
    sim.p.y+=80;
    auto result=sim.tick(.016);
    CHECK(result.entered && result.pose.clip==Clip::Left && result.pose.phase==0);
    CHECK(near(result.strikeX, 900) && near(result.strikeY, 500));
    CHECK(result.strikeWeight==0);
    const auto windup=sim.tick(.0125);
    CHECK(near(windup.pose.blend, .5f) && windup.strikeWeight==0);
    const auto approach=sim.tick(.028);
    CHECK(approach.pose.clip==Clip::Left && approach.pose.blend==1);
    CHECK(approach.strikeWeight>0 && approach.strikeWeight<1);
    const auto contact=sim.tick(4./60-.0405);
    CHECK(contact.pose.clip==Clip::Left && near(contact.strikeWeight, 1));
    CHECK(near(contact.strikeX, 900) && near(contact.strikeY, 500));
    const auto hold=sim.tick(.099-4./60);
    CHECK(hold.pose.clip==Clip::Left && near(hold.strikeWeight, 1));
    const auto release=sim.tick(.071);
    CHECK(release.pose.clip==Clip::Left && near(release.strikeWeight, .5f));
    result=sim.tick(.071);
    CHECK(result.pose.clip==Clip::Drag && result.strikeWeight==0);
    sim.p.left=false;
    CHECK(sim.tick(.016).pose.clip!=Clip::Left);

    // At the top of the screen the companion has room to stand below the pointer.
    Simulation top;
    top.look=look;
    top.p.y=5;
    CHECK(top.tick().y>top.p.y);
}

void flatClickContact(Look look) {
    for (const bool raw : {false, true}) {
        for (const bool left : {false, true}) {
            Simulation sim;
            sim.look=look;
            sim.p.rawButtons=raw;
            sim.tick();

            const Clip expected=left ? Clip::Left : Clip::Right;
            const float x=sim.p.x, y=sim.p.y;
            bool& held=left ? sim.p.left : sim.p.right;
            held=true;
            if (raw) {
                // A sampled hold can reach the follower before its raw edge.
                CHECK(sim.tick(.016).pose.clip==Clip::Idle);
                sim.p.pressLeft=left;
                sim.p.pressRight=!left;
                sim.p.hasPressPoint=true;
                sim.p.pressX=x;
                sim.p.pressY=y;
                sim.p.x+=100;
                sim.p.y+=80;
            }
            const auto start=sim.tick(.016);
            CHECK(start.entered && start.pose.clip==expected && start.pose.phase==0);
            CHECK(start.pose.facing==Facing::Front && start.strikeWeight==0);
            CHECK(near(start.strikeX, x) && near(start.strikeY, y));
            held=false;
            sim.p.x+=40;
            sim.p.y+=30;

            const auto approach=sim.tick(.04);
            CHECK(approach.pose.clip==expected && approach.strikeWeight>0 && approach.strikeWeight<1);
            const auto contact=sim.tick(strikeImpact-.04);
            CHECK(contact.pose.clip==expected && near(contact.strikeWeight, 1));
            CHECK(near(contact.strikeX, x) && near(contact.strikeY, y));
            const auto hold=sim.tick(strikeHold-strikeImpact);
            CHECK(hold.pose.clip==expected && near(hold.strikeWeight, 1));
            float targetX=0, targetY=0;
            CHECK(sim.follow.contactTarget(sim.now, targetX, targetY));
            CHECK(near(targetX, x) && near(targetY, y));
            const auto release=sim.tick(.07);
            CHECK(release.pose.clip==expected && near(release.strikeWeight, .5f));
            CHECK(sim.follow.contactTarget(sim.now, targetX, targetY));
            CHECK(near(targetX, x) && near(targetY, y));
            CHECK(sim.tick(.07).strikeWeight==0);
            CHECK(!sim.follow.contactTarget(sim.now+.001, targetX, targetY));
        }
    }

    Simulation middle;
    middle.look=look;
    middle.p.pressMiddle=true;
    CHECK(middle.tick().pose.clip==Clip::Both);
    const auto gesture=middle.tick(strikeImpact);
    CHECK(gesture.pose.clip==Clip::Both && gesture.strikeWeight==0);
    float x=0,y=0;
    CHECK(!middle.follow.contactTarget(middle.now, x, y));
}

void dragonLocomotionAndLookSwitch() {
    for (Look look : {Look::DragonGirl, Look::Dragon}) {
        for (float direction : {-1.f, 1.f}) {
            Simulation sim;
            sim.look=look;
            CHECK(sim.tick().pose.clip==Clip::Idle);
            Companion result;
            for (float speed : {1.f, 8.f}) {
                for (int i=0; i<34; ++i) {
                    sim.p.x+=direction*speed;
                    result=sim.tick(1./60);
                    verifyClear(result, sim.p, sim.size);
                }
                CHECK(result.pose.clip==(speed==1.f ? Clip::Walk : Clip::Run));
                if(look==Look::DragonGirl)
                    CHECK(result.pose.facing==(direction<0 ? Facing::Left : Facing::Right));
                else
                    CHECK(direction*result.pose.lean>0);
            }
        }

        for (Look next : {Look::Cat, Look::Whale, Look::Mist,
                          look==Look::Dragon ? Look::DragonGirl : Look::Dragon}) {
            Simulation sim;
            sim.look=look;
            const Clip strike=look==Look::Dragon ? Clip::Both : Clip::Left;
            sim.p.pressMiddle=strike==Clip::Both;
            sim.p.pressLeft=strike==Clip::Left;
            CHECK(sim.tick().pose.clip==strike);
            sim.p.pressRight=true;
            const auto contact=sim.tick(strikeImpact);
            CHECK(contact.pose.clip==strike && near(contact.strikeWeight, 1));

            sim.look=next;
            const auto switched=sim.tick(1./60);
            CHECK(switched.pose.clip==Clip::Idle && switched.pose.blend==1);
            CHECK(switched.strikeWeight==0 && switched.previousWeight==0);
            float x=0,y=0;
            CHECK(!sim.follow.contactTarget(sim.now, x, y));
            CHECK(sim.tick(.3).pose.clip==Clip::Idle);
        }
    }
}

void whaleClickInterruption() {
    Simulation sim;
    sim.look=Look::Whale;
    sim.p.pressLeft=true;
    const float firstX=sim.p.x;
    CHECK(sim.tick().pose.clip==Clip::Left);
    sim.p.x+=24;
    const float secondX=sim.p.x;
    sim.p.pressRight=true;
    CHECK(!sim.tick(.03).entered);
    sim.p.x+=24;
    const auto firstContact=sim.tick(.05);
    CHECK(firstContact.pose.clip==Clip::Left && near(firstContact.strikeWeight, 1));
    CHECK(near(firstContact.strikeX, firstX));
    auto result=sim.tick(.021);
    CHECK(result.entered && result.pose.clip==Clip::Right && result.pose.previous==Clip::Left);
    CHECK(near(result.strikeX, secondX));
    CHECK(near(sim.tick(4./60).strikeWeight, 1));

    // Another right click restarts its animation after protected contact.
    sim.p.pressRight=true;
    result=sim.tick(.04);
    CHECK(result.entered && result.pose.clip==Clip::Right && result.pose.phase==0);
    CHECK(near(result.strikeX, sim.p.x) && near(sim.tick(4./60).strikeWeight, 1));

    Simulation drag;
    drag.look=Look::Whale;
    drag.p.left=true;
    CHECK(drag.tick().pose.clip==Clip::Left);
    drag.p.x+=20;
    result=drag.tick(.08);
    CHECK(result.pose.clip==Clip::Left && near(result.strikeWeight, 1));
    CHECK(drag.tick(.159).pose.clip==Clip::Left);
    result=drag.tick(.002);
    CHECK(result.entered && result.pose.clip==Clip::Drag && result.strikeWeight==0);
    CHECK(!drag.tick(.4).entered && drag.tick().pose.clip==Clip::Drag);
    drag.p.left=false;
    CHECK(drag.tick(.016).pose.clip!=Clip::Drag);
}

void whaleSpecialClicks() {
    Simulation middle;
    middle.look=Look::Whale;
    middle.p.pressMiddle=true;
    CHECK(middle.tick().pose.clip==Clip::Both);
    const auto pose=middle.tick(.08);
    CHECK(pose.pose.clip==Clip::Both && pose.strikeWeight==0);

    Simulation doubleClick;
    doubleClick.look=Look::Whale;
    doubleClick.p.rawButtons=true;
    doubleClick.p.pressLeft=true;
    doubleClick.p.hasPressPoint=true;
    doubleClick.p.pressX=doubleClick.p.x;
    doubleClick.p.pressY=doubleClick.p.y;
    CHECK(doubleClick.tick().pose.clip==Clip::Left);
    CHECK(near(doubleClick.tick(4./60).strikeWeight, 1));
    doubleClick.p.pressLeft=true;
    doubleClick.p.hasPressPoint=true;
    doubleClick.p.x+=35;
    const auto second=doubleClick.tick(.13-4./60);
    CHECK(second.entered && second.pose.clip==Clip::Left && second.pose.phase==0);
    const auto contact=doubleClick.tick(4./60);
    CHECK(contact.pose.clip==Clip::Left && near(contact.strikeWeight, 1));
    CHECK(doubleClick.tick(.239-4./60).pose.clip==Clip::Left);
    const auto cheer=doubleClick.tick(.002);
    CHECK(cheer.entered && cheer.pose.clip==Clip::Meow && cheer.strikeWeight==0);
}

void quadrupedPreemption(Look look) {
    Simulation sim;
    sim.look=look;
    sim.p.rawButtons=true;
    sim.tick();
    CHECK(sim.tick(23).pose.clip==Clip::Sleep);
    sim.p.x+=20;
    CHECK(sim.tick(.05).pose.clip==Clip::Wake);
    sim.p.pressRight=true;
    auto result=sim.tick(.01);
    CHECK(result.entered && result.pose.clip==Clip::Right && result.pose.previous==Clip::Wake);

    // Keep both presses in order through protected contact, including their locations.
    sim.p.pressMiddle=true;
    CHECK(!sim.tick(.03).entered);
    sim.p.pressLeft=true;
    sim.p.x+=25;
    CHECK(!sim.tick(.03).entered);
    result=sim.tick(.041);
    CHECK(result.entered && result.pose.clip==Clip::Both && near(result.strikeX, sim.p.x-25));
    CHECK(result.previousWeight>.99f && near(result.previousX,sim.p.x-25));
    result=sim.tick(.101);
    CHECK(result.entered && result.pose.clip==Clip::Left && near(result.strikeX, sim.p.x));
    sim.p.pressLeft=true;
    result=sim.tick(.12);
    CHECK(result.entered && result.pose.clip==Clip::Left && result.pose.phase==0);
    CHECK(!isStrike(sim.tick(.61).pose.clip));
    sim.p.pressMiddle=true;
    result=sim.tick(.01);
    CHECK(result.entered && result.pose.clip==Clip::Both);

    Simulation flick;
    flick.look=look;
    flick.p.pressLeft=flick.p.pressRight=flick.p.pressMiddle=true;
    flick.p.hasPressPoint=true;
    flick.p.pressX=-650;
    flick.p.pressY=412;
    CHECK(flick.tick().pose.clip==Clip::Left);
    float x=0,y=0;
    CHECK(flick.follow.contactTarget(flick.now+.08,x,y) && x==-650 && y==412);
    CHECK(flick.tick(.105).pose.clip==Clip::Right);
    CHECK(flick.tick(.105).pose.clip==Clip::Both);
    CHECK(flick.follow.contactTarget(flick.now+.08,x,y,true));
    CHECK(flick.follow.contactTarget(flick.now+.15,x,y) && x==-650 && y==412);
    CHECK(!flick.follow.contactTarget(flick.now+.15,x,y,true));
    CHECK(!flick.follow.contactTarget(flick.now+.25,x,y));

    // A delayed timer must skip stale presses for monitor selection as well as playback.
    Simulation stalled;
    stalled.look=look;
    stalled.p.pressLeft=true;
    stalled.tick();
    stalled.p.pressRight=true;
    stalled.tick(.01);
    stalled.p.x=-600;
    stalled.p.pressMiddle=true;
    stalled.tick(.07);
    CHECK(stalled.follow.contactTarget(stalled.now+.19,x,y) && x==-600);
    CHECK(stalled.tick(.19).pose.clip==Clip::Both);

    Simulation burst;
    burst.look=look;
    for (int i=0;i<10;++i) {
        burst.p.pressLeft=true;
        auto tap=burst.tick(.045);
        CHECK(tap.entered && tap.pose.clip==Clip::Left);
        CHECK(near(burst.tick(.075).strikeWeight,1));
    }
    CHECK(burst.tick(.61).pose.clip==Clip::Idle);

    // Finish contact before honouring a wheel step during recovery.
    Simulation wheel;
    wheel.look=look;
    wheel.p.pressMiddle=true;
    CHECK(wheel.tick().pose.clip==Clip::Both);
    wheel.p.wheel=-120;
    CHECK(wheel.tick(.10).pose.clip==Clip::Both);
    result=wheel.tick(.15);
    CHECK(result.entered && result.pose.clip==Clip::Scroll && result.pose.direction==-1);

    Simulation asleep;
    asleep.look=look;
    asleep.tick();
    CHECK(asleep.tick(23).pose.clip==Clip::Sleep);
    asleep.p.pressLeft=true;
    result=asleep.tick(.01);
    CHECK(result.entered && result.pose.clip==Clip::Left && result.pose.previous==Clip::Sleep);
}

void wheelAndBusy() {
    Simulation sim;
    sim.p.wheel=-120;
    auto result=sim.tick();
    CHECK(result.entered && result.pose.clip==Clip::Scroll && result.pose.direction==-1);
    for (int i=0; i<10; ++i) {
        sim.p.wheel=-120;
        result=sim.tick(.07);
        CHECK(!result.entered && result.pose.clip==Clip::Scroll);
    }
    CHECK(sim.tick(.11).pose.clip==Clip::Idle);
    sim.p.wheel=120;
    result=sim.tick(.01);
    CHECK(result.entered && result.pose.clip==Clip::Scroll && result.pose.direction==1);
    sim.p.wheel=-120;
    result=sim.tick(.05);
    CHECK(!result.entered && result.pose.direction==1);
    result=sim.tick(.76);
    CHECK(result.entered && result.pose.clip==Clip::Scroll && result.pose.direction==-1);
    sim.p.busy=true;
    CHECK(sim.tick(.81).pose.clip==Clip::Wait);
    CHECK(sim.tick(30).pose.clip==Clip::Wait);
    sim.p.busy=false;
    CHECK(sim.tick(.016).pose.clip==Clip::Idle);
}

void restAndWake() {
    Simulation whale;
    whale.look=Look::Whale;
    whale.tick();
    CHECK(whale.tick(4.01).pose.clip==Clip::Sit);
    CHECK(near(whale.tick(info(Clip::Sit).seconds*1.5).pose.phase,.68f));
    CHECK(whale.tick(4).pose.clip==Clip::Doze);
    CHECK(near(whale.tick(info(Clip::Doze).seconds*1.5).pose.phase,.70f));
    CHECK(whale.tick(8).pose.clip==Clip::Sleep);
    whale.p.pressLeft=true;
    const auto strike=whale.tick(.1);
    CHECK(strike.entered && strike.pose.clip==Clip::Left && strike.pose.previous==Clip::Sleep);
    CHECK(near(whale.tick(4./60).strikeWeight, 1));

    Simulation whaleMiddle;
    whaleMiddle.look=Look::Whale;
    whaleMiddle.tick();
    CHECK(whaleMiddle.tick(23).pose.clip==Clip::Sleep);
    whaleMiddle.p.pressMiddle=true;
    CHECK(whaleMiddle.tick(.1).pose.clip==Clip::Wake);
    CHECK(whaleMiddle.tick(1.51).pose.clip==Clip::Both);

    Simulation sim;
    sim.tick();
    CHECK(sim.tick(3.99).pose.clip==Clip::Idle);
    auto result=sim.tick(.02);
    CHECK(result.entered && result.pose.clip==Clip::Sit);
    CHECK(near(sim.tick(info(Clip::Sit).seconds+.1).pose.phase, 1));
    result=sim.tick(5);
    CHECK(result.entered && result.pose.clip==Clip::Doze);
    CHECK(near(sim.tick(info(Clip::Doze).seconds+.1).pose.phase, 1));
    result=sim.tick(8);
    CHECK(result.entered && result.pose.clip==Clip::Sleep);
    result=sim.tick(.5);
    CHECK(result.pose.clip==Clip::Sleep && result.fps==10 && !result.entered);
    sim.p.x+=20;
    sim.p.pressMiddle=true;
    result=sim.tick(.1);
    CHECK(result.entered && result.pose.clip==Clip::Wake && result.fps==60);
    CHECK(result.pose.previous==Clip::Sleep && result.pose.phase==0);
    CHECK(sim.tick(.8).pose.clip==Clip::Wake);
    CHECK(sim.tick(.71).pose.clip==Clip::Both);
    CHECK(sim.tick(.71).pose.clip==Clip::Idle);
}

void shaking(bool hard) {
    Simulation sim;
    sim.tick();
    const Clip expected=hard ? Clip::Tumble : Clip::Spin;
    int recognized=0;
    for (int i=0; i<9; ++i) {
        for (int j=0; j<5; ++j) {
            float& coordinate=hard ? sim.p.y : sim.p.x;
            coordinate+=(i%2==0 ? 1.f : -1.f)*(hard ? 27.f : 8.f);
            const auto result=sim.tick(.022);
            if (result.entered && (result.pose.clip==Clip::Tumble || result.pose.clip==Clip::Spin)) {
                CHECK(result.pose.clip==expected);
                ++recognized;
            }
        }
    }
    CHECK(recognized==1);
    CHECK(sim.tick(info(expected).seconds).pose.clip==Clip::Idle);
}
}

int main() {
    positioning();
    locomotion();
    whaleLocomotion();
    clicksAndDragging();
    for (Look look : {Look::Whale, Look::DragonGirl})
        flatClickContact(look);
    dragonLocomotionAndLookSwitch();
    whaleClickInterruption();
    whaleSpecialClicks();
    for (Look look : {Look::Cat, Look::Dragon}) {
        quadrupedPositionAndContact(look);
        quadrupedPreemption(look);
    }
    wheelAndBusy();
    restAndWake();
    shaking(false);
    shaking(true);
    std::cout << "Follow tests passed\n";
}
