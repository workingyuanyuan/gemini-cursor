#include "renderer.h"
#include "follow.h"
#include <objbase.h>
#include "export.h"
#include <array>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <chrono>
#include <vector>
#include <algorithm>
#include <cmath>
#include "make_icon.h"

bool nearColor(const uint8_t* pixel,int red,int green,int blue,int tolerance) {
    return std::abs(int(pixel[2])-red)<=tolerance &&
           std::abs(int(pixel[1])-green)<=tolerance &&
           std::abs(int(pixel[0])-blue)<=tolerance;
}

int changedPixels(const std::vector<uint8_t>& before,const uint8_t* after) {
    int count=0;
    for(size_t i=0;i<before.size();i+=4) {
        const auto* p=after+i;
        if(std::max(p[3],before[i+3])>=128 &&
           (!nearColor(p,before[i+2],before[i+1],before[i],24) ||
            std::abs(int(p[3])-before[i+3])>24)) ++count;
    }
    return count;
}

// Feed the actual follower into the desktop camera. Test projected pads against
// a latched press after a flick and include the final integer window rounding.
int quadrupedContactAudit(Renderer& r,Look look) {
    r.setLook(look);
    int frames=0;
    float worst=0;
    for(int dpi:{96,144,192}) for(int size:{80,104,128,160,200}) {
        const int h=MulDiv(size,dpi,96),side=2*((17*h+19)/20);
        for(Clip clip:{Clip::Left,Clip::Right,Clip::Both}) {
            Follow follow;
            constexpr Region bounds{-2560,-1440,0,0};
            Pointer p{-1371,-650};
            p.rawButtons=true;
            follow.tick(0,p,bounds,float(h),look);
            // The cursor can already be moving when a queued down edge arrives.
            p.hasPressPoint=true;
            p.pressX=p.x;
            p.pressY=p.y;
            p.x+=58;
            p.y+=21;
            p.pressLeft=clip==Clip::Left;
            p.pressRight=clip==Clip::Right;
            p.pressMiddle=clip==Clip::Both;
            auto first=follow.tick(.1,p,bounds,float(h),look);
            if(!first.entered || first.pose.clip!=clip) return 4;
            p={-1190,-570};
            for(double t:{.067,.083,.099}) {
                auto pet=follow.tick(.1+t,p,bounds,float(h),look);
                if(pet.pose.clip!=clip || pet.strikeWeight<.99f) return 4;
                const auto* image=r.draw(pet.pose,{side,side,float(h),0,.055f,true,true});
                if(!image) return 3;
                placeStrike(pet,r.joints(),float(side),1.f,bounds);
                float x=0,y=0;
                int pads=0;
                for(const auto& j:r.joints()) {
                    if((j.name=="Pad.L" && clip!=Clip::Left) ||
                       (j.name=="Pad.R" && clip!=Clip::Right)) {
                        x+=j.x; y+=j.y; ++pads;
                        if(!(j.x>=0 && j.x<side && j.y>=0 && j.y<side)) return 5;
                        const int u=int(j.x),v=int(j.y);
                        auto pixel=image+4*(v*side+u);
                        if(pixel[3]<240 || (look==Look::Cat && !nearColor(pixel,0x33,0x39,0x92,15))) {
                            fprintf(stderr,"Look %d paw at (%d,%d) in %d px clip %d has RGBA %u,%u,%u,%u\n",
                                    int(look),u,v,h,int(clip),unsigned(pixel[2]),unsigned(pixel[1]),
                                    unsigned(pixel[0]),unsigned(pixel[3]));
                            return 6;
                        }
                    }
                }
                if(pads!=(clip==Clip::Both?2:1)) return 7;
                float dx=std::round(pet.x)-side/2+x/pads+1371;
                float dy=std::round(pet.y)-side/2+y/pads+650;
                worst=std::max(worst,std::hypot(dx,dy));
                ++frames;
            }
        }
    }
    printf("%d strike frames for look %d, max contact error %.3f px\n",frames,int(look),worst);
    return worst>1.f;
}

