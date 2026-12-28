#include "whale.h"
#include "resource.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
#include <vector>
#include <wincodec.h>

#pragma comment(lib,"d2d1.lib")
#pragma comment(lib,"windowscodecs.lib")

namespace {
namespace D=D2D1;
using Microsoft::WRL::ComPtr;
using Point=D2D1_POINT_2F;
using Matrix=D::Matrix3x2F;
using Rect=D2D1_RECT_F;
constexpr float tau=6.283185307f;
constexpr unsigned ink=0x101132, skin=0xfde5dc, lip=0x492129;

void check(HRESULT result,const char* stage) {
    if(FAILED(result)) {
        char message[128];
        sprintf_s(message,"%s (0x%08lX)",stage,static_cast<unsigned long>(result));
        throw std::runtime_error(message);
    }
}

// Anatomy is measured in the 1254 x 1254 painting, with the feet at y=1231.
struct Segment {
    Point end, a{}, b{};
    bool cubic=false;
    Segment(float x,float y):end{x,y} {}
    Segment(float x1,float y1,float x2,float y2,float x,float y):
        end{x,y},a{x1,y1},b{x2,y2},cubic(true) {}
};
using Path=std::initializer_list<Segment>;
Matrix move(float x,float y) { return Matrix::Translation(x,y); }
Matrix rotate(float degrees,float x,float y) { return Matrix::Rotation(degrees,{x,y}); }
Matrix scale(float x,float y,float cx,float cy) { return Matrix::Scale(x,y,{cx,cy}); }
float mix(float a,float b,float t) { return a+(b-a)*t; }
Point mix(Point a,Point b,float t) { return {mix(a.x,b.x,t),mix(a.y,b.y,t)}; }
float ease(float t,float from,float to) {
    float u=std::clamp((t-from)/(to-from),0.f,1.f);
    return u*u*(3-2*u);
}
float pulse(float t,float a,float b,float c,float d) {
    return ease(t,a,b)*(1-ease(t,c,d));
}

ComPtr<ID2D1PathGeometry> buildPath(ID2D1Factory* factory,Path segments,bool closed) {
    ComPtr<ID2D1PathGeometry> shape;
    ComPtr<ID2D1GeometrySink> lines;
    check(factory->CreatePathGeometry(&shape),"Whale path");
    check(shape->Open(&lines),"Whale path sink");
    const auto start=segments.begin();
    lines->BeginFigure(start->end,closed?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
    for(auto s=start+1;s!=segments.end();++s) {
        if(s->cubic) lines->AddBezier({s->a,s->b,s->end});
        else lines->AddLine(s->end);
    }
    lines->EndFigure(closed?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
    check(lines->Close(),"Whale contour");
    return shape;
}

// Screen-space arm joints relative to the shoulder, positive x points outwards.
struct Arm {
    Point elbow{63,33}, hand{24,100};
    float finger=0, punch=0;
    void reach(Point end,Point wrist,float amount,float point=0) {
        elbow=mix(elbow,end,amount);
        hand=mix(hand,wrist,amount);
        finger=amount*point;
    }
};
enum class Face { Proud, Happy, Curious, Dizzy };
struct Action {
    float bob=0, tilt=0, lift=0, nod=0, turn=0, step=0, jump=0;
    float hair=0, tail=0, ears=0, curl=0, skirt=0;
    float blink=0, wink=0, mouth=0, roll=0;
    Face face=Face::Proud;
    Arm left,right;
};

Action sample(Clip clip,float t,const Pose& pose,int strikeSide) {
    const float w=t*tau, s=sinf(w), c=cosf(w);
    const float sign=pose.gazeX<0?-1.f:1.f;
    const float effort=pulse(t,.01f,.26f,.6f,.96f);
    Action a;
    a.bob=4*c;
    a.lift=6*s;
    a.tilt=pose.lean*4;
    a.turn=pose.gazeX*12;
    a.nod=pose.gazeX*1.8f;
    a.hair=s*1.5f-pose.lean*5;
    a.tail=6*s;
    a.ears=3*c;
    a.curl=4*s;
    if(pose.sunny && clip!=Clip::Both) {
        // Start gestures at the chest. Pointing can then extend just one arm.
        a.left=Arm{{41,78},{-6,36}};
        a.right=Arm{{39,83},{-9,42}};
        a.nod-=1.4f+.8f*s;
        a.mouth=.93f+.045f*s;
    }
    switch(clip) {
    case Clip::Idle:
        a.blink=pulse(t,.305f,.321f,.339f,.357f)+pulse(t,.79f,.81f,.82f,.84f);
        a.tail+=3*sinf(w*3)*pulse(t,.05f,.22f,.43f,.63f);
        break;
    case Clip::Walk: case Clip::Run: {
        bool run=clip==Clip::Run;
        float power=run?1.f:.55f;
        float step=s*power;
        a.step=step;
        a.bob=-power*(30-30*cosf(2*w));
        a.tilt+=step*3;
        a.nod=-step*5;
        a.tail=-11*power*cosf(2*w);
        a.curl=power*11*cosf(2*w-.6f);
        a.ears=power*12*sinf(2*w);
        a.hair-=5*step;
        a.skirt=step*5;
        if(!pose.sunny) a.mouth=run?.68f+.18f*s:.29f;
        for(float side:{-1.f,1.f}) {
            float f=step*side;
            auto& arm=side<0?a.left:a.right;
            arm.reach({48+41*f,87-24*power},{22+114*f,151-67*power-24*f},1);
        }
        break;
    }
    case Clip::Sit: {
        float settle=ease(t,0,.08f);
        a.bob=58*settle;
        a.lift=12*settle;
        a.tail=-12*settle;
        a.ears=8*settle;
        a.blink=settle;
        for(Arm* arm:{&a.left,&a.right}) arm->reach({55,84},{-40,142},settle);
        break;
    }
    case Clip::Left: case Clip::Right: {
        // Anticipate, snap to contact in four frames, then spring back.
        const bool heavy=clip==Clip::Right;
        const float dir=strikeSide ? float(strikeSide) : (heavy?1.f:-1.f);
        const float sec=t*info(clip).seconds;
        const float ready=pulse(sec,0,.022f,.022f,.062f);
        const float hit=pulse(sec,float(strikeWindup),float(strikeImpact),float(strikeHold),.26f);
        const float kick=pulse(sec,.1f,.175f,.18f,.34f);
        const float force=heavy?1.22f:1.f;
        auto& arm=dir<0?a.left:a.right;
        arm.punch=pulse(sec,float(strikeWindup),float(strikeImpact),float(strikeHold),.207f);
        arm.reach({61,16},{32,-50},ready);
        const float y=-70+210*pose.gazeY;
        arm.reach({144,30+y*.46f},{274+24*force,y},hit);
        arm.reach({64,48},{76,22},kick*(1-hit));
        auto& other=dir<0?a.right:a.left;
        other.reach({86,51},{18,20},hit);
        a.tilt+=dir*force*(9*hit-5*ready-4*kick);
        a.nod+=dir*(4*hit-8*kick);
        a.bob+=force*(27*hit-14*kick-12*ready);
        a.ears+=force*(15*hit-9*kick);
        a.tail+=force*(-16*hit+12*kick);
        a.curl+=dir*force*(-12*hit+11*kick);
        a.skirt+=dir*6*hit;
        a.mouth=mix(a.mouth,.91f,hit);
        if(heavy) a.wink=pulse(sec,.027f,.06f,.165f,.275f);
        break;
    }
    case Clip::Drag: {
        Arm& arm=sign<0?a.left:a.right;
        float dy=pose.gazeY*85+20*s;
        arm.reach({105,19+dy*.45f},{218,dy},1,1);
        a.tilt+=sign*6;
        a.nod=-sign*11;
        a.ears+=10;
        a.tail+=11;
        a.mouth=.86f;
        a.step=s*.78f;
        a.skirt=4*s;
        a.bob-=18-18*cosf(2*w);
        break;
    }
    case Clip::Both:
        a.jump=effort;
        a.lift=-24*effort;
        a.bob=26*pulse(t,0,.1f,.13f,.28f)-65*effort;
        a.ears+=17*effort;
        a.tail-=15*effort;
        a.skirt=4*s*effort;
        a.curl-=13*s;
        a.blink=pulse(t,.01f,.07f,.12f,.19f);
        break;
    case Clip::Wake: case Clip::Meow: {
        bool wake=clip==Clip::Wake;
        float k=wake?pulse(t,.14f,.44f,.67f,.98f):pulse(t,.01f,.18f,.74f,.97f);
        float bounce=wake?0:sinf(2*w);
        a.nod+=k*(wake?-8:4*s);
        a.lift=-16*k;
        a.ears=(wake?-10.f:13.f)*k;
        a.bob=(wake?46*(1-ease(t,0,.36f)):-31*k*(1+bounce));
        a.jump=wake?0:k;
        a.mouth=wake?k:mix(a.mouth,1.f,k);
        a.blink=wake?1-ease(t,.61f,.69f):k;
        if(!wake) a.face=Face::Happy;
        a.tail=-12*k+7*s;
        a.left.reach({121,5},{191,-95+20*bounce},k);
        a.right.reach({121,5},{191,-95-20*bounce},k);
        break;
    }
    case Clip::Wait:
        a.nod=10+3*s;
        a.left.reach({77,63},{-18,-58},1,.85f);
        a.mouth=.46f+.09f*s;
        a.face=Face::Curious;
        a.blink=pulse(t,.6f,.64f,.68f,.72f);
        a.tail=11-5*s;
        break;
    case Clip::Scroll:
        a.roll=pose.direction*360*ease(t,.025f,.92f);
        a.ears=-20*effort;
        a.tail=-16*effort;
        a.blink=effort;
        a.left.reach({86,58},{0,40},effort);
        a.right.reach({86,58},{0,40},effort);
        a.mouth=.55f*effort;
        break;
    case Clip::Tumble: {
        float k=pulse(t,0,.11f,.79f,.99f);
        float wobble=sinf(3*w)*k;
        a.face=k>.12f?Face::Dizzy:Face::Proud;
        a.tilt=8*wobble;
        a.nod=-15*wobble;
        a.mouth=.72f*k;
        a.ears=-17*k;
        a.tail=19*wobble;
        a.left.reach({88,35},{166,70+76*c},k);
        a.right.reach({88,35},{166,70-76*c},k);
        break;
    }
    default:break;
    }
    a.lift+=pose.gazeY*7;
    return a;
}

// Follow blends the joints of consecutive gestures, never the rendered pixels.
Action motion(const Pose& pose) {
    Action b=sample(pose.clip,pose.phase,pose,pose.strikeSide);
    float k=pose.blend;
    if(k>=1) return b;
    Action a=sample(pose.previous,pose.previousPhase,pose,pose.previousStrikeSide);
    for(auto p:{&Action::bob,&Action::tilt,&Action::lift,&Action::nod,&Action::turn,
                &Action::step,&Action::jump,&Action::hair,&Action::tail,&Action::ears,
                &Action::curl,&Action::skirt,&Action::blink,&Action::wink,&Action::mouth}) {
        b.*p=mix(a.*p,b.*p,k);
    }
    for(auto p:{&Action::left,&Action::right}) {
        Arm& arm=b.*p;
        arm.elbow=mix((a.*p).elbow,arm.elbow,k);
        arm.hand=mix((a.*p).hand,arm.hand,k);
        arm.finger=mix((a.*p).finger,arm.finger,k);
        arm.punch=mix((a.*p).punch,arm.punch,k);
    }
    if(k<.5f) b.face=a.face;
    return b;
}

struct TargetSlot {
    ComPtr<ID3D11RenderTargetView> view;
    ComPtr<ID2D1Bitmap1> bitmap;
};

struct DynamicArmSlot {
    Point elbow{}, hand{};
    bool hasSleeve=false;
    ComPtr<ID2D1PathGeometry> sleeve, highlight;
    float tip=-1.f;
    ComPtr<ID2D1PathGeometry> mitten;
    float sunnyTip=-1.f;
    ComPtr<ID2D1PathGeometry> pointingHand;
};

// Keep the palm fixed while the index finger straightens out of the fist.
ComPtr<ID2D1PathGeometry> sunnyHand(ID2D1Factory* factory,float tip) {
    const float bend=std::min(1.f,tip/22);
    return buildPath(factory,{{-37,-1},{-38,-25,-19,-40,3,-38},{26,-37,40,-15,37,5},
                     {36,13+tip},{34+2*bend,25+tip,20-12*bend,34+tip,8,35+tip-22*bend},{8,35},
                     {-10,39,-38,28,-37,-1}},true);
}

enum BrushId {
    BInk, BSkin, BLip, BClear, BWhite,
    BTailOuter, BTailInner, BBackHair, BCurlHi, BFrameLine,
    BTopBase, BSkirtBase, BSock, BSleeve, BSleeveHi, BCuff, BMittenOut, BCrease,
    BFinLight, BFinDark, BHeadband,
    BDizzy, BHappy, BClosedLid, BClosedCrease,
    BMouthMid, BMouthLo, BMouthOuter, BMouthInner,
    BBrow, BIris, BPupil, BSea, BLight, BSmile, BGlaze, BSpark, BPeach,
    BBub0, BBub1, BBub2, BGlintFill, BGlintOut, BSitTail, BAccentBlue,
    BrushCount
};

} // namespace

struct Whale::Cache {
    using Geom=ComPtr<ID2D1PathGeometry>;

    // Pre-built static geometries (0 per-frame CreatePathGeometry on static parts).
    Geom tailOuter, tailInner, backHair;
    Geom leftCurl, leftHoleFill, leftHoleLine, leftCurlHi;
    Geom rightCurl, rightCurlHi, rightCurlLine;
    Geom frameCurl, frameCurlHi, frameCurlLine;
    Geom neck, topBase, topLayer, skirtBase, skirtLayer;
    Geom rightSock, rightShoe, leftSock, leftShoe;
    Geom defaultSleeve, defaultSleeveHi, cuff, restMitten, crease1, crease2;
    Geom finLight, finDark, headband, headbandLine, faceLayer, chinLine, cowlickLayer;
    Geom rightWhite, rightIris, leftWhite, leftIris;
    Geom rightLid, leftLid, dizzySpiral, happyArc, happyLash, closedLid, closedCrease;
    Geom mouthOuter, mouthInner;
    Geom browCover[2], forehead[2], hairline[2], brow, roundWhite, roundLash, irisLight;
    Geom iris, lashFold, lowerLid, smile, tongue, tooth, gem, fist, fistShadow;
    ComPtr<ID2D1LinearGradientBrush> fringeShade, irisShade, lashShade, eyeShade, lipShade;
    Geom profileSkin, profileBrow, quarterSkin, quarterBrow, farSkin, farBrow;
    Geom glintStar, waitQ, sleepZ;
    std::vector<JointPoint> contacts;
    Geom sitTailBase, sitTailLayer, sitBodyLayer;
    Geom sleepTailLayer, sleepBodyLayer;
    Geom dozeTailLayer, dozeBodyLayer;

    // The three drawings share a sheet, but each has its own hem, shoe and tail pivots.
    struct Travel {
        float center;
        Point tailBase;
        Geom body, tail;
        struct Foot { float x; Geom shoe; } farFoot, nearFoot;
    };
    Travel profile{}, quarter{}, back{};
    ComPtr<ID2D1BitmapBrush> travelArt;
    Geom stocking, sideBodice, sideApron, apronEdge, sideSeam, bentArm;

    // Immutable solid color brushes (eliminates per-draw SetColor mutations).
    std::array<ComPtr<ID2D1SolidColorBrush>,BrushCount> brushes{};

    // Last-used dynamic arm geometry per side (eliminates churn on Wait / plateaus / paused Studio).
    std::array<DynamicArmSlot,2> dynArm{};

    // Cached D2D1 surface wrappers for the renderer's pooled targets, one per slot.
    std::array<TargetSlot,Renderer::TargetSlotCount> targets{};
    size_t nextSlot=0;

    Cache(ID2D1Factory* factory,ID2D1DeviceContext* dc) {
        auto solid=[&](BrushId id,unsigned rgb,float opacity=1.f) {
            check(dc->CreateSolidColorBrush(D::ColorF(rgb,opacity),&brushes[id]),"Whale brush");
        };
        solid(BInk,ink);
        solid(BSkin,skin);
        solid(BLip,lip);
        solid(BClear,0,0.f);
        solid(BWhite,0xffffff);
        solid(BTailOuter,0x393e78);
        solid(BTailInner,0x323872);
        solid(BBackHair,0x2f4892);
        solid(BCurlHi,0x69bdf0);
        solid(BFrameLine,0x1a2c63);
        solid(BTopBase,0x353773);
        solid(BSkirtBase,0x383e78);
        solid(BSock,0xfaf5fc);
        solid(BSleeve,0x393b76);
        solid(BSleeveHi,0x434582);
        solid(BCuff,0xfff9ff);
        solid(BMittenOut,0x271629);
        solid(BCrease,0xb36e65);
        solid(BFinLight,0xc9cbf1);
        solid(BFinDark,0x3c427e);
        solid(BHeadband,0xfaf5fb);
        solid(BDizzy,0x3e2940);
        solid(BHappy,0x25152b);
        solid(BClosedLid,0x231629);
        solid(BClosedCrease,0xf59c8f);
        solid(BMouthMid,0xed7477);
        solid(BMouthLo,0xffb2a2);
        solid(BMouthOuter,0xbe515c);
        solid(BMouthInner,0xff9e95);
        solid(BBrow,0x2a3869);
        solid(BIris,0x1f2a52);
        solid(BPupil,0x172553);
        solid(BSea,0x447fcc);
        solid(BLight,0x8edaff);
        solid(BSmile,0x9d4342);
        solid(BGlaze,0xb3eaff,.49f);
        solid(BSpark,0xe2f7ff,.7f);
        solid(BPeach,0xffc8b6);
        solid(BBub0,0x315fb4);
        solid(BBub1,0x8adaff);
        solid(BBub2,0xbceaff);
        solid(BGlintFill,0xffdb73);
        solid(BGlintOut,0xb06432);
        solid(BSitTail,0x383e79);
        solid(BAccentBlue,0x4767bf);

        // Each ramp lives in the local coordinates of the moving feature.
        auto ramp=[&](float top,float bottom,std::initializer_list<D2D1_GRADIENT_STOP> colors,
                      ComPtr<ID2D1LinearGradientBrush>& brush) {
            ComPtr<ID2D1GradientStopCollection> stops;
            check(dc->CreateGradientStopCollection(colors.begin(),UINT32(colors.size()),&stops),"Whale shading");
            check(dc->CreateLinearGradientBrush(D::LinearGradientBrushProperties({0,top},{0,bottom}),
                                                 stops.Get(),&brush),"Whale gradient");
        };
        ramp(470,518,{{0,D::ColorF(0x495ca7)},{1,D::ColorF(0x6371b4)}},fringeShade);
        ramp(-52,51,{{0,D::ColorF(0x192041)},{.42f,D::ColorF(0x364b90)},
                     {.72f,D::ColorF(0x486cb5)},{1,D::ColorF(0x8fd2fc)}},irisShade);
        ramp(518,610,{{0,D::ColorF(0x191932)},{1,D::ColorF(0x50252a)}},lashShade);
        ramp(537,596,{{0,D::ColorF(0xc9bfd5)},{.6f,D::ColorF(0xfffcff)},{1,D::ColorF(0xfffafa)}},eyeShade);
        ramp(663,720,{{0,D::ColorF(0xf68b7f)},{1,D::ColorF(0xffb5ab)}},lipShade);

        auto closed=[&](Path segs) { return buildPath(factory,segs,true); };
        auto open=[&](Path segs) { return buildPath(factory,segs,false); };

        // Hair
        tailOuter=closed({{649,1006},{838,1125,989,987,1008,922},
              {1016,872,907,876,980,744},{985,734,990,738,997,743},
              {1042,780,1052,796,1060,827},{1081,795,1129,794,1162,774},
              {1186,757,1188,858,1122,899},{1087,923,1065,905,1053,935},
              {1010,1132,861,1195,690,1121}});
        tailInner=closed({{975,985},{1029,917,1008,900,987,877},{1050,922},
              {1064,917,1089,913,1115,897},{1062,917,1052,889,1039,940},
              {1002,1077,885,1177,752,1135},{870,1145,983,1056,1002,983}});
        backHair=closed({{297,422},{251,588,281,679,222,736},
              {146,794,148,909,221,908},{200,943,217,1048,321,1038},
              {484,1011,671,1064,802,1038},{914,1058,963,972,922,906},
              {863,828,979,830,947,738},{936,702,875,647,884,473}});
        leftCurl=closed({{338,477},{281,548,281,665,230,720},{192,755,124,789,150,861},
              {159,885,182,901,207,903},{134,924,148,1022,205,1034},
              {195,1009,202,980,211,963},{200,1023,242,1041,275,1050},
              {273,1064,257,1070,237,1071},{254,1094,296,1087,325,1057},
              {318,1047,331,1027,354,1013},{264,1039,268,936,380,883},
              {455,848,502,626,468,505}});
        leftHoleFill=closed({{223,779},{195,800,150,853,218,885},{205,861,210,816,223,779}});
        leftHoleLine=open({{223,779},{195,800,150,853,218,885},{205,861,210,816,223,779}});
        leftCurlHi=closed({{257,860},{244,893,214,887,187,927},{151,969,165,1014,199,1029},
              {186,997,204,960,216,948},{196,993,225,1040,279,1046},
              {280,1061,265,1073,246,1074},{275,1093,321,1066,321,1047},
              {321,1035,328,1028,337,1022},{263,1026,278,936,303,904},
              {264,932,263,954,244,960},{249,930,241,918,257,860}});
        rightCurl=closed({{852,465},{893,630,897,653,935,714},
              {986,797,890,808,907,875},{919,902,1001,950,940,996},
              {921,1013,904,1016,893,1011},{857,1060,806,1061,783,1041},
              {867,995,831,920,773,889},{725,851,673,677,702,513}});
        rightCurlHi=closed({{868,882},{923,910,960,986,874,1039},
              {859,1049,819,1052,805,1042},{850,1011,838,999,841,980},
              {870,986,902,949,868,882}});
        rightCurlLine=open({{877,1041},{923,1007,944,946,901,898}});
        frameCurl=closed({{229,599},{294,637,294,768,248,799},
              {261,832,279,838,296,833},{283,860,268,864,248,867},
              {253,872,256,875,261,875},{202,887,153,799,187,724},
              {207,680,198,662,201,606}});
        frameCurlHi=closed({{251,734},{256,812,246,825,291,838},
              {278,854,253,870,225,860},{236,867,240,869,248,873},
              {223,878,194,848,188,830},{193,777,232,791,251,734}});
        frameCurlLine=open({{249,866},{228,865,218,849,215,836}});

        // Dress
        neck=closed({{533,716},{642,716},{640,797},{594,823},{537,796}});
        topBase=closed({{481,805},{469,762,493,741,535,763},{595,794},
              {652,762,720,740,701,810},{676,891},{509,891}});
        topLayer=closed({{494,774},{540,775},{596,791},{650,773},{694,773},{710,817},
               {697,857},{672,864},{660,915},{522,915},{510,868},{486,848},{475,817}});
        skirtBase=closed({{527,889},{459,923,391,956,344,1022},{815,1024},
              {801,990,737,945,654,889}});
        skirtLayer=closed({{522,890},{658,890},{663,908},{679,916},{699,945},
               {725,961},{757,956},{815,1003},{851,1035},
               {860,1070,824,1089,806,1097},{796,1114,755,1116,747,1118},
               {737,1139,681,1151,644,1148},{613,1166,565,1162,534,1150},
               {472,1152,446,1140,432,1127},{395,1125,368,1102,365,1093},
               {326,1082,307,1054,322,1031},{361,983,412,962,441,952},
               {459,960},{482,942},{505,914}});

        // Legs
        rightSock=closed({{605,997},{708,1002},{729,1185},{664,1195}});
        rightShoe=closed({{658,1168},{730,1168},{768,1203},{770,1250},{630,1250}});
        leftSock=closed({{473,1002},{575,997},{517,1195},{449,1185}});
        leftShoe=closed({{449,1168},{523,1168},{555,1250},{408,1250},{418,1203}});

        // Default resting arm & static wrist shapes
        {
            const Arm restArm;
            const auto e=restArm.elbow, h=restArm.hand;
            float dx=h.x-e.x, dy=h.y-e.y;
            float length=std::hypot(dx,dy);
            Point cuffPt=mix(h,e,std::min(38.f/std::max(length,1.f),.78f));
            defaultSleeve=open({{0,0},{.45f*e.x,.4f*e.y-10,e.x,e.y,e.x,e.y},{cuffPt.x,cuffPt.y}});
            defaultSleeveHi=open({{9,-16},{.42f*e.x,.4f*e.y-23,e.x-12,e.y-20,e.x-7,e.y-19}});
        }
        cuff=closed({{-44,-52},{-32,-69,33,-69,44,-52},{44,-16},{30,-4,-30,-4,-44,-16}});
        restMitten=closed({{-35,-8},{-35,-36,33,-36,35,-8},{36,7},
              {36,31,8,34,8,17},{8,26},
              {-1,34,-10,30,-13,27},{-25,28,-37,15,-35,-8}});
        fist=sunnyHand(factory,0);
        fistShadow=closed({{-33,8},{-32,-24,-6,-43,21,-28},{-17,-40,-31,-8,-33,8}});
        crease1=open({{8,23},{8,6}});
        crease2=open({{-13,26},{-12,16}});

        // Head
        finLight=closed({{267,456},{359,476,374,534,466,565},
              {519,582,452,633,416,631},{399,650,357,648,348,641},
              {311,652,270,621,266,591}});
        finDark=closed({{268,459},{341,453,373,532,466,565},
              {528,587,421,614,386,596},{358,603,336,600,322,589},
              {302,598,272,580,265,567}});
        headband=closed({{471,179},{504,152,542,156,573,164},{579,221},{470,230}});
        headbandLine=open({{468,178},{494,160,528,155,557,169}});
        faceLayer=closed({{247,260},{321,245},{379,193},{420,192},{477,170},{541,167},{562,157},{623,87},
               {916,164},{919,362},{983,402},{985,482},{944,496},
               {903,475},{896,514},{896,627,864,658,850,680},
               {832,702,802,714,775,720},{739,770,635,773,591,773},
               {476,775,414,742,393,708},{326,704,287,676,264,620},
               {231,607,230,566,243,501},{212,479}});
        chinLine=open({{409,726},{476,791,720,790,764,731}});
        cowlickLayer=closed({{215,15},{604,16},{561,160},{552,206,542,210,536,219},
               {548,181,540,169,533,151},{418,140},{388,182},{320,202},{317,260},{214,264}});

        // Eyes & Mouth
        rightWhite=closed({{650,594},{650,563,670,537,705,538},{740,537,763,565,763,596},
              {763,629,746,654,712,654},{667,654,649,635,650,594}});
        rightIris=closed({{654,595},{654,564,672,540,705,541},{736,540,759,565,759,596},
               {759,628,742,651,712,651},{669,651,652,632,654,595}});
        leftWhite=closed({{425,601},{425,566,451,544,477,544},{519,544,540,576,540,606},
              {540,645,517,660,477,660},{442,663,422,638,425,601}});
        leftIris=closed({{428,601},{429,567,452,547,477,547},{514,547,536,573,536,606},
               {536,641,519,655,480,657},{451,661,426,639,428,601}});
        rightLid=closed({{644,553},{668,509},{750,508},{765,521},{806,563},{806,599},
              {782,650},{726,653},{642,646}});
        leftLid=closed({{371,583},{407,529},{423,507},{491,518},{542,578},
              {545,648},{485,661},{426,659},{381,625}});
        dizzySpiral=open({{7,3},{6,-18,-21,-9,-18,9},{-13,39,36,32,34,-3},
              {32,-60,-60,-56,-55,11},{-51,53,-10,68,33,49}});
        happyArc=open({{-54,23},{-36,-29,27,-32,51,13}});
        happyLash=open({{-47,8},{-65,4}});
        closedLid=closed({{-76,3},{-47,17,1,20,56,-6},{59,1},
              {30,34,-14,43,-54,29},{-75,31},{-66,21}});
        closedCrease=open({{-44,-5},{-15,4,12,0,32,-9}});
        mouthOuter=closed({{548,654},{574,661,618,657,641,651},
              {644,733,550,738,548,654}});
        mouthInner=closed({{557,681},{575,671,609,665,633,681},{618,720,574,728,557,681}});

        // The smiling eyes share one drawing mirrored about the fringe.
        browCover[0]=open({{420,468},{443,480,495,511,519,514}});
        browCover[1]=open({{444,463},{469,480,506,509,536,519}});
        forehead[0]=closed({{407,536},{474,417},{474,456,484,497,504,536}});
        forehead[1]=closed({{412,536},{450,490,472,455,489,416},{490,463,506,506,524,536}});
        hairline[0]=open({{407,536},{474,417},{474,456,484,497,504,536}});
        hairline[1]=open({{412,536},{450,490,472,455,489,416},{490,463,506,506,524,536}});
        brow=closed({{408,475},{434,446,464,436,492,449},{463,441,436,454,408,475}});
        roundWhite=closed({{404,599},{414,548,480,506,526,568},
                           {549,612,531,638,495,642},{445,654,420,639,404,599}});
        lashFold=open({{465,511},{481,511,497,519,506,530}});
        roundLash=closed({{381,585},{395,583,397,571,411,556},{406,554,402,551,401,546},
                          {411,550,416,545,425,539},{421,536,419,531,419,527},
                          {428,534,435,528,450,525},{488,519,518,546,531,573},
                          {494,519,420,538,408,601},{408,610,411,618,414,625},
                          {398,613,400,597,381,585}});
        // The lower lid gently cuts into the iris. A complete outlined oval
        // here looks like a staring eye at desktop size.
        lowerLid=closed({{415,635},{441,654,504,645,531,629},{540,660},
                          {500,675,457,663,415,635}});
        iris=closed({{-45,4},{-46,-27,-26,-52,-3,-53},{24,-55,45,-29,45,4},
                     {45,39,27,51,-2,51},{-32,51,-45,34,-45,4}});
        irisLight=closed({{-40,17},{-21,-11,28,-9,40,22},{30,57,-33,59,-40,17}});
        smile=closed({{562,664},{573,663,580,656,592,656},{604,656,611,660,621,656},
                      {637,680,623,717,597,718},{574,720,556,692,562,664}});
        tongue=closed({{565,685},{577,667,606,659,624,675},{627,695,616,716,596,717},
                       {581,718,570,703,565,685}});
        tooth=closed({{608,660},{611,667,615,666,617,660}});
        gem=closed({{593,788},{610,805},{593,822},{576,805}});
        profileSkin=closed({{946,293},{970,257},{987,247},{1000,286}});
        profileBrow=open({{961,272},{973,260,983,259,994,264}});
        quarterSkin=closed({{359,289},{375,246},{384,246},{410,284}});
        quarterBrow=open({{366,264},{373,257,387,256,399,263}});
        farSkin=closed({{258,286},{270,256},{277,287}});
        farBrow=open({{261,273},{264,269,269,268,275,269}});

        // Separate the shoes just under the hem. The profile has a single
        // visible shoe in the original, so both legs share that drawing.
        stocking=closed({{-25,-49},{25,-49},{25,20},{-25,20}});
        auto shoe=closed({{978,640},{1056,640},{1056,710},{955,710},{955,668},{978,658}});
        // Overlap each fluke and its tail stock at the narrow joint. The
        // remaining tail stays with the hair, including the space between curls.
        profile={1034,{1274,525},
            closed({{876,15},{1282,15},{1282,400},{1236,412},{1237,479},{1262,517},
                    {1347,525},{1359,660},{1060,660},{1058,628},{1029,639},{991,639},
                    {962,633},{875,644}}),
            closed({{1237,412},{1359,412},{1359,532},{1259,532},{1250,493},{1237,480}}),
            {1019,shoe},{1019,shoe}};
        quarter={358,{605,526},
            closed({{127,15},{695,15},{695,389},{570,395},{561,459},{567,485},
                    {588,521},{695,522},{695,660},{436,660},{432,626},{368,639},
                    {299,639},{263,630},{127,633}}),
            closed({{569,402},{695,402},{695,534},{584,534},{578,494},{562,452}}),
            {314,closed({{282,639},{347,639},{348,707},{260,707},{260,655},{282,655}})},
            {404,closed({{369,639},{437,639},{447,705},{367,705}})}};
        back={1794,{1554,528},
            closed({{1500,15},{2056,15},{2056,658},{1881,632},{1843,639},
                    {1767,639},{1718,631},{1710,660},{1467,660},{1467,522},
                    {1580,520},{1600,469},{1598,418},{1500,407}}),
            closed({{1467,404},{1599,404},{1599,475},{1580,533},{1467,533}}),
            {1750,closed({{1718,640},{1788,640},{1788,706},{1707,706}})},
            {1844,closed({{1809,640},{1877,640},{1894,706},{1809,706}})}};
        // Restore the dress behind the swinging arm in the side view.
        sideBodice=closed({{986,486},{1008,443},{1032,448},{1059,467},
                    {1078,501,1045,517,1036,518},{1057,540},{991,545},{979,518}});
        sideSeam=open({{1035,451},{1009,466,1004,496,1036,518},{1058,530,1086,562,1097,584}});
        sideApron=closed({{957,494},{985,494},{1017,520,1014,571,970,575},{936,549}});
        apronEdge=open({{982,490},{1018,520,1014,571,970,575}});
        bentArm=open({{1024,464},{1051,477},{1008,517}});

        // Accents & Nap
        glintStar=closed({{0,-48},{6,-12,10,-8,36,0},{10,6,6,15,0,48},
              {-6,15,-10,6,-36,0},{-10,-8,-6,-12,0,-48}});
        waitQ=open({{-39,-32},{-39,-98,45,-87,42,-42},{40,-7,0,-12,0,18}});
        sleepZ=open({{-25,-28},{25,-28},{-25,28},{25,28}});
        sitTailBase=closed({{527,609},{611,571},{605,606},{563,645},{534,644}});
        sitTailLayer=closed({{536,651},{588,586},{593,518},{573,488},{577,425},{706,423},
               {706,637},{562,665}});
        sitBodyLayer=closed({{48,20},{687,20},{684,419},{573,431},{573,471},{577,502},{566,543},{559,552},
               {627,598,541,620,554,638},{556,656},{554,720},{48,720}});
        sleepTailLayer=closed({{1967,317},{2130,302},{2120,549},{2041,561},{2012,518},
               {2033,493},{2036,440},{1969,380}});
        sleepBodyLayer=closed({{1446,146},{1953,146},{1968,388},{1988,419},{1996,458},
               {2028,489},{2020,521},{2056,563},{2114,595},{2113,696},{1446,696}});
        dozeTailLayer=closed({{1217,683},{1241,633},{1276,624},{1281,597},{1275,550},
               {1285,521},{1406,530},{1411,689}});
        dozeBodyLayer=closed({{744,31},{1374,31},{1374,487},{1275,508},{1275,527},{1266,557},{1278,580},
               {1278,609},{1258,627},{1241,636},{1246,653},{1223,700},{744,720}});
    }

    ID2D1Bitmap1* targetFor(ID2D1DeviceContext* canvas,ID3D11RenderTargetView* target) {
        for(auto& slot:targets) {
            if(slot.view.Get()==target) return slot.bitmap.Get();
        }
        ComPtr<ID3D11Resource> pixels;
        target->GetResource(&pixels);
        ComPtr<IDXGISurface> surface;
        check(pixels.As(&surface),"Whale surface");
        auto props=D::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                      D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        ComPtr<ID2D1Bitmap1> output;
        check(canvas->CreateBitmapFromDxgiSurface(surface.Get(),&props,&output),"Whale target");
        auto& slot=targets[nextSlot];
        nextSlot=(nextSlot+1)%targets.size();
        slot.view=target;
        slot.bitmap=output;
        return slot.bitmap.Get();
    }

    void clearTargets() {
        for(auto& slot:targets) {
            slot.bitmap.Reset();
            slot.view.Reset();
        }
        nextSlot=0;
    }

    void drawActor(ID2D1DeviceContext* dc,ID2D1Factory* factory,ID2D1BitmapBrush* art,
                   ID2D1StrokeStyle* round,ID2D1BitmapBrush* repose,ID2D1Bitmap* turn,
                   ID2D1LinearGradientBrush* locks,const Pose& pose,const Matrix& scene,bool effects);
};

void Whale::Cache::drawActor(ID2D1DeviceContext* dc,ID2D1Factory* factory,ID2D1BitmapBrush* art,
                             ID2D1StrokeStyle* round,ID2D1BitmapBrush* repose,ID2D1Bitmap* turn,
                             ID2D1LinearGradientBrush* locks,const Pose& pose,const Matrix& scene,bool effects) {
    struct Painter {
        ID2D1DeviceContext* dc;
        ID2D1Factory* factory;
        ID2D1BitmapBrush* art;
        ID2D1StrokeStyle* round;
        ID2D1BitmapBrush* repose;
        ID2D1Bitmap* turn;
        ID2D1LinearGradientBrush* locks;
        Whale::Cache& cache;

        ID2D1Brush* brush(BrushId id) const { return cache.brushes[id].Get(); }
        void transform(const Matrix& m) { dc->SetTransform(m); }
        void fill(const ComPtr<ID2D1PathGeometry>& g,ID2D1Brush* b) { dc->FillGeometry(g.Get(),b); }
        void stroke(const ComPtr<ID2D1PathGeometry>& g,float weight,BrushId outline=BInk) {
            dc->DrawGeometry(g.Get(),brush(outline),weight,round);
        }
        void shape(const ComPtr<ID2D1PathGeometry>& g,ID2D1Brush* b,float weight,BrushId outline=BInk) {
            fill(g,b);
            stroke(g,weight,outline);
        }
        void layer(const ComPtr<ID2D1PathGeometry>& g) { fill(g,art); }
        void dot(float x,float y,float rx,float ry,BrushId id) {
            dc->FillEllipse({{x,y},rx,ry},brush(id));
        }

        // Complete the shapes covered by the face, sleeves and skirt in the
        // painting. The inner and outer locks pivot independently at the crown.
        void hair(const Matrix& body,float sway,float flick) {
            transform(rotate(flick,810,1085)*body);
            shape(cache.tailOuter,brush(BTailOuter),8);
            fill(cache.tailInner,brush(BTailInner));

            transform(rotate(sway,592,557)*body);
            shape(cache.backHair,brush(BBackHair),8);
            // The gap inside the left curl stays open to the background.
            shape(cache.leftCurl,locks,7);
            dc->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
            fill(cache.leftHoleFill,brush(BClear));
            dc->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
            stroke(cache.leftHoleLine,6);
            fill(cache.leftCurlHi,brush(BCurlHi));
            shape(cache.rightCurl,locks,7);
            fill(cache.rightCurlHi,brush(BCurlHi));
            stroke(cache.rightCurlLine,5);
            // Face-framing curls in the original two blues.
            for(float side:{-1.f,1.f}) {
                transform(Matrix::Scale(side,1)*move(590,0)*rotate(sway*.54f,594,582)*body);
                shape(cache.frameCurl,locks,7);
                fill(cache.frameCurlHi,brush(BCurlHi));
                stroke(cache.frameCurlLine,5,BFrameLine);
            }
        }
        void dress(const Matrix& body,float flare) {
            transform(body);
            shape(cache.neck,brush(BSkin),6);
            shape(cache.topBase,brush(BTopBase),6);
            layer(cache.topLayer);
            transform(rotate(flare,593,905)*body);
            shape(cache.skirtBase,brush(BSkirtBase),7);
            layer(cache.skirtLayer);
        }
        void leg(const Matrix& feet,bool right,float stride,float lift) {
            const float x=right?685.f:495.f;
            transform(rotate(stride,x,1095)*move(0,-lift)*feet);
            // Extend each sock past the hem as the skirt rocks.
            if(right) {
                shape(cache.rightSock,brush(BSock),6);
                layer(cache.rightShoe);
            } else {
                shape(cache.leftSock,brush(BSock),6);
                layer(cache.leftShoe);
            }
        }
        Matrix shoulderAt(const Matrix& body,bool right) {
            return Matrix::Scale(right?1.f:-1.f,1.f)*move(right?688.f:493.f,825)*body;
        }
        void arm(const Matrix& body,const Arm& limb,bool right,bool upper,bool sunny=false) {
            const auto shoulder=shoulderAt(body,right);
            const auto e=limb.elbow,h=limb.hand;
            float dx=h.x-e.x,dy=h.y-e.y;
            auto& slot=cache.dynArm[right?1:0];
            if(upper) {
                transform(shoulder);
                if(e.x==63.f && e.y==33.f && h.x==24.f && h.y==100.f) {
                    stroke(cache.defaultSleeve,98.f,BInk);
                    stroke(cache.defaultSleeve,86.f,BSleeve);
                    stroke(cache.defaultSleeveHi,15.f,BSleeveHi);
                    return;
                }
                if(!slot.hasSleeve || slot.elbow.x!=e.x || slot.elbow.y!=e.y ||
                   slot.hand.x!=h.x || slot.hand.y!=h.y) {
                    float length=std::hypot(dx,dy);
                    Point cuffPt=mix(h,e,std::min(38.f/std::max(length,1.f),.78f));
                    auto sleeve=buildPath(factory,{{0,0},{.45f*e.x,.4f*e.y-10,e.x,e.y,e.x,e.y},{cuffPt.x,cuffPt.y}},false);
                    auto highlight=buildPath(factory,{{9,-16},{.42f*e.x,.4f*e.y-23,e.x-12,e.y-20,e.x-7,e.y-19}},false);
                    slot.sleeve=std::move(sleeve);
                    slot.highlight=std::move(highlight);
                    slot.elbow=e;
                    slot.hand=h;
                    slot.hasSleeve=true;
                }
                stroke(slot.sleeve,98.f,BInk);
                stroke(slot.sleeve,86.f,BSleeve);
                stroke(slot.highlight,15.f,BSleeveHi);
                return;
            }
            auto wrist=Matrix::Rotation(atan2f(-dx,dy)*360/tau)*move(h.x,h.y)*shoulder;
            transform(Matrix::Scale(1+.56f*limb.punch,1+.32f*limb.punch)*wrist);
            // Cuff opening and the little mitten. The index finger unfolds on point.
            shape(cache.cuff,brush(BCuff),6);
            float tip=limb.finger*57;
            if(sunny) {
                if(tip>0 && slot.sunnyTip!=tip) {
                    slot.pointingHand=sunnyHand(factory,tip);
                    slot.sunnyTip=tip;
                }
                shape(tip>0?slot.pointingHand:cache.fist,brush(BSkin),4,BLip);
                fill(cache.fistShadow,brush(BPeach));
                return;
            }
            if(tip==0.f) {
                shape(cache.restMitten,brush(BSkin),6,BMittenOut);
                return;
            }
            if(slot.tip!=tip || !slot.mitten) {
                slot.mitten=buildPath(factory,{{-35,-8},{-35,-36,33,-36,35,-8},{36,7+tip},
                      {36,31+tip,8,34+tip,8,17+tip},{8,26},
                      {-1,34,-10,30,-13,27},{-25,28,-37,15,-35,-8}},true);
                slot.tip=tip;
            }
            shape(slot.mitten,brush(BSkin),6,BMittenOut);
            if(tip>12) {
                stroke(cache.crease1,4,BCrease);
                stroke(cache.crease2,3,BCrease);
            }
        }

        void head(const Matrix& m,float curl,float fins) {
            for(float side:{-1.f,1.f}) {
                transform(rotate(-fins,306,588)*Matrix::Scale(side,1)*move(594,-8*side)*m);
                shape(cache.finLight,brush(BFinLight),7);
                shape(cache.finDark,brush(BFinDark),7);
            }
            transform(m);
            // The headband under the moving cowlick.
            fill(cache.headband,brush(BHeadband));
            stroke(cache.headbandLine,7);
            layer(cache.faceLayer);
            stroke(cache.chinLine,5);
            transform(rotate(curl,547,177)*m);
            layer(cache.cowlickLayer);
        }
        void eye(const Matrix& face,bool right,float blink,Face mood,float gx,float gy) {
            // Keep the painted highlights and iris gradients. The eye whites cover
            // only the old iris, leaving the fringe, eyelids and brows in place.
            if(blink<=.02f && mood!=Face::Dizzy) {
                if(std::abs(gx)+std::abs(gy)<.01f) return;
                transform(face);
                if(right) {
                    fill(cache.rightWhite,brush(BWhite));
                    transform(scale(.94f,.94f,705,596)*move(13*gx-3,7*gy)*face);
                    layer(cache.rightIris);
                } else {
                    fill(cache.leftWhite,brush(BWhite));
                    transform(scale(.94f,.94f,482,603)*move(13*gx+3,7*gy)*face);
                    layer(cache.leftIris);
                }
                return;
            }
            transform(face);
            const auto& lidGeom=right?cache.rightLid:cache.leftLid;
            fill(lidGeom,brush(BSkin));
            float x=right?717.f:466.f,y=right?595.f:602.f;
            if(mood!=Face::Dizzy && blink<.73f) {
                // A short in-between drawing keeps a blink legible even at 20 Hz.
                transform(scale(1,1-.96f*blink,x,y)*face);
                layer(lidGeom);
                return;
            }
            transform(Matrix::Scale(right?-1.f:1.f,1.f)*move(x,y)*face);
            if(mood==Face::Dizzy) {
                stroke(cache.dizzySpiral,15,BDizzy);
            } else if(mood==Face::Happy) {
                stroke(cache.happyArc,19,BHappy);
                stroke(cache.happyLash,11,BHappy);
            } else {
                fill(cache.closedLid,brush(BClosedLid));
                stroke(cache.closedCrease,3,BClosedCrease);
            }
        }
        void sunnyEye(const Matrix& face,bool right,float blink,Face mood,float gx,float gy) {
            auto m=right?Matrix::Scale(-1,1)*move(1183,-6)*face:face;
            transform(m);
            // Remove the original sloping brow across both the skin and bangs.
            dc->DrawGeometry(cache.browCover[right].Get(),cache.fringeShade.Get(),7,round);
            fill(cache.forehead[right],brush(BSkin));
            transform(face);
            fill(right?cache.rightLid:cache.leftLid,brush(BSkin));
            transform(m);
            stroke(cache.hairline[right],4,BInk);
            transform(move(right?16.f:0.f,0)*m);
            fill(cache.brow,brush(BBrow));
            if(mood==Face::Dizzy || blink>=.73f) {
                transform(move(466,600)*m);
                if(mood==Face::Dizzy) stroke(cache.dizzySpiral,15,BDizzy);
                else {
                    stroke(cache.happyArc,18,BHappy);
                    stroke(cache.happyLash,10,BHappy);
                }
                return;
            }
            auto lid=scale(1,1-.96f*blink,467,600)*m;
            transform(lid);
            fill(cache.roundWhite,cache.eyeShade.Get());
            // Converge slightly at rest, then track together. Keep the catchlights
            // on the same side of both eyes even though the lashes are mirrored.
            const float light=right?-1.f:1.f;
            auto iris=move(474+light*gx*11,596+gy*5)*lid;
            transform(iris);
            shape(cache.iris,cache.irisShade.Get(),3,BIris);
            fill(cache.irisLight,brush(BGlaze));
            dot(3,35,18,13,BGlaze);
            dot(3,-2,11,14,BPupil);
            dot(-19*light,-30,12,12,BWhite);
            dot(4*light,-36,3.5f,3.5f,BWhite);
            dot(27*light,17,2.5f,2.5f,BSpark);
            transform(lid);
            fill(cache.lowerLid,brush(BSkin));
            fill(cache.roundLash,cache.lashShade.Get());
            stroke(cache.lashFold,3,BClosedCrease);
        }
        void sunnySmile(const Matrix& face,float amount) {
            transform(face);
            dot(596,662,48,16,BSkin);
            transform(scale(1,amount,595,657)*face);
            fill(cache.smile,brush(BMouthOuter));
            fill(cache.tongue,cache.lipShade.Get());
            fill(cache.tooth,brush(BWhite));
            stroke(cache.smile,2.5f,BSmile);
        }
        // Work in the turnaround sheet's coordinates so the smile follows
        // the same mirror, lean and pivot as the head in both spin and travel.
        void turnedSmile(const Matrix& body,bool profile) {
            transform(body);
            if(profile) {
                fill(cache.profileSkin,brush(BSkin));
                stroke(cache.profileBrow,2.5f,BBrow);
                dot(924,381,10,5,BSkin);
                sunnySmile(move(-595,-658)*Matrix::Scale(.24f,.34f)*
                           Matrix::Skew(12,0)*move(924,378)*body,1.f);
            } else {
                fill(cache.quarterSkin,brush(BSkin));
                stroke(cache.quarterBrow,2.5f,BBrow);
                fill(cache.farSkin,brush(BSkin));
                stroke(cache.farBrow,2,BBrow);
                sunnySmile(move(-595,-658)*Matrix::Scale(.48f,.51f)*move(317,373)*body,1.f);
            }
        }
        void expression(const Matrix& face,const Action& a,const Pose& pose) {
            float gx=pose.gazeX,gy=pose.gazeY;
            if(a.face==Face::Curious) { gx=-.9f;gy=-.9f; }
            if(pose.sunny) {
                sunnyEye(face,false,a.blink,a.face,gx,gy);
                sunnyEye(face,true,std::max(a.blink,a.wink),a.face,gx,gy);
            } else {
                eye(face,false,a.blink,a.face,gx,gy);
                eye(face,true,std::max(a.wink,a.blink),a.wink>.5f?Face::Happy:a.face,gx,gy);
            }
            if(a.mouth<.1f) return;
            transform(face);
            dot(596,662,45,15,BSkin);
            if(a.face==Face::Curious || (pose.clip==Clip::Wake && a.blink>.3f)) {
                dot(596,682,28*a.mouth+10,32*a.mouth+9,BLip);
                dot(596,682,28*a.mouth+5,32*a.mouth+4,BMouthMid);
                dot(596,685+11*a.mouth,20*a.mouth+6,14*a.mouth+4,BMouthLo);
            } else if(pose.sunny) {
                sunnySmile(face,a.mouth);
            } else {
                transform(scale(.82f+.18f*a.mouth,a.mouth,595,657)*face);
                shape(cache.mouthOuter,brush(BMouthOuter),5,BLip);
                fill(cache.mouthInner,brush(BMouthInner));
            }
        }
        void bubbleRaw(float x,float y,float r) {
            if(r<2) return;
            dot(x,y,r,r,BBub0);
            dot(x,y,r*.86f,r*.86f,BBub1);
            dot(x,y-r*.1f,r*.73f,r*.7f,BBub2);
            dot(x-r*.28f,y-r*.36f,r*.23f,r*.19f,BWhite);
            dot(x+r*.37f,y+r*.41f,r*.10f,r*.09f,BWhite);
        }
        void bubble(const Matrix& m,float x,float y,float r) {
            if(r<2) return;
            transform(m);
            bubbleRaw(x,y,r);
        }
        void glint(const Matrix& m,float x,float y,float r) {
            if(r<3) return;
            transform(Matrix::Scale(r/40,r/40)*move(x,y)*m);
            shape(cache.glintStar,brush(BGlintFill),5,BGlintOut);
        }
        void nap(const Pose& p,const Matrix& scene,bool effects) {
            const float intro=restIntro(p.clip);
            const float phase=std::max(0.f,(p.phase-intro)/(1-intro));
            float wave=tau*phase;
            auto original=art;
            art=repose;
            if(p.clip==Clip::Sit || (p.clip==Clip::Doze && p.phase<.08f)) {
                bool sleepy=p.clip==Clip::Doze;
                float land=sleepy?0.f:pulse(p.phase,.07f,.12f,.12f,.18f);
                float rise=1.60f+.014f*sinf(wave)-.074f*land;
                auto m=move(-383,-704)*Matrix::Scale(1.60f,rise)*move(625,1230)*scene;
                transform(rotate(6*sinf(wave*2),572,606)*m);
                fill(cache.sitTailBase,brush(BSitTail));
                layer(cache.sitTailLayer);
                transform(m);
                layer(cache.sitBodyLayer);
                art=original;
                float blink=sleepy?ease(p.phase,0,.055f):
                            1-ease(p.phase,.10f,.13f)+pulse(phase,.59f,.61f,.64f,.67f);
                auto face=Matrix::Scale(.606f,.606f)*move(9,10)*m;
                if(p.sunny) {
                    sunnyEye(face,false,blink,Face::Happy,0,0);
                    sunnyEye(move(7,0)*face,true,blink,Face::Happy,0,0);
                    sunnySmile(move(3,0)*face,.85f);
                    return;
                }
                eye(face,false,blink,Face::Proud,0,0);
                eye(move(7,0)*face,true,blink,Face::Proud,0,0);
                return;
            }
            bool sleeping=p.clip==Clip::Sleep;
            if(sleeping) {
                auto m=move(-1781,-678)*Matrix::Scale(1.63f,1.63f+.03f*sinf(wave))*move(625,1230)*scene;
                transform(rotate(6*sinf(wave-.6f),2041,522)*m);
                layer(cache.sleepTailLayer);
                transform(m);
                layer(cache.sleepBodyLayer);
            } else {
                float nod=.08f*pulse(p.phase,.07f,.13f,.13f,.2f);
                auto m=move(-1079,-704)*Matrix::Scale(1.60f,1.60f+.022f*sinf(wave)-nod)*move(625,1230)*scene;
                transform(rotate(4*sinf(wave-1),1244,645)*m);
                layer(cache.dozeTailLayer);
                transform(m);
                layer(cache.dozeBodyLayer);
            }
            art=original;
            if(!effects || p.phase<intro) return;
            for(int j=0;j<3;++j) {
                float u=fmodf(phase+j/3.f,1.f);
                float z=(.45f+.78f*u)*pulse(u,0,.16f,.78f,1);
                if(z<.04f) continue;
                float x=(sleeping?860.f:1000.f)+139*u+23*sinf(tau*u);
                float y=(sleeping?547.f:370.f)-271*u;
                transform(rotate(-11,0,0)*Matrix::Scale(z,z)*move(x,y)*scene);
                stroke(cache.sleepZ,21.f,BWhite);
                stroke(cache.sleepZ,11.f,BAccentBlue);
            }
        }
        // Successive three-quarter, profile and back drawings share a pivot at
        // the shoes. Projected width changes between the key angles.
        bool spin(const Pose& pose,const Matrix& scene,bool effects) {
            const float t=pose.phase;
            float cycle=2*ease(t,0,1);
            float angle=(cycle-floorf(cycle))*360;
            float yaw=angle>180?360-angle:angle;
            float arc=cycle*tau;
            float k=pulse(t,.03f,.21f,.76f,.97f);
            if(effects && k>0.f) {
                transform(scene);
                for(int j=0;j<4;++j) {
                    float u=arc+j*tau/4;
                    bubbleRaw(622+591*cosf(u),688+231*sinf(u*2),k*(21+10*cosf(u)));
                }
            }
            if(yaw<22.5f) return false;
            bool back=yaw>=135;
            bool profile=!back && yaw>=67.5f;
            Rect crop=back?Rect{1467,15,2056,710}:
                      profile?Rect{876,15,1359,710}:Rect{127,15,695,710};
            float pivot=back?1790.f:profile?1023.f:364.f;
            float width=1+.095f*(cosf(arc*2)-(back?1.f:profile?-1.f:0.f));
            float direction=angle>180 && !back?-1.f:1.f;
            float lift=k*(44+26*sinf(arc*2));
            auto m=move(-pivot,-700)*Matrix::Scale(direction*width*1.75f,1.75f)*
                   rotate(3*sinf(arc),0,0)*move(610,1231-lift)*scene;
            transform(m);
            dc->DrawBitmap(turn,&crop,1,D2D1_INTERPOLATION_MODE_LINEAR,&crop);
            if(pose.sunny && !back) turnedSmile(m,profile);
            return true;
        }
        void accents(const Pose& pose,const Action& a,const Matrix& body,const Matrix& face,
                     const Matrix& scene) {
            float t=pose.phase,w=t*tau;
            float k=pulse(t,.06f,.28f,.60f,.93f);
            switch(pose.clip) {
            case Clip::Left: case Clip::Right: {
                // A repeated tap can interrupt the previous splash during its hold.
                const bool outgoing=pose.blend<1 && aimedStrike(Look::Whale,pose.previous);
                const Clip clip=outgoing ? pose.previous : pose.clip;
                const int side=outgoing ? pose.previousStrikeSide : pose.strikeSide;
                const bool heavy=clip==Clip::Right;
                const bool right=side ? side>0 : heavy;
                const float sec=(outgoing ? pose.previousPhase : t)*info(clip).seconds;
                const float strength=outgoing ? 1-pose.blend : 1.f;
                const float flash=strength*pulse(sec,.052f,.067f,.097f,.19f);
                const float spray=strength*pulse(sec,.056f,.084f,.12f,.24f);
                if(spray<=0 && flash<=0) break;
                const auto palm=(right?a.right:a.left).hand;
                const auto m=move(palm.x,palm.y)*shoulderAt(body,right);
                const float radius=70+79*ease(sec,.06f,.22f);
                glint(m,heavy?99.f:84.f,-6,(heavy?67.f:52.f)*flash);
                if(spray<=0) break;
                for(int i=-1;i<=1;++i) {
                    transform(rotate(i*52.f,0,0)*m);
                    const float end=radius+(heavy?56:36)*spray;
                    dc->DrawLine({radius,0},{end,0},brush(BSea),19*spray,round);
                    dc->DrawLine({radius,0},{end,0},brush(BLight),11*spray,round);
                    bubbleRaw(end+29,-5,(i==0?22.f:16.f)*spray);
                }
                break;
            }
            case Clip::Drag: {
                const bool right=pose.gazeX>=0;
                const auto& arm=right?a.right:a.left;
                float theta=atan2f(arm.hand.y-arm.elbow.y,arm.hand.x-arm.elbow.x);
                transform(rotate(theta*360/tau,0,0)*move(arm.hand.x,arm.hand.y)*shoulderAt(body,right));
                bubbleRaw(159+17*cosf(w),-18+10*sinf(w),39+6*sinf(w));
                bubbleRaw(214,25+22*cosf(w),15);
                break;
            }
            case Clip::Both:
                glint(face,156,325,k*(68+11*sinf(w*3)));
                glint(face,1008,224,k*(54+13*cosf(w*3)));
                bubble(face,244,215,k*24);
                break;
            case Clip::Wake: case Clip::Meow: {
                float u=pulse(t,.08f,.26f,.73f,.95f);
                if(u<=0.f) break;
                for(float side:{-1.f,1.f}) {
                    glint(body,593+side*453,379-43*sinf(2*w+side),45*u);
                    transform(body);
                    bubbleRaw(593+side*536,741-58*cosf(w+side),33*u);
                    bubbleRaw(593+side*479,818+24*sinf(w),14*u);
                }
                break;
            }
            case Clip::Wait:
                transform(rotate(-12,0,0)*move(147,305+22*sinf(w))*scene);
                stroke(cache.waitQ,36.f,BWhite);
                dot(0,57,36.f*.6f,36.f*.6f,BWhite);
                stroke(cache.waitQ,22.f,BAccentBlue);
                dot(0,57,22.f*.6f,22.f*.6f,BAccentBlue);
                break;
            case Clip::Tumble:
                for(int j=0;j<3;++j) {
                    float u=3*w+tau*j/3;
                    glint(scene,587+431*cosf(u),166+56*sinf(u),
                          (41+11*sinf(u))*pulse(t,0,.15f,.80f,.98f));
                }
                break;
            case Clip::Scroll:
                if(k>0.f) {
                    transform(scene);
                    for(int j=0;j<4;++j) {
                        float u=pose.direction*(w+j*tau/4);
                        bubbleRaw(625+566*sinf(u),637-568*cosf(u),k*(24+13*cosf(u)));
                    }
                }
                break;
            default:break;
            }
        }
        void travel(const Pose& pose,const Matrix& scene) {
            const bool side=pose.facing==Facing::Left || pose.facing==Facing::Right;
            const bool away=pose.facing==Facing::Back;
            const bool mirror=pose.facing==Facing::Right || pose.facing==Facing::RightQuarter;
            const auto& view=side?cache.profile:away?cache.back:cache.quarter;
            // Keep the same supporting leg when changing speed, and ease the
            // stride length, bounce and arm swing into the new gait together.
            float run=pose.clip==Clip::Run?1.f:0.f;
            if(pose.previous==Clip::Walk || pose.previous==Clip::Run)
                run=mix(pose.previous==Clip::Run?1.f:0.f,run,pose.blend);
            const float t=tau*pose.phase, stride=sinf(t), swing=cosf(t);
            const float bounce=mix(11.f,28.f,run)*stride*stride;
            const float tilt=away?2.5f*stride:(side?-1.f:-.55f)*(mix(2.f,7.f,run)+1.5f*sinf(2*t));
            auto base=move(-view.center,-699)*Matrix::Scale(mirror?-1.75f:1.75f,1.75f)*
                      move(625,1231)*scene;
            auto body=rotate(tilt,view.center,592)*move(0,-bounce)*base;
            auto sheet=cache.travelArt.Get();
            transform(rotate(mix(6.f,10.f,run)*sinf(2*t-.8f),view.tailBase.x,view.tailBase.y)*body);
            fill(view.tail,sheet);
            // Feet pass each other on the ground and lift on the return stroke.
            // The far shoe is behind the near one, including on the mirrored pass.
            for(float sign:{-1.f,1.f}) {
                const auto& foot=sign<0?view.farFoot:view.nearFoot;
                float dx=sign*stride*(side?1.f:away?.09f:.34f)*mix(42.f,65.f,run);
                float lift=std::max(0.f,-sign*swing)*mix(19.f,30.f,run);
                float kick=sign*stride*mix(16.f,26.f,run)*(side?1.f:away?.1f:.4f);
                auto ankle=rotate(-kick,foot.x,664)*move(dx,-lift-bounce*.42f)*base;
                transform(move(foot.x,643)*ankle);
                shape(cache.stocking,brush(BSock),4);
                transform(ankle);
                fill(foot.shoe,sheet);
            }
            transform(body);
            fill(view.body,sheet);
            if(pose.sunny && !away) turnedSmile(body,side);
            if(side) {
                transform(body);
                fill(cache.sideBodice,brush(BSkirtBase));
                stroke(cache.sideSeam,4);
                fill(cache.sideApron,brush(BSock));
                stroke(cache.apronEdge,4);
                const auto sleeve=rotate(mix(32.f,52.f,run)*stride-18,1024,464)*body;
                transform(sleeve);
                stroke(cache.bentArm,51,BInk);
                stroke(cache.bentArm,44,BSleeve);
                transform(Matrix::Scale(.56f,.56f)*rotate(47,0,0)*move(1002,521)*sleeve);
                shape(cache.cuff,brush(BCuff),6);
                shape(cache.restMitten,brush(BSkin),6,BMittenOut);
            }
        }
        void actor(const Pose& pose,const Matrix& scene,bool effects) {
            if((pose.clip==Clip::Walk || pose.clip==Clip::Run) && pose.facing!=Facing::Front) {
                travel(pose,scene);
                return;
            }
            if((pose.clip==Clip::Sit && pose.phase>=.08f) || pose.clip==Clip::Doze || pose.clip==Clip::Sleep) {
                nap(pose,scene,effects);
                return;
            }
            if(pose.clip==Clip::Wake && pose.phase<.1f) {
                Pose seated;
                seated.clip=Clip::Doze;
                seated.phase=.3f;
                nap(seated,scene,false);
                return;
            }
            if(pose.clip==Clip::Spin && spin(pose,scene,effects)) return;
            auto a=motion(pose);
            float fit=1-.15f*fabsf(sinf(a.roll*tau/180));
            auto base=rotate(a.roll,625,637)*scale(fit,fit,625,637)*scene;
            auto feet=rotate(a.tilt,593,868)*move(0,a.bob*a.jump)*base;
            auto body=move(0,a.bob*(1-a.jump))*feet;
            auto face=rotate(a.nod,593,757)*move(a.turn,a.lift)*body;
            hair(body,a.hair,a.tail);
            leg(feet,false,31*a.step+14*a.jump,std::max(0.f,45*a.step));
            leg(feet,true,31*a.step-14*a.jump,std::max(0.f,-45*a.step));
            arm(body,a.left,false,true);
            arm(body,a.right,true,true);
            dress(body,a.skirt);
            if(pose.sunny) {
                transform(body);
                shape(cache.gem,brush(BSea),5,BGlintFill);
                dot(590,801,5,5,BLight);
            }
            head(face,a.curl,a.ears);
            expression(face,a,pose);
            if(aimedStrike(Look::Whale,pose.clip)) {
                // Use the same transformed hand centers for desktop and scaled Studio playback.
                for(bool side:{false,true}) {
                    const auto& limb=side?a.right:a.left;
                    const auto point=shoulderAt(body,side).TransformPoint(limb.hand);
                    cache.contacts.push_back({-1,point.x,point.y,0,side?"Hand.R":"Hand.L"});
                }
            }
            arm(body,a.left,false,false,pose.sunny);
            arm(body,a.right,true,false,pose.sunny);
            if(effects) accents(pose,a,body,face,scene);
        }
    };
    Painter g{dc,factory,art,round,repose,turn,locks,*this};
    g.actor(pose,scene,effects);
}

Whale::Whale(HINSTANCE module,ID3D11Device* device) {
    ComPtr<IDXGIDevice> dxgi;
    check(device->QueryInterface(IID_PPV_ARGS(&dxgi)),"Whale DXGI");
    check(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,factory.GetAddressOf()),"Whale factory");
    check(factory->CreateDevice(dxgi.Get(),&drawing),"Whale Direct2D");
    check(drawing->CreateDeviceContext(D2D1_DEVICE_CONTEXT_OPTIONS_NONE,&canvas),"Whale canvas");
    auto stroke=D::StrokeStyleProperties();
    stroke.startCap=stroke.endCap=D2D1_CAP_STYLE_ROUND;
    stroke.lineJoin=D2D1_LINE_JOIN_ROUND;
    check(factory->CreateStrokeStyle(stroke,nullptr,0,round.GetAddressOf()),"Whale stroke");
    ComPtr<IWICImagingFactory> wic;
    check(CoCreateInstance(CLSID_WICImagingFactory,nullptr,CLSCTX_INPROC_SERVER,IID_PPV_ARGS(&wic)),"Whale WIC");
    auto load=[&](int id,Bitmap& bitmap,UINT width,UINT height) {
        auto res=FindResourceW(module,MAKEINTRESOURCEW(id),RT_RCDATA);
        auto bytes=res?static_cast<BYTE*>(LockResource(LoadResource(module,res))):nullptr;
        if(!bytes) throw std::runtime_error("Missing whale artwork");
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapDecoder> decoder;
        ComPtr<IWICBitmapFrameDecode> frame;
        ComPtr<IWICFormatConverter> source;
        check(wic->CreateStream(&stream),"Whale stream");
        check(stream->InitializeFromMemory(bytes,SizeofResource(module,res)),"Whale PNG");
        check(wic->CreateDecoderFromStream(stream.Get(),nullptr,WICDecodeMetadataCacheOnLoad,&decoder),"Whale decoder");
        check(decoder->GetFrame(0,&frame),"Whale PNG frame");
        check(wic->CreateFormatConverter(&source),"Whale converter");
        check(source->Initialize(frame.Get(),GUID_WICPixelFormat32bppBGRA,WICBitmapDitherTypeNone,
                                     nullptr,0,WICBitmapPaletteTypeCustom),"Whale alpha");
        UINT w=0,h=0;
        check(source->GetSize(&w,&h),"Whale PNG size");
        if(w!=width || h!=height) throw std::runtime_error("Unexpected whale art dimensions");
        // Upload an owned copy at 96 DPI. Keeping a WIC-backed bitmap here can
        // crash Direct2D on teardown after the resource stream is released.
        std::vector<BYTE> rgba(size_t(w)*h*4);
        check(source->CopyPixels(nullptr,w*4,UINT(rgba.size()),rgba.data()),"Whale pixels");
        // The PNGs have very faint matte noise. Clamp just the two ends of
        // the alpha range before premultiplication so the desktop rim cannot
        // amplify stray texels into white specks.
        for(size_t i=0;i<rgba.size();i+=4) {
            unsigned a=rgba[i+3];
            if(a>246) rgba[i+3]=255;
            else if(a<17) std::memset(&rgba[i],0,4);
            else for(size_t c=0;c<3;++c) rgba[i+c]=BYTE((rgba[i+c]*a+127)/255);
        }
        auto properties=D::BitmapProperties(D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
        check(canvas->CreateBitmap(D::SizeU(w,h),rgba.data(),w*4,&properties,bitmap.GetAddressOf()),"Whale bitmap");
    };
    load(ID_WHALE,front,1254,1254);
    load(ID_WHALE_REST,rest,2172,724);
    load(ID_WHALE_TURN,turn,2172,724);
    check(canvas->CreateBitmapBrush(front.Get(),&illustration),"Whale layers");
    check(canvas->CreateBitmapBrush(rest.Get(),&repose),"Whale seated layers");
    D2D1_GRADIENT_STOP colors[]={{0,D::ColorF(0x33468e)},{.42f,D::ColorF(0x4256a4)},
                                 {.86f,D::ColorF(0x497cc7)},{1,D::ColorF(0x549ddc)}};
    ComPtr<ID2D1GradientStopCollection> ramp;
    check(canvas->CreateGradientStopCollection(colors,ARRAYSIZE(colors),&ramp),"Whale colors");
    check(canvas->CreateLinearGradientBrush(D::LinearGradientBrushProperties({0,558},{0,1049}),
                                           ramp.Get(),&locks),"Whale hair");
    cache=std::make_unique<Cache>(factory.Get(),canvas.Get());
    check(canvas->CreateBitmapBrush(turn.Get(),&cache->travelArt),"Whale travel layers");
}

Whale::~Whale()=default;

const std::vector<JointPoint>& Whale::contacts() const { return cache->contacts; }

void Whale::releaseTargets() {
    if(cache) cache->clearTargets();
}

void Whale::draw(ID3D11RenderTargetView* target,const Pose& pose,const Shot& shot,int samples) {
    auto* output=cache->targetFor(canvas.Get(),target);
    canvas->SetTarget(output);
    canvas->BeginDraw();
    canvas->SetTransform(Matrix::Identity());
    canvas->Clear(D::ColorF(0,0.f));
    canvas->PushAxisAlignedClip(D::RectF(0,0,float(shot.width*samples),float(shot.height*samples)),
                                D2D1_ANTIALIAS_MODE_ALIASED);
    float ratio=samples*shot.size/1188.f;
    auto scene=move(-625,-637)*Matrix::Scale(ratio,ratio)*move(.5f*shot.width*samples,.5f*shot.height*samples);
    try {
        cache->contacts.clear();
        cache->drawActor(canvas.Get(),factory.Get(),illustration.Get(),round.Get(),
                         repose.Get(),turn.Get(),locks.Get(),pose,scene,shot.effects);
        for(auto& point:cache->contacts) {
            point.x/=samples;
            point.y/=samples;
        }
    } catch(...) {
        canvas->PopAxisAlignedClip();
        canvas->EndDraw();
        canvas->SetTarget(nullptr);
        cache->clearTargets();
        throw;
    }
    canvas->PopAxisAlignedClip();
    auto result=canvas->EndDraw();
    canvas->SetTarget(nullptr);
    if(FAILED(result)) cache->clearTargets();
    check(result,"Whale draw");
}
