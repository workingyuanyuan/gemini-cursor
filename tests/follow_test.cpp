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

    Companion tick(double dt=0) {
        now+=dt;
        const Companion result=follow.tick(now, p, bounds, size);
        // The host consumes all edges and wheel deltas after each call.
        p.pressLeft=p.pressRight=p.pressMiddle=false;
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
    clicksAndDragging();
    wheelAndBusy();
    restAndWake();
    shaking(false);
    shaking(true);
    std::cout << "Follow tests passed\n";
}