// Test both possible approach sides, all desktop scales, and both whale expressions.
// Check the rendered hand pixel as well as its projected coordinates.
int flatContactAudit(Renderer& r,Look look) {
    r.setLook(look);
    const int expressions=look==Look::Whale?2:1;
    constexpr Region bounds{-2560,-1440,0,0};
    int frames=0;
    float worst=0;
    for(int dpi:{96,144,192}) for(int size:{80,104,128,160,200}) {
        const int h=MulDiv(size,dpi,96),side=2*((17*h+19)/20);
        for(Clip clip:{Clip::Left,Clip::Right}) for(int dir:{-1,1}) for(int sunny=0;sunny<expressions;++sunny) {
            Follow follow;
            const float x=dir<0 ? -1350.f : -float(h),y=dir<0 ? -770.f : -float(h);
            Pointer p{x,y};
            follow.tick(0,p,bounds,float(h),look);
            p.rawButtons=p.hasPressPoint=true;
            p.pressLeft=clip==Clip::Left;
            p.pressRight=clip==Clip::Right;
            p.pressX=x;
            p.pressY=y;
            p.x-=42;
            p.y+=16;
            auto first=follow.tick(.1,p,bounds,float(h),look);
            if(!first.entered || first.pose.clip!=clip || first.pose.strikeSide!=dir) {
                fprintf(stderr,"Look %d did not start clip %d at %d px on side %d\n",
                        int(look),int(clip),h,dir);
                return 4;
            }
            p={x-120,y-50};
            for(double t:{.067,.083,.099}) {
                auto pet=follow.tick(.1+t,p,bounds,float(h),look);
                pet.pose.sunny=sunny!=0;
                const auto* image=r.draw(pet.pose,{side,side,float(h),0,.055f,true,true});
                if(!image) return 3;
                placeStrike(pet,r.joints(),float(side),1.f,bounds);
                const float localX=x-std::round(pet.x)+side/2,localY=y-std::round(pet.y)+side/2;
                const int u=int(localX),v=int(localY);
                if(u<0 || u>=side || v<0 || v>=side) return 5;
                const auto* pixel=image+4*(v*side+u);
                const bool handColor=look==Look::Whale ? nearColor(pixel,0xfd,0xe5,0xdc,32)
                    : std::min({pixel[0],pixel[1],pixel[2]})>=180;
                if(pixel[3]<240 || !handColor) {
                    fprintf(stderr,"Look %d missed press in clip %d at %d px, side %d, sunny %d, t %.3f\n",
                            int(look),int(clip),h,dir,sunny,t);
                    fprintf(stderr,"Pixel (%d,%d) RGBA %d %d %d %d\n",u,v,pixel[2],pixel[1],pixel[0],pixel[3]);
                    return 6;
                }
                const auto& joints=r.joints();
                const auto hand=std::find_if(joints.begin(),joints.end(),[&](const JointPoint& j) {
                    return j.name==(dir<0?"Hand.L":"Hand.R");
                });
                if(hand==joints.end()) return 7;
                worst=std::max(worst,std::hypot(hand->x-localX,hand->y-localY));
                ++frames;
            }
        }
    }
    // At the work-area boundary, face visibility takes priority over full reach.
    for(float x:{bounds.left,bounds.right-1}) for(float y:{bounds.top,bounds.bottom-1}) {
        Follow follow;
        Pointer p{x,y};
        p.pressRight=true;
        follow.tick(0,p,bounds,128,look);
        p.pressRight=false;
        auto pet=follow.tick(.08,p,bounds,128,look);
        if(!r.draw(pet.pose,{218,218,128,0,0,true,true})) return 3;
        placeStrike(pet,r.joints(),218,1,bounds);
        if(r.joints().size()!=2 || pet.x<bounds.left+67 || pet.x>bounds.right-67 ||
           pet.y<bounds.top+67 || pet.y>bounds.bottom-67) {
            fprintf(stderr,"Look %d left the work area at corner (%g,%g)\n",int(look),x,y);
            return 8;
        }
        if(look==Look::Whale && (std::abs(pet.x-x)>68 || std::abs(pet.y-y)>68)) return 8;
    }
    printf("%d strike frames for look %d, max contact error %.3f px\n",frames,int(look),worst);
    return worst>1.f;
}

int allContactAudits(Renderer& r) {
    bool failed=false;
    for(Look look:{Look::Cat,Look::Dragon})
        failed|=quadrupedContactAudit(r,look)!=0;
    for(Look look:{Look::Whale,Look::DragonGirl})
        failed|=flatContactAudit(r,look)!=0;
    return failed;
}

int catAppearanceAudit(Renderer& r) {
    r.setLook(Look::Cat);
    Pose pose;
    pose.phase=poster(pose.clip,Look::Cat);
    constexpr float degree=.01745329252f;
    bool failed=false;
    for(int size:{80,128}) {
        const int side=2*((17*size+19)/20);
        auto pixel=r.draw(pose,{side,side,float(size),-39*degree,4*degree,true,true});
        if(!pixel) return 3;
        int opaque=0,indigo=0,pink=0,gold=0,star=0,tail=0,tailTip=0,unexpected=0;
        for(int y=0;y<side;++y) for(int x=0;x<side;++x,pixel+=4) {
            // Skip the translucent shadow and the antialiased silhouette edge.
            if(pixel[3]!=255) continue;
            ++opaque;
            if(nearColor(pixel,0x33,0x39,0x92,8)) ++indigo;
            if(nearColor(pixel,0xff,0x89,0xc5,30)) ++pink;
            if(nearColor(pixel,0xff,0xd1,0x5a,30)) ++gold;
            // The star has indigo on both sides. Ignore the white keyline.
            const int dx=size/17;
            if(y<side/2 && x>=dx && x+dx<side && nearColor(pixel,255,255,255,28) &&
               nearColor(pixel-4*dx,0x33,0x39,0x92,15) &&
               nearColor(pixel+4*dx,0x33,0x39,0x92,15)) ++star;
            if(nearColor(pixel,0x7a,0x62,0xc8,15)) ++tail;
            if(nearColor(pixel,0xc1,0x8b,0xff,23)) ++tailTip;
            // Solid colors and their antialiased blends stay above these dark limits.
            if(pixel[2]<38 || pixel[1]<44 || pixel[0]<78 || pixel[1]>pixel[2]+18) ++unexpected;
        }
        printf("%d px cat: %d/%d indigo, %d pink, %d gold, %d star, %d tail, %d violet tip, %d unexpected\n",
               size,indigo,opaque,pink,gold,star,tail,tailTip,unexpected);
        failed|=indigo*3<opaque*2 || pink<2 || gold<2 || !star || !tail || !tailTip || unexpected>opaque/50;
    }
    return failed;
}

