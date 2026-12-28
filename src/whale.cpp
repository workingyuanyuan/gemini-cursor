#include "whale.h"
#include "resource.h"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <initializer_list>
#include <stdexcept>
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

// Screen-space arm joints relative to the shoulder, positive x points outwards.
struct Arm {
    Point elbow{63,33}, hand{24,100};
    float finger=0;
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

Action sample(Clip clip,float t,const Pose& pose) {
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
        a.mouth=run?.68f+.18f*s:.29f;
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
    case Clip::Left: case Clip::Right: case Clip::Drag: {
        bool chasing=clip==Clip::Drag;
        float k=chasing?1.f:effort;
        float dir=chasing?sign:(clip==Clip::Right?1.f:-1.f);
        Arm& arm=dir<0?a.left:a.right;
        float dy=chasing?pose.gazeY*85+20*s:-65.f+pose.gazeY*65;
        arm.reach({105,19+dy*.45f},{218,dy},k,1);
        a.tilt+=dir*k*6;
        a.nod=-dir*k*11;
        a.ears+=10*k;
        a.tail+=11*k;
        a.mouth=.86f*k;
        if(clip==Clip::Right) a.wink=pulse(t,.12f,.22f,.62f,.79f);
        if(chasing) {
            a.step=s*.78f;
            a.skirt=4*s;
            a.bob-=18-18*cosf(2*w);
        }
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
        a.mouth=k;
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
    Action b=sample(pose.clip,pose.phase,pose);
    float k=pose.blend;
    if(k>=1) return b;
    Action a=sample(pose.previous,pose.previousPhase,pose);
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
    }
    if(k<.5f) b.face=a.face;
    return b;
}

struct Painter {
    ID2D1DeviceContext* dc;
    ID2D1Factory* factory;
    ID2D1SolidColorBrush* paint;
    ID2D1BitmapBrush* art;
    ID2D1StrokeStyle* round;
    ID2D1BitmapBrush* repose;
    ID2D1Bitmap* turn;
    ID2D1LinearGradientBrush* locks;