bool sunnyPoseAudit(Renderer& r,Pose pose) {
    constexpr int size=160,side=2*((17*size+19)/20);
    const Shot shot{side,side,float(size),0,.055f,true,false};
    auto chestSkin=[&](const uint8_t* px,int x0,int x1) {
        int count=0;
        for(int y=159;y<172;++y) for(int x=x0;x<x1;++x) {
            const auto* p=px+4*(y*side+x);
            if(p[3]>=240 && p[2]>=210 && p[2]>=p[1]+12 && p[1]>=140 && p[0]>=120) ++count;
        }
        return count;
    };
    const auto* px=r.draw(pose,shot);
    if(!px) return false;
    const int leftSleeve=chestSkin(px,109,126),rightSleeve=chestSkin(px,139,156);

    // Use the smile to register the head turn and the forward-facing eye
    // whites to establish each iris's horizontal limits.
    pose.sunny=true;
    float offsets[2][3]{},eyeLeft[2]{},eyeRight[2]{};
    for(int gaze:{0,-1,1}) {
        pose.gazeX=float(gaze);
        px=r.draw(pose,shot);
        if(!px) return false;
        if(gaze==0 && (chestSkin(px,109,126)-leftSleeve<20 || chestSkin(px,139,156)-rightSleeve<20)) {
            fprintf(stderr,"Sunny pose should show both hands at the chest\n");
            return false;
        }
        int mouthPixels=0,mouthX=0;
        for(int y=139;y<150;++y) for(int x=124;x<141;++x) {
            const auto* p=px+4*(y*side+x);
            if(p[3]>=240 && p[2]>=115 && p[1]>=45 && p[2]>=p[1]+55 && p[2]>=p[0]+45) {
                ++mouthPixels;
                mouthX+=x;
            }
        }
        if(!mouthPixels) return false;
        const float faceX=float(mouthX)/mouthPixels;
        for(int eye:{0,1}) {
            int irisPixels=0,irisX=0,irisLeft=side,irisRight=0,whiteLeft=side,whiteRight=0;
            for(int y=126;y<141;++y) for(int x=eye?134:102;x<(eye?165:130);++x) {
                const auto* p=px+4*(y*side+x);
                if(p[3]<240) continue;
                if(std::min({p[0],p[1],p[2]})>=245) {
                    whiteLeft=std::min(whiteLeft,x);
                    whiteRight=std::max(whiteRight,x);
                }
                if(p[1]>=p[2]+36 && p[0]>=p[1]+24) {
                    ++irisPixels;
                    irisX+=x;
                    irisLeft=std::min(irisLeft,x);
                    irisRight=std::max(irisRight,x);
                }
            }
            if(gaze==0) {
                eyeLeft[eye]=whiteLeft-faceX+1;
                eyeRight[eye]=whiteRight-faceX-1;
            }
            const float margin=gaze==0?0.f:3.f;
            if(irisPixels<20 || irisLeft-faceX<eyeLeft[eye]-margin || irisRight-faceX>eyeRight[eye]+margin) {
                fprintf(stderr,"Sunny iris %d should sit inside the eye at gaze %d\n",eye+1,gaze);
                return false;
            }
            offsets[eye][gaze+1]=float(irisX)/irisPixels-faceX;
        }
    }
    for(const auto& eye:offsets) {
        if(eye[1]-eye[0]<.5f || eye[2]-eye[1]<.5f) {
            fprintf(stderr,"Sunny iris should follow horizontal gaze (offsets %.2f, %.2f, %.2f)\n",
                    eye[0],eye[1],eye[2]);
            return false;
        }
    }
    return true;
}

int whaleAudit(Renderer& r) {
    static_assert(int(Look::Whale)==5);
    constexpr int size=80,side=2*((17*size+19)/20),bytes=side*side*4;
    Shot shot{side,side,float(size),0,.055f,true,false};
    Pose idle;
    idle.phase=poster(Clip::Idle,Look::Whale);
    auto draw=[&](const Pose& pose) {
        auto px=r.draw(pose,shot);
        if(!px) fprintf(stderr,"80 px render failed: %ls\n",r.error().c_str());
        return px;
    };
    // Reuse the desktop render target across the 3D -> 2D -> 3D switch.
    r.setLook(Look::Cat);
    const auto* px=draw(idle);
    if(!px) return 3;
    const auto joints=r.joints().size();
    const std::vector<uint8_t> cat(px,px+bytes);
    r.setLook(Look::Whale);
    bool staleJoints=!r.joints().empty();
    shot.sticker=false;
    px=draw(idle);
    if(!px) return 3;
    const std::vector<uint8_t> plain(px,px+bytes);
    shot.sticker=true;
    px=draw(idle);
    if(!px) return 3;
    staleJoints|=!r.joints().empty();

    int opaque=0,blue=0,skin=0,rim=0,invalid=0,edge=0;
    for(int y=0;y<side;++y) for(int x=0;x<side;++x,px+=4) {
        const int a=px[3],b=px[0],g=px[1],red=px[2];
        if(a<std::max({b,g,red})) ++invalid;
        if(a>10 && (x==0 || y==0 || x==side-1 || y==side-1)) ++edge;
        if(a>=128 && plain[4*(y*side+x)+3]<32 && nearColor(px,a,a,a,12)) ++rim;
        if(a<240) continue;
        ++opaque;
        if(b>=red+30 && b>=g+20) ++blue;
        if(red>=210 && red>=g+12 && g>=140 && b>=120) ++skin;
    }

    Pose point;
    point.clip=Clip::Right;
    px=draw(point);
    if(!px) return 3;
    const std::vector<uint8_t> leadIn(px,px+bytes);
    point.phase=.35f;
    px=draw(point);
    if(!px) return 3;
    const int motion=changedPixels(leadIn,px);

    Pose look=idle;
    look.gazeX=-1.f;
    px=draw(look);
    if(!px) return 3;
    const std::vector<uint8_t> left(px,px+bytes);
    look.gazeX=1.f;
    px=draw(look);
    if(!px) return 3;
    const int gaze=changedPixels(left,px);
    staleJoints|=!r.joints().empty();

    // Compare at the smallest desktop size and switch back on the same target.
    shot.sticker=false;
    Pose sunny=idle;
    sunny.sunny=true;
    px=draw(sunny);
    if(!px) return 3;
    const int expression=changedPixels(plain,px);
    const std::vector<uint8_t> smiling(px,px+bytes);
    sunny.gazeX=-1.f;
    px=draw(sunny);
    if(!px || changedPixels(smiling,px)<32 || expression<60) {
        fprintf(stderr,"Sunny expression or gaze missing at 80 px (%d pixels changed)\n",expression);
        return 5;
    }
    px=draw(idle);
    if(!px || !std::equal(plain.begin(),plain.end(),px)) return 5;
    if(!sunnyPoseAudit(r,idle)) return 5;
    shot.sticker=true;
    auto hasSmile=[&](Pose pose) {
        auto original=draw(pose);
        if(!original) return false;
        const std::vector<uint8_t> before(original,original+bytes);
        pose.sunny=true;
        auto after=draw(pose);
        return after && changedPixels(before,after)>=3;
    };
    for(float phase:{.15f,.22f}) {
        Pose spin;
        spin.clip=Clip::Spin;
        spin.phase=phase;
        if(!hasSmile(spin)) {
            fprintf(stderr,"Smile missing during spin at %.2f\n",phase);
            return 5;
        }
    }

    // The face should move to the leading side. Identical front-facing
    // frames would pass a clipping audit even when travel was sideways.
    for(Clip clip:{Clip::Walk,Clip::Run}) {
        Pose gait;
        gait.clip=clip;
        gait.phase=.25f;
        for(Facing facing:{Facing::Left,Facing::Right,Facing::LeftQuarter,Facing::RightQuarter}) {
            gait.facing=facing;
            if(!hasSmile(gait)) {
                fprintf(stderr,"Smile missing in clip %d facing %d\n",int(clip),int(facing));
                return 5;
            }
        }
        for(Facing facing:{Facing::Left,Facing::Right,Facing::Back}) {
            gait.facing=facing;
            px=draw(gait);
            if(!px) return 3;
            int cheeks=0,offset=0;
            for(int y=side/2-20;y<side/2+6;++y) for(int x=0;x<side;++x) {
                const auto* p=px+4*(y*side+x);
                if(p[3]>240 && p[2]>210 && p[2]>p[1]+12 && p[1]>140 && p[0]>120) {
                    ++cheeks;
                    offset+=x-side/2;
                }
            }
            const int sign=facing==Facing::Left?-1:1;
            if(facing==Facing::Back ? cheeks>3 : (cheeks<25 || sign*offset<cheeks*4)) {
                fprintf(stderr,"Wrong whale heading in clip %d facing %d: %d cheek pixels, offset %d\n",
                        int(clip),int(facing),cheeks,offset);
                return 5;
            }
        }
    }

    r.setLook(Look::Cat);
    px=draw(idle);
    if(!px) return 3;
    const bool restored=joints>0 && r.joints().size()==joints && std::equal(cat.begin(),cat.end(),px);
    printf("80 px whale: %d opaque, %d blue, %d skin, %d rim, %d edge, %d non-premultiplied, "
           "%d motion and %d gaze pixels, stale joints %d, 3D restored %d\n",
           opaque,blue,skin,rim,edge,invalid,motion,gaze,int(staleJoints),int(restored));
    return opaque<size*size/6 || blue<opaque/5 || skin<opaque/100 || rim<size/2 ||
           edge || invalid || motion<32 || gaze<32 || staleJoints || !restored;
}