    ID2D1Brush* color(unsigned rgb,float opacity=1) {
        paint->SetColor(D::ColorF(rgb,opacity));
        return paint;
    }
    void transform(const Matrix& m) { dc->SetTransform(m); }
    void path(Path segments,ID2D1Brush* fill,float weight=0,unsigned outline=ink) {
        ComPtr<ID2D1PathGeometry> shape;
        ComPtr<ID2D1GeometrySink> lines;
        check(factory->CreatePathGeometry(&shape),"Whale path");
        check(shape->Open(&lines),"Whale path sink");
        const auto start=segments.begin();
        lines->BeginFigure(start->end,fill?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
        for(auto s=start+1;s!=segments.end();++s) {
            if(s->cubic) lines->AddBezier({s->a,s->b,s->end});
            else lines->AddLine(s->end);
        }
        lines->EndFigure(fill?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
        check(lines->Close(),"Whale contour");
        if(fill) dc->FillGeometry(shape.Get(),fill);
        if(weight) dc->DrawGeometry(shape.Get(),color(outline),weight,round);
    }
    void line(Path p,float width,unsigned rgb=ink) { path(p,nullptr,width,rgb); }
    void dot(float x,float y,float rx,float ry,unsigned rgb,float opacity=1) {
        dc->FillEllipse({{x,y},rx,ry},color(rgb,opacity));
    }
    void layer(Path p) { path(p,art); }
    // Complete the shapes covered by the face, sleeves and skirt in the
    // painting. The inner and outer locks pivot independently at the crown.
    void hair(const Matrix& body,float sway,float flick) {
        transform(rotate(flick,810,1085)*body);
        path({{649,1006},{838,1125,989,987,1008,922},
              {1016,872,907,876,980,744},{985,734,990,738,997,743},
              {1042,780,1052,796,1060,827},{1081,795,1129,794,1162,774},
              {1186,757,1188,858,1122,899},{1087,923,1065,905,1053,935},
              {1010,1132,861,1195,690,1121}},color(0x393e78),8);
        path({{975,985},{1029,917,1008,900,987,877},{1050,922},
              {1064,917,1089,913,1115,897},{1062,917,1052,889,1039,940},
              {1002,1077,885,1177,752,1135},{870,1145,983,1056,1002,983}},
             color(0x323872));

        transform(rotate(sway,592,557)*body);
        path({{297,422},{251,588,281,679,222,736},
              {146,794,148,909,221,908},{200,943,217,1048,321,1038},
              {484,1011,671,1064,802,1038},{914,1058,963,972,922,906},
              {863,828,979,830,947,738},{936,702,875,647,884,473}},
             color(0x2f4892),8);
        // The gap inside the left curl stays open to the background.
        path({{338,477},{281,548,281,665,230,720},{192,755,124,789,150,861},
              {159,885,182,901,207,903},{134,924,148,1022,205,1034},
              {195,1009,202,980,211,963},{200,1023,242,1041,275,1050},
              {273,1064,257,1070,237,1071},{254,1094,296,1087,325,1057},
              {318,1047,331,1027,354,1013},{264,1039,268,936,380,883},
              {455,848,502,626,468,505}},
             locks,7);
        dc->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_COPY);
        path({{223,779},{195,800,150,853,218,885},{205,861,210,816,223,779}},color(0,0));
        dc->SetPrimitiveBlend(D2D1_PRIMITIVE_BLEND_SOURCE_OVER);
        line({{223,779},{195,800,150,853,218,885},{205,861,210,816,223,779}},6);
        path({{257,860},{244,893,214,887,187,927},{151,969,165,1014,199,1029},
              {186,997,204,960,216,948},{196,993,225,1040,279,1046},
              {280,1061,265,1073,246,1074},{275,1093,321,1066,321,1047},
              {321,1035,328,1028,337,1022},{263,1026,278,936,303,904},
              {264,932,263,954,244,960},{249,930,241,918,257,860}},color(0x69bdf0));
        path({{852,465},{893,630,897,653,935,714},
              {986,797,890,808,907,875},{919,902,1001,950,940,996},
              {921,1013,904,1016,893,1011},{857,1060,806,1061,783,1041},
              {867,995,831,920,773,889},{725,851,673,677,702,513}},locks,7);
        path({{868,882},{923,910,960,986,874,1039},
              {859,1049,819,1052,805,1042},{850,1011,838,999,841,980},
              {870,986,902,949,868,882}},color(0x69bdf0));
        line({{877,1041},{923,1007,944,946,901,898}},5);
        // Face-framing curls in the original two blues.
        for(float side:{-1.f,1.f}) {
            transform(Matrix::Scale(side,1)*move(590,0)*rotate(sway*.54f,594,582)*body);
            path({{229,599},{294,637,294,768,248,799},
                  {261,832,279,838,296,833},{283,860,268,864,248,867},
                  {253,872,256,875,261,875},{202,887,153,799,187,724},
                  {207,680,198,662,201,606}},locks,7);
            path({{251,734},{256,812,246,825,291,838},
                  {278,854,253,870,225,860},{236,867,240,869,248,873},
                  {223,878,194,848,188,830},{193,777,232,791,251,734}},
                 color(0x69bdf0));
            line({{249,866},{228,865,218,849,215,836}},5,0x1a2c63);
        }
    }
    void dress(const Matrix& body,float flare) {
        transform(body);
        path({{533,716},{642,716},{640,797},{594,823},{537,796}},color(skin),6);
        path({{481,805},{469,762,493,741,535,763},{595,794},
              {652,762,720,740,701,810},{676,891},{509,891}},color(0x353773),6);
        layer({{494,774},{540,775},{596,791},{650,773},{694,773},{710,817},
               {697,857},{672,864},{660,915},{522,915},{510,868},{486,848},{475,817}});
        transform(rotate(flare,593,905)*body);
        path({{527,889},{459,923,391,956,344,1022},{815,1024},
              {801,990,737,945,654,889}},color(0x383e78),7);
        layer({{522,890},{658,890},{663,908},{679,916},{699,945},
               {725,961},{757,956},{815,1003},{851,1035},
               {860,1070,824,1089,806,1097},{796,1114,755,1116,747,1118},
               {737,1139,681,1151,644,1148},{613,1166,565,1162,534,1150},
               {472,1152,446,1140,432,1127},{395,1125,368,1102,365,1093},
               {326,1082,307,1054,322,1031},{361,983,412,962,441,952},
               {459,960},{482,942},{505,914}});
    }
    void leg(const Matrix& feet,bool right,float stride,float lift) {
        const float x=right?685.f:495.f;
        transform(rotate(stride,x,1095)*move(0,-lift)*feet);
        // Extend each sock past the hem as the skirt rocks.
        if(right) {
            path({{605,997},{708,1002},{729,1185},{664,1195}},color(0xfaf5fc),6);
            layer({{658,1168},{730,1168},{768,1203},{770,1250},{630,1250}});
        } else {
            path({{473,1002},{575,997},{517,1195},{449,1185}},color(0xfaf5fc),6);
            layer({{449,1168},{523,1168},{555,1250},{408,1250},{418,1203}});
        }
    }
    void arm(const Matrix& body,const Arm& limb,bool right,bool upper) {
        const auto shoulder=Matrix::Scale(right?1.f:-1.f,1.f)*move(right?688.f:493.f,825)*body;
        const auto e=limb.elbow,h=limb.hand;
        transform(shoulder);
        float dx=h.x-e.x,dy=h.y-e.y;
        float length=std::hypot(dx,dy);
        Point cuff=mix(h,e,std::min(38.f/std::max(length,1.f),.78f));
        if(upper) {
            for(float weight:{98.f,86.f})
                line({{0,0},{.45f*e.x,.4f*e.y-10,e.x,e.y,e.x,e.y},{cuff.x,cuff.y}},
                     weight,weight>90?ink:0x393b76);
            line({{9,-16},{.42f*e.x,.4f*e.y-23,e.x-12,e.y-20,e.x-7,e.y-19}},15,0x434582);
            return;
        }
        auto wrist=Matrix::Rotation(atan2f(-dx,dy)*360/tau)*move(h.x,h.y)*shoulder;
        transform(wrist);
        // Cuff opening and the little mitten. The index finger unfolds on point.
        path({{-44,-52},{-32,-69,33,-69,44,-52},{44,-16},{30,-4,-30,-4,-44,-16}},
             color(0xfff9ff),6);
        float tip=limb.finger*57;
        path({{-35,-8},{-35,-36,33,-36,35,-8},{36,7+tip},
              {36,31+tip,8,34+tip,8,17+tip},{8,26},
              {-1,34,-10,30,-13,27},{-25,28,-37,15,-35,-8}},color(skin),6,0x271629);
        if(tip>12) {
            line({{8,23},{8,6}},4,0xb36e65);
            line({{-13,26},{-12,16}},3,0xb36e65);
        }
    }

    void head(const Matrix& m,float curl,float fins) {
        for(float side:{-1.f,1.f}) {
            transform(rotate(-fins,306,588)*Matrix::Scale(side,1)*move(594,-8*side)*m);
            path({{267,456},{359,476,374,534,466,565},
                  {519,582,452,633,416,631},{399,650,357,648,348,641},
                  {311,652,270,621,266,591}},color(0xc9cbf1),7);
            path({{268,459},{341,453,373,532,466,565},
                  {528,587,421,614,386,596},{358,603,336,600,322,589},
                  {302,598,272,580,265,567}},color(0x3c427e),7);
        }
        transform(m);
        // The headband under the moving cowlick.
        path({{471,179},{504,152,542,156,573,164},{579,221},{470,230}},color(0xfaf5fb));
        line({{468,178},{494,160,528,155,557,169}},7);
        layer({{247,260},{321,245},{379,193},{420,192},{477,170},{541,167},{562,157},{623,87},
               {916,164},{919,362},{983,402},{985,482},{944,496},
               {903,475},{896,514},{896,627,864,658,850,680},
               {832,702,802,714,775,720},{739,770,635,773,591,773},
               {476,775,414,742,393,708},{326,704,287,676,264,620},
               {231,607,230,566,243,501},{212,479}});
        line({{409,726},{476,791,720,790,764,731}},5);
        transform(rotate(curl,547,177)*m);
        layer({{215,15},{604,16},{561,160},{552,206,542,210,536,219},
               {548,181,540,169,533,151},{418,140},{388,182},{320,202},{317,260},{214,264}});
    }
    void eye(const Matrix& face,bool right,float blink,Face mood,float gx,float gy) {
        transform(face);
        // Keep the painted highlights and iris gradients. The eye whites cover
        // only the old iris, leaving the fringe, eyelids and brows in place.
        if(blink<=.02f && mood!=Face::Dizzy) {
            if(std::abs(gx)+std::abs(gy)<.01f) return;
            if(right) {
                path({{650,594},{650,563,670,537,705,538},{740,537,763,565,763,596},
                      {763,629,746,654,712,654},{667,654,649,635,650,594}},color(0xffffff));
                transform(scale(.94f,.94f,705,596)*move(13*gx-3,7*gy)*face);
                layer({{654,595},{654,564,672,540,705,541},{736,540,759,565,759,596},
                       {759,628,742,651,712,651},{669,651,652,632,654,595}});
            } else {
                path({{425,601},{425,566,451,544,477,544},{519,544,540,576,540,606},
                      {540,645,517,660,477,660},{442,663,422,638,425,601}},color(0xffffff));
                transform(scale(.94f,.94f,482,603)*move(13*gx+3,7*gy)*face);
                layer({{428,601},{429,567,452,547,477,547},{514,547,536,573,536,606},
                       {536,641,519,655,480,657},{451,661,426,639,428,601}});
            }
            return;
        }
        auto lid=[&](ID2D1Brush* brush) {
            if(right)
                path({{644,553},{668,509},{750,508},{765,521},{806,563},{806,599},
                      {782,650},{726,653},{642,646}},brush);
            else
                path({{371,583},{407,529},{423,507},{491,518},{542,578},
                      {545,648},{485,661},{426,659},{381,625}},brush);
        };
        lid(color(skin));
        float x=right?717.f:466.f,y=right?595.f:602.f;
        auto m=Matrix::Scale(right?-1.f:1.f,1.f)*move(x,y)*face;
        transform(m);
        if(mood==Face::Dizzy) {
            line({{7,3},{6,-18,-21,-9,-18,9},{-13,39,36,32,34,-3},
                  {32,-60,-60,-56,-55,11},{-51,53,-10,68,33,49}},15,0x3e2940);
        } else if(blink<.73f) {
            // A short in-between drawing keeps a blink legible even at 20 Hz.
            transform(scale(1,1-.96f*blink,x,y)*face);
            lid(art);
        } else if(mood==Face::Happy) {
            line({{-54,23},{-36,-29,27,-32,51,13}},19,0x25152b);
            line({{-47,8},{-65,4}},11,0x25152b);
        } else {
            path({{-76,3},{-47,17,1,20,56,-6},{59,1},
                  {30,34,-14,43,-54,29},{-75,31},{-66,21}},color(0x231629));
            line({{-44,-5},{-15,4,12,0,32,-9}},3,0xf59c8f);
        }
    }
    void expression(const Matrix& face,const Action& a,const Pose& pose) {
        float gx=pose.gazeX,gy=pose.gazeY;
        if(a.face==Face::Curious) { gx=-.9f;gy=-.9f; }
        eye(face,false,a.blink,a.face,gx,gy);
        eye(face,true,std::max(a.wink,a.blink),a.wink>.5f?Face::Happy:a.face,gx,gy);
        if(a.mouth<.1f) return;
        transform(face);
        dot(596,662,45,15,skin);
        if(a.face==Face::Curious || (pose.clip==Clip::Wake && a.blink>.3f)) {
            dot(596,682,28*a.mouth+10,32*a.mouth+9,lip);
            dot(596,682,28*a.mouth+5,32*a.mouth+4,0xed7477);
            dot(596,685+11*a.mouth,20*a.mouth+6,14*a.mouth+4,0xffb2a2);
        } else {
            transform(scale(.82f+.18f*a.mouth,a.mouth,595,657)*face);
            path({{548,654},{574,661,618,657,641,651},
                  {644,733,550,738,548,654}},color(0xbe515c),5,lip);
            path({{557,681},{575,671,609,665,633,681},{618,720,574,728,557,681}},color(0xff9e95));
        }
    }
    void bubble(const Matrix& m,float x,float y,float r) {
        if(r<2) return;
        transform(m);
        dot(x,y,r,r,0x315fb4);
        dot(x,y,r*.86f,r*.86f,0x8adaff);
        dot(x,y-r*.1f,r*.73f,r*.7f,0xbceaff);
        dot(x-r*.28f,y-r*.36f,r*.23f,r*.19f,0xffffff);
        dot(x+r*.37f,y+r*.41f,r*.10f,r*.09f,0xffffff);
    }
    void glint(const Matrix& m,float x,float y,float r) {
        if(r<3) return;
        transform(Matrix::Scale(r/40,r/40)*move(x,y)*m);
        path({{0,-48},{6,-12,10,-8,36,0},{10,6,6,15,0,48},
              {-6,15,-10,6,-36,0},{-10,-8,-6,-12,0,-48}},
             color(0xffdb73),5,0xb06432);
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
            path({{527,609},{611,571},{605,606},{563,645},{534,644}},color(0x383e79));
            layer({{536,651},{588,586},{593,518},{573,488},{577,425},{706,423},
                   {706,637},{562,665}});
            transform(m);
            layer({{48,20},{687,20},{684,419},{573,431},{573,471},{577,502},{566,543},{559,552},
                   {627,598,541,620,554,638},{556,656},{554,720},{48,720}});
            art=original;
            float blink=sleepy?ease(p.phase,0,.055f):
                        1-ease(p.phase,.10f,.13f)+pulse(phase,.59f,.61f,.64f,.67f);
            auto face=Matrix::Scale(.606f,.606f)*move(9,10)*m;
            eye(face,false,blink,Face::Proud,0,0);
            eye(move(7,0)*face,true,blink,Face::Proud,0,0);
            return;
        }
        bool sleeping=p.clip==Clip::Sleep;
        if(sleeping) {
            auto m=move(-1781,-678)*Matrix::Scale(1.63f,1.63f+.03f*sinf(wave))*move(625,1230)*scene;
            transform(rotate(6*sinf(wave-.6f),2041,522)*m);
            layer({{1967,317},{2130,302},{2120,549},{2041,561},{2012,518},
                   {2033,493},{2036,440},{1969,380}});
            transform(m);
            layer({{1446,146},{1953,146},{1968,388},{1988,419},{1996,458},
                   {2028,489},{2020,521},{2056,563},{2114,595},{2113,696},{1446,696}});
        } else {
            float nod=.08f*pulse(p.phase,.07f,.13f,.13f,.2f);
            auto m=move(-1079,-704)*Matrix::Scale(1.60f,1.60f+.022f*sinf(wave)-nod)*move(625,1230)*scene;
            transform(rotate(4*sinf(wave-1),1244,645)*m);
            layer({{1217,683},{1241,633},{1276,624},{1281,597},{1275,550},
                   {1285,521},{1406,530},{1411,689}});
            transform(m);
            layer({{744,31},{1374,31},{1374,487},{1275,508},{1275,527},{1266,557},{1278,580},
                   {1278,609},{1258,627},{1241,636},{1246,653},{1223,700},{744,720}});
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
            for(float thick:{21.f,11.f})
                line({{-25,-28},{25,-28},{-25,28},{25,28}},thick,thick>15?0xffffff:0x4767bf);
        }
    }
    // Successive three-quarter, profile and back drawings share a pivot at
    // the shoes. Projected width changes between the key angles.
    bool spin(float t,const Matrix& scene,bool effects) {
        float cycle=2*ease(t,0,1);
        float angle=(cycle-floorf(cycle))*360;
        float yaw=angle>180?360-angle:angle;
        float arc=cycle*tau;
        float k=pulse(t,.03f,.21f,.76f,.97f);
        if(effects) {
            for(int j=0;j<4;++j) {
                float u=arc+j*tau/4;
                bubble(scene,622+591*cosf(u),688+231*sinf(u*2),k*(21+10*cosf(u)));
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
        return true;
    }
    void accents(const Pose& pose,const Action& a,const Matrix& body,const Matrix& face,
                 const Matrix& scene) {
        float t=pose.phase,w=t*tau;
        float k=pulse(t,.06f,.28f,.60f,.93f);
        switch(pose.clip) {
        case Clip::Left: case Clip::Right: case Clip::Drag: {
            bool drag=pose.clip==Clip::Drag;
            bool right=pose.clip==Clip::Right || (drag && pose.gazeX>=0);
            auto& arm=right?a.right:a.left;
            auto m=Matrix::Scale(right?1.f:-1.f,1.f)*move(right?688.f:493.f,825)*body;
            float theta=atan2f(arm.hand.y-arm.elbow.y,arm.hand.x-arm.elbow.x);
            auto hand=rotate(theta*360/tau,0,0)*move(arm.hand.x,arm.hand.y)*m;
            if(drag) {
                bubble(hand,159+17*cosf(w),-18+10*sinf(w),39+6*sinf(w));
                bubble(hand,214,25+22*cosf(w),15);
            } else {
                glint(hand,154,-21,47*k);
                bubble(hand,210,21,17*k);
                bubble(hand,144,-110,22*k);
            }
            break;
        }
        case Clip::Both:
            glint(face,156,325,k*(68+11*sinf(w*3)));
            glint(face,1008,224,k*(54+13*cosf(w*3)));
            bubble(face,244,215,k*24);
            break;
        case Clip::Wake: case Clip::Meow:
            for(float side:{-1.f,1.f}) {
                float u=pulse(t,.08f,.26f,.73f,.95f);
                glint(body,593+side*453,379-43*sinf(2*w+side),45*u);
                bubble(body,593+side*536,741-58*cosf(w+side),33*u);
                bubble(body,593+side*479,818+24*sinf(w),14*u);
            }
            break;
        case Clip::Wait:
            transform(rotate(-12,0,0)*move(147,305+22*sinf(w))*scene);
            for(float thick:{36.f,22.f}) {
                unsigned c=thick>30?0xffffff:0x4767bf;
                line({{-39,-32},{-39,-98,45,-87,42,-42},{40,-7,0,-12,0,18}},thick,c);
                dot(0,57,thick*.6f,thick*.6f,c);
            }
            break;
        case Clip::Tumble:
            for(int j=0;j<3;++j) {
                float u=3*w+tau*j/3;
                glint(scene,587+431*cosf(u),166+56*sinf(u),
                      (41+11*sinf(u))*pulse(t,0,.15f,.80f,.98f));
            }
            break;
        case Clip::Scroll:
            for(int j=0;j<4;++j) {
                float u=pose.direction*(w+j*tau/4);
                bubble(scene,625+566*sinf(u),637-568*cosf(u),k*(24+13*cosf(u)));
            }
            break;
        default:break;
        }
    }
    void actor(const Pose& pose,const Matrix& scene,bool effects) {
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
        if(pose.clip==Clip::Spin && spin(pose.phase,scene,effects)) return;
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
        head(face,a.curl,a.ears);
        expression(face,a,pose);
        arm(body,a.left,false,false);
        arm(body,a.right,true,false);
        if(effects) accents(pose,a,body,face,scene);
    }
};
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
    check(canvas->CreateSolidColorBrush(D::ColorF(ink),&paint),"Whale paint");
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
}

void Whale::draw(ID3D11RenderTargetView* target,const Pose& pose,const Shot& shot,int samples) {
    ComPtr<ID3D11Resource> pixels;
    target->GetResource(&pixels);
    ComPtr<IDXGISurface> surface;
    check(pixels.As(&surface),"Whale surface");
    auto props=D::BitmapProperties1(D2D1_BITMAP_OPTIONS_TARGET|D2D1_BITMAP_OPTIONS_CANNOT_DRAW,
                                  D::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM,D2D1_ALPHA_MODE_PREMULTIPLIED));
    ComPtr<ID2D1Bitmap1> output;
    check(canvas->CreateBitmapFromDxgiSurface(surface.Get(),&props,&output),"Whale target");
    canvas->SetTarget(output.Get());
    canvas->BeginDraw();
    canvas->SetTransform(Matrix::Identity());
    canvas->Clear(D::ColorF(0,0.f));
    canvas->PushAxisAlignedClip(D::RectF(0,0,float(shot.width*samples),float(shot.height*samples)),
                                D2D1_ANTIALIAS_MODE_ALIASED);
    Painter g{canvas.Get(),factory.Get(),paint.Get(),illustration.Get(),round.Get(),repose.Get(),turn.Get(),locks.Get()};
    float ratio=samples*shot.size/1188.f;
    auto scene=move(-625,-637)*Matrix::Scale(ratio,ratio)*move(.5f*shot.width*samples,.5f*shot.height*samples);
    try {
        g.actor(pose,scene,shot.effects);
    } catch(...) {
        canvas->PopAxisAlignedClip();
        canvas->EndDraw();
        canvas->SetTarget(nullptr);
        throw;
    }
    canvas->PopAxisAlignedClip();
    auto result=canvas->EndDraw();
    canvas->SetTarget(nullptr);
    check(result,"Whale draw");
}