int dragonGirlAudit(Renderer& r) {
    constexpr auto look=Look::DragonGirl;
    constexpr int size=128,side=2*((17*size+19)/20),bytes=side*side*4;
    const Shot shot{side,side,float(size),0,.055f,false,false};
    auto draw=[&](const Pose& pose) { return r.draw(pose,shot,Renderer::DesktopSlot); };
    Pose idle;
    idle.facing=Facing::Front;
    r.setLook(look);
    const auto* px=draw(idle);
    if(!px) return 3;
    const std::vector<uint8_t> resting(px,px+bytes);
    bool failed=false;
    int opaque=0,white=0,lavender=0,plum=0;
    for(int i=0;i<bytes;i+=4) {
        const int b=px[i],g=px[i+1],red=px[i+2];
        if(px[i+3]<240) continue;
        ++opaque;
        if(std::min({b,g,red})>=224) ++white;
        if(b>=g+15 && g>=125) ++lavender;
        if(b>=g+12 && g<125) ++plum;
    }
    failed|=opaque<size*size/10 || white<opaque/6 || lavender<16 || plum<16 || !r.joints().empty();

    // Compare opposite wing beats with identical body bob. Restrict the
    // sample to the outer wing so a nod or blink cannot satisfy this test.
    Pose animated=idle;
    animated.phase=.125f;
    px=draw(animated);
    if(!px) return 3;
    const std::vector<uint8_t> raised(px,px+bytes);
    animated.phase=.375f;
    px=draw(animated);
    if(!px) return 3;
    int wingMotion=0,tailMotion=0;
    for(int y=side/2+size/12;y<side/2+size/3;++y) for(int x=0;x<side/2-size/3;++x) {
        const int i=4*(y*side+x)+3;
        if(std::abs(int(raised[i])-px[i])>=128) ++wingMotion;
    }
    animated.phase=.75f;
    px=draw(animated);
    if(!px) return 3;
    for(int y=side/2+size/3;y<side;++y) for(int x=side/2+size/4;x<side;++x) {
        const int i=4*(y*side+x)+3;
        if(std::abs(int(resting[i])-px[i])>=128) ++tailMotion;
    }
    failed|=wingMotion<12 || tailMotion<8;

    Pose gaze=idle;
    gaze.gazeX=-1;
    px=draw(gaze);
    if(!px) return 3;
    const std::vector<uint8_t> lookingLeft(px,px+bytes);
    gaze.gazeX=1;
    px=draw(gaze);
    if(!px) return 3;
    const int gazeMotion=changedPixels(lookingLeft,px);
    failed|=gazeMotion<12;

    for(Clip clip:{Clip::Walk,Clip::Run}) {
        Pose gait;
        gait.clip=clip;
        gait.phase=.26f;
        gait.facing=Facing::Left;
        px=draw(gait);
        if(!px) return 3;
        const std::vector<uint8_t> left(px,px+bytes);
        gait.facing=Facing::Right;
        px=draw(gait);
        if(!px) return 3;
        const int turn=changedPixels(left,px);
        const std::vector<uint8_t> right(px,px+bytes);
        gait.phase=.73f;
        px=draw(gait);
        if(!px) return 3;
        const int steps=changedPixels(right,px);
        // The inner ears are also pink. Measure only the central face
        // and verify the same region actually contains blush from the front.
        for(auto facing:{Facing::Front,Facing::Back}) {
            gait.facing=facing;
            px=draw(gait);
            if(!px) return 3;
            int blush=0;
            for(int y=side/2-size/6;y<side/2+size/6;++y)
                for(int x=side/2-size/5;x<side/2+size/5;++x)
                    if(nearColor(px+4*(y*side+x),255,186,185,12)) ++blush;
            if((blush>3)!=(facing==Facing::Front)) {
                fprintf(stderr,"Look %d clip %d facing %d: %d cheek pixels\n",
                        int(look),int(clip),int(facing),blush);
                failed=true;
            }
        }
        if(turn<size || steps<size) {
            fprintf(stderr,"Look %d clip %d: %d pixels changed on turning, %d on stepping\n",
                    int(look),int(clip),turn,steps);
            failed=true;
        }
    }
    printf("%d px dragon look %d: %d opaque, %d white, %d lavender, %d plum, "
           "%d wing, %d tail and %d gaze pixels changed\n",size,int(look),opaque,white,lavender,plum,
           wingMotion,tailMotion,gazeMotion);
    return failed;
}

int dragonAudit(Renderer& r) {
    static_assert(int(Look::DragonGirl)==6 && int(Look::Dragon)==7);
    constexpr int size=128,side=2*((17*size+19)/20),bytes=side*side*4;
    constexpr float degree=.01745329252f;
    const Shot shot{side,side,float(size),-19*degree,.055f,false,false};
    auto draw=[&](const Pose& pose) { return r.draw(pose,shot,Renderer::DesktopSlot); };
    Pose idle;
    r.setLook(Look::Cat);
    const auto* px=draw(idle);
    if(!px) return 3;
    const auto catJoints=r.joints();
    const std::vector<uint8_t> cat(px,px+bytes);

    r.setLook(Look::Dragon);
    px=draw(idle);
    if(!px) return 3;
    const auto resting=r.joints();
    const auto jointIndex=[&](const char* name) {
        const auto joint=std::find_if(resting.begin(),resting.end(),[&](const JointPoint& point) {
            return point.name==name;
        });
        return joint==resting.end() ? -1 : int(joint-resting.begin());
    };
    if(catJoints.empty() || resting.size()!=catJoints.size()+4) {
        fprintf(stderr,"Unexpected dragon rig size (%zu dragon joints, %zu cat joints)\n",
                resting.size(),catJoints.size());
        return 5;
    }
    for(const auto& joint:catJoints) {
        if(jointIndex(joint.name.c_str())<0) {
            fprintf(stderr,"Dragon rig is missing %s\n",joint.name.c_str());
            return 5;
        }
    }
    const int head=jointIndex("Head"),chest=jointIndex("Chest");
    const int leftWing=jointIndex("Wing.L"),rightWing=jointIndex("Wing.R");
    const int leftTip=jointIndex("WingTip.L"),rightTip=jointIndex("WingTip.R");
    if(head<0 || chest<0 || leftWing<0 || rightWing<0 || leftTip<0 || rightTip<0 ||
       resting[leftWing].parent!=chest || resting[rightWing].parent!=chest ||
       resting[leftTip].parent!=leftWing || resting[rightTip].parent!=rightWing) {
        fprintf(stderr,"Dragon rig is missing the wing chains from the chest\n");
        return 5;
    }

    const int leftEye=jointIndex("Eye.L"),rightEye=jointIndex("Eye.R");
    const int tail=jointIndex("Tail"),tailTip=jointIndex("Tail.5");
    if(leftEye<0 || rightEye<0 || tail<0 || tailTip<0) return 5;
    const std::vector<uint8_t> dragon(px,px+bytes);
    int opaque=0,white=0,lavender=0,purpleEyes=0;
    const auto& left=resting[leftEye];
    const auto& right=resting[rightEye];
    for(int y=0;y<side;++y) for(int x=0;x<side;++x,px+=4) {
        const int b=px[0],g=px[1],red=px[2];
        if(px[3]<240) continue;
        ++opaque;
        if(std::min({b,g,red})>=224) ++white;
        if(b>=g+15 && g>=135 && red>=g) ++lavender;
        if(b>=g+20 && red>=g+10 && g<145 &&
           (std::hypot(x-left.x,y-left.y)<size/9.f ||
            std::hypot(x-right.x,y-right.y)<size/9.f)) ++purpleEyes;
    }
    bool failed=opaque<size*size/10 || white<opaque/5 || lavender<16 || purpleEyes<8;

    for(int h:{80,size}) {
        const int frontSide=2*((17*h+19)/20);
        const Shot front{frontSide,frontSide,float(h),0,0,false,false};
        px=r.draw(idle,front,Renderer::DesktopSlot);
        if(!px) return 3;
        const auto& joints=r.joints();
        const int center=int(joints[chest].x);
        const auto solid=[&](int x,int y) {
            return x>=0 && x<frontSide && y>=0 && y<frontSide && px[4*(y*frontSide+x)+3]>=128;
        };
        const auto span=[&](int y) {
            if(!solid(center,y)) return 0;
            int first=center,last=center;
            while(first>0 && solid(first-1,y)) --first;
            while(last+1<frontSide && solid(last+1,y)) ++last;
            return last-first+1;
        };
        // The front camera uses .95 of the standing scale. Measure continuous
        // spans through the body axis so detached wing edges do not count.
        const float scale=.95f*h/820.f;
        const auto row=[&](float offset) { return int(std::lround(joints[chest].y+offset*scale)); };
        const int cheeks=int((joints[leftEye].y+joints[rightEye].y)*.5f);
        const int shoulders=row(19);
        const int neckTop=row(-88),neckBottom=row(-49);
        int neckWidth=frontSide;
        bool connected=true;
        for(int y=cheeks;y<=shoulders;++y) {
            connected&=solid(center,y);
            if(y>=neckTop && y<=neckBottom) neckWidth=std::min(neckWidth,span(y));
        }
        const int cheekWidth=span(cheeks),shoulderWidth=span(shoulders);
        if(!connected || neckWidth<h/16 || 5*neckWidth>=4*std::min(cheekWidth,shoulderWidth)) {
            fprintf(stderr,"%d px dragon front: cheeks %d, neck %d, shoulders %d, connected %d\n",
                    h,cheekWidth,neckWidth,shoulderWidth,int(connected));
            failed=true;
        }

        for(Clip clip:{Clip::Meow,Clip::Sit}) {
            Pose gesture=idle;
            gesture.clip=clip;
            gesture.phase=.4f;
            px=r.draw(gesture,front,Renderer::DesktopSlot);
            if(!px) return 3;
            const auto& skull=r.joints()[head];
            const auto& torso=r.joints()[chest];
            for(int step=0;step<=h/4;++step) {
                const float t=float(step)/(h/4);
                const int x=int(skull.x+t*(torso.x-skull.x));
                const int y=int(skull.y+t*(torso.y-skull.y));
                if(solid(x,y)) continue;
                fprintf(stderr,"%d px dragon clip %d has a head-to-chest gap at (%d,%d)\n",
                        h,int(clip),x,y);
                failed=true;
                break;
            }
        }
    }

    // Measure each appendage relative to its own base so a body bob alone cannot pass.
    const int tip[]={leftTip,rightTip,tailTip};
    const int base[]={leftWing,rightWing,tail};
    std::array<float,3> motion{};
    for(int frame=1;frame<8;++frame) {
        Pose flap=idle;
        flap.phase=frame/8.f;
        if(!draw(flap)) return 3;
        const auto& joints=r.joints();
        if(joints.size()!=resting.size()) return 5;
        for(size_t i=0;i<motion.size();++i) {
            const auto& a=joints[tip[i]];
            const auto& b=joints[base[i]];
            const auto& firstA=resting[tip[i]];
            const auto& firstB=resting[base[i]];
            const float dx=(a.x-b.x)-(firstA.x-firstB.x);
            const float dy=(a.y-b.y)-(firstA.y-firstB.y);
            motion[i]=std::max(motion[i],std::hypot(dx,dy));
        }
    }
    failed|=motion[0]<2 || motion[1]<2 || motion[2]<2;

    r.setLook(Look::DragonGirl);
    failed|=!r.joints().empty();
    px=draw(idle);
    if(!px) return 3;
    failed|=!r.joints().empty() || changedPixels(dragon,px)<size*size/12;
    r.setLook(Look::Dragon);
    px=draw(idle);
    if(!px) return 3;
    failed|=r.joints().size()!=resting.size() || !std::equal(dragon.begin(),dragon.end(),px);
    r.setLook(Look::Cat);
    px=draw(idle);
    if(!px) return 3;
    failed|=r.joints().size()!=catJoints.size() || !std::equal(cat.begin(),cat.end(),px);

    printf("%d px dragon: %d opaque, %d white, %d lavender, %d purple eye pixels, "
           "wing tips moved %.1f and %.1f px, tail moved %.1f px\n",
           size,opaque,white,lavender,purpleEyes,motion[0],motion[1],motion[2]);
    return failed;
}

// Exercise the entire raster pipeline, including the transparent fringe.  Check
// every frame at the UI export rate and extreme views or poses at regular intervals.
int audit(Renderer& r,int stride) {
    constexpr int side=168;
    int total=0,clipped=0,empty=0,invalid=0;
    for(int i=0;i<clipCount;++i) {
        int worst=side,style=0,frame=0,view=0;
        int n=int(std::round(30*clips[i].seconds));
        for(int j=0;j<=lookCount;++j) {
            const bool sunny=j==lookCount;
            const Look look=sunny?Look::Whale:Look(j);
            r.setLook(look);
            const bool flat=isFlat(look);
            const bool travel=flat && (Clip(i)==Clip::Walk || Clip(i)==Clip::Run);
            const bool quadruped=isQuadruped(look);
            const int views=travel?6:flat?3:quadruped?10:9;
            for(int k=0;k<n;k+=stride) {
                Pose pose;pose.clip=Clip(i);pose.phase=float(k)/n;
                pose.sunny=sunny;
                for(int q=0;q<views;++q) {
                    if(q && !travel && k%(stride*6)!=0 && !(quadruped && isStrike(pose.clip))) break;
                    if(travel) pose.facing=Facing(q);
                    if(flat && q) {
                        pose.gazeX=pose.lean=pose.direction=q==1?-1.f:1.f;
                        pose.gazeY=-pose.gazeX;
                    }
                    constexpr float yaw[]={-8,35,-68,110,178,0,-18,-120,156,-39};
                    constexpr float tilt[]={4,30,-18,30,-18,30,30,30,30,4};
                    constexpr float degree=.01745329252f;
                    auto px=r.draw(pose,{side,side,side*.82f,degree*yaw[q],degree*tilt[q],false,true});
                    if(!px) {
                        fprintf(stderr,"Clip %d, style %d, frame %d, view %d: %ls\n",i,j,k,q,r.error().c_str());
                        return 3;
                    }
                    int pad=side;
                    for(int y=0;y<side;++y) for(int x=0;x<side;++x,px+=4) {
                        if(px[3]<std::max({px[0],px[1],px[2]})) ++invalid;
                        if(px[3]>10) pad=std::min({pad,x,y,side-x-1,side-y-1});
                    }
                    if(pad<worst) { worst=pad;style=j;frame=k;view=q; }
                    if(pad==0) ++clipped;
                    if(pad>=side/3) ++empty;
                    ++total;
                }
            }
        }
        printf("Clip %02d  margin=%d  style=%d  frame=%d  view=%d\n",i,worst,style,frame,view);
        fflush(stdout);
    }
    printf("%d frames, %d clipped, %d empty, %d non-premultiplied pixels\n",total,clipped,empty,invalid);
    const int appearance=catAppearanceAudit(r),contact=allContactAudits(r),whale=whaleAudit(r);
    const int dragonGirl=dragonGirlAudit(r),dragon=dragonAudit(r);
    return clipped||empty||invalid||appearance||contact||whale||dragonGirl||dragon;
}

int wmain(int argc,wchar_t** argv) {
    CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    Renderer r;
    if(!r.init(GetModuleHandleW(nullptr),GetEnvironmentVariableW(L"GEMINI_TEST_WARP",nullptr,0)>0)) {
        fwprintf(stderr,L"Renderer init failed: %ls\n",r.error().c_str());return 1;
    }
    printf("%s\n",r.software()?"WARP":"Hardware Direct3D 11");
    if(argc<2) return 1;
    if(!wcscmp(argv[1],L"--contact")) return allContactAudits(r);
    if(!wcscmp(argv[1],L"--audit")) return audit(r,argc>2?std::max(1,_wtoi(argv[2])):1);
    if(argc==3 && !wcscmp(argv[1],L"--icon")) return makeIcon(r,argv[2]);
    int clip=argc>2?_wtoi(argv[2]):0;
    const float phase=argc>3?float(_wtof(argv[3])):.01f;
    const float angle=argc>4?float(_wtof(argv[4])):0;
    const float pitch=argc>5?float(_wtof(argv[5])):4;
    const int w=argc>6?_wtoi(argv[6]):920;
    const float h=argc>7?float(_wtof(argv[7])):w*.90f;
    const int frames=argc>8?_wtoi(argv[8]):1;
    const bool sticker=argc>9?_wtoi(argv[9])!=0:false;
    if(clip < -2 || clip>=clipCount || w<2 || w>4096 || frames<1) return 2;
    Look style=Look::Mist;
    if(argc>10) {
        if(_wtoi(argv[10])<0 || _wtoi(argv[10])>=lookCount) return 2;
        style=Look(_wtoi(argv[10]));
        r.setLook(style);
    }
    const bool grid=clip==-1;
    const bool tour=clip==-2;
    const int total=grid?clipCount:frames;
    const int cols=grid?4:1, rows=grid?4:1;
    std::vector<uint8_t> out(size_t(w)*w*cols*rows*4);
    auto start=std::chrono::steady_clock::now();
    for(int i=0;i<total;i++) {
        Pose p;
        p.clip=Clip(grid?i:(tour?0:clip));
        p.phase=grid?poster(p.clip,style):(total==1?phase:float(i)/total);
        if(argc>11) p.gazeX=std::clamp(float(_wtof(argv[11])),-1.f,1.f);
        if(argc>12) p.gazeY=std::clamp(float(_wtof(argv[12])),-1.f,1.f);
        if(argc>13) p.lean=std::clamp(float(_wtof(argv[13])),-1.f,1.f);
        if(argc>14) p.sunny=_wtoi(argv[14])!=0;
        Shot s{w,w,h,(angle+(tour?360.f*i/total:0))*.01745329252f,pitch*.01745329252f,sticker,true};
        auto px=r.draw(p,s);
        if(!px) { fwprintf(stderr,L"%ls\n",r.error().c_str());return 1; }
        if(grid) {
            for(int y=0;y<w;y++)
                memcpy(out.data()+((i/cols*w+y)*cols*w+i%cols*w)*4,px+y*w*4,size_t(w)*4);
        } else if(wcscmp(argv[1],L"-")!=0) {
            std::wstring path=argv[1];
            if(frames>1) { wchar_t suffix[32]; swprintf_s(suffix,L"-%04d.png",i); path+=suffix; }
            if(!writePng(path.c_str(),px,w,w)) return 3;
        }
    }
    if(grid&&!writePng(argv[1],out.data(),w*cols,w*rows)) return 3;
    printf("%d draws in %.1f ms\n",total,
           std::chrono::duration<double,std::milli>(std::chrono::steady_clock::now()-start).count());
    CoUninitialize();
}
