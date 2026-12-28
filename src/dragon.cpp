#include "dragon.h"
#include <algorithm>
#include <cmath>
#include <initializer_list>
#include <stdexcept>
#include <wrl/client.h>

namespace {
namespace D=D2D1;
using Matrix=D::Matrix3x2F;
using Point=D2D1_POINT_2F;
using Microsoft::WRL::ComPtr;
using Geometry=ComPtr<ID2D1PathGeometry>;
constexpr float tau=6.28318531f;
Matrix move(float x,float y) { return Matrix::Translation(x,y); }
Matrix turn(float a,float x,float y) { return Matrix::Rotation(a,{x,y}); }
Matrix scale(float x,float y,float cx,float cy) { return Matrix::Scale(x,y,{cx,cy}); }
float mix(float a,float b,float f) { return a+(b-a)*f; }
Point mix(Point a,Point b,float f) { return {mix(a.x,b.x,f),mix(a.y,b.y,f)}; }
float ease(float t,float a,float b) {
    float k=std::clamp((t-a)/(b-a),0.f,1.f);
    return k*k*(3-2*k);
}
float pulse(float t,float a,float b,float c,float d) { return ease(t,a,b)*(1-ease(t,c,d)); }

struct Segment {
    Point end, a{}, b{};
    bool curve=false;
    Segment(float x,float y):end{x,y} {}
    Segment(float x1,float y1,float x2,float y2,float x,float y):
        end{x,y},a{x1,y1},b{x2,y2},curve(true) {}
};

struct Action {
    float bob=0, jump=0, nod=0, roll=0, flap=0, wag=0, curl=0, stride=0;
    float sit=0, nap=0, blink=0, wink=0, happy=0, dizzy=0, spin=0;
    float faceX=0, faceY=0, reach=0;
    Point left{},right{};
};

Action motion(const Pose& pose,bool girl,Clip clip,float t,int strikeSide) {
    const float w=t*tau, s=sinf(w), c=cosf(w);
    const float effort=pulse(t,0,.28f,.62f,1);
    const float follow=pose.gazeX<0?-1.f:1.f;
    Action a;
    a.left=girl?Point{414,827}:Point{300,865};
    a.right=girl?Point{750,1042}:Point{470,1185};
    a.bob=8*s;
    a.flap=6*sinf(w*2);
    a.wag=6*s;
    a.curl=5*c;
    a.faceX=pose.gazeX;
    a.faceY=pose.gazeY;
    a.nod=1.5f*pose.lean;
    switch(clip) {
    case Clip::Idle:
        a.blink=pulse(t,.27f,.29f,.30f,.32f)+pulse(t,.78f,.8f,.81f,.83f);
        break;
    case Clip::Walk: case Clip::Run: {
        float power=clip==Clip::Run?1.f:.58f;
        float direction=pose.facing==Facing::Right || pose.facing==Facing::RightQuarter?1.f:
                        pose.facing==Facing::Left || pose.facing==Facing::LeftQuarter?-1.f:0.f;
        bool quarter=pose.facing==Facing::LeftQuarter || pose.facing==Facing::RightQuarter;
        a.faceX=direction*(quarter?.65f:1.f);
        a.faceY=pose.facing==Facing::Back?-1.f:0.f;
        a.stride=s*power;
        a.jump=-power*(26-26*cosf(2*w));
        a.roll=a.faceX*power*4;
        a.nod=3*a.stride;
        a.wag=9*c*power;
        a.flap=15*power*cosf(2*w);
        a.left={372-60*a.stride,1020+95*a.stride};
        a.right={girl?785-60*a.stride:595-60*a.stride,1020-95*a.stride};
        break;
    }
    case Clip::Sit: case Clip::Doze: case Clip::Sleep: case Clip::Wake: {
        bool wake=clip==Clip::Wake;
        float down=wake?1-ease(t,0,.38f):clip==Clip::Sit?ease(t,0,restIntro(clip)):1.f;
        float drowsy=clip==Clip::Sit?0.f:clip==Clip::Doze?ease(t,0,restIntro(clip)):down;
        float breath=clip==Clip::Sit || clip==Clip::Doze?
            sinf(tau*(t-restIntro(clip))/(1-restIntro(clip))):s;
        a.sit=down;
        a.nap=clip==Clip::Sleep || wake?down:drowsy*(.3f+.18f*breath);
        a.blink=drowsy*(clip==Clip::Doze?.8f+.2f*breath:1.f);
        a.nod=(5+4*breath)*drowsy;
        a.flap=down*18;
        a.wag=down*(-9+3*breath);
        a.curl=3*breath;
        a.bob=10*breath;
        a.left=mix(a.left,{girl?465.f:408.f,girl?997.f:1075.f},down);
        a.right=mix(a.right,{girl?695.f:575.f,girl?997.f:1075.f},down);
        if(wake) {
            a.jump=-60*effort;
            a.left=mix(a.left,{259,671},effort);
            a.right=mix(a.right,{858,671},effort);
            a.flap+=23*effort;
            a.happy=effort;
        }
        break;
    }
    case Clip::Left: case Clip::Right: {
        const float age=t*info(clip).seconds;
        const bool heavy=clip==Clip::Right;
        const int side=strikeSide?strikeSide:heavy?1:-1;
        const float hit=pulse(age,float(strikeWindup),float(strikeImpact),float(strikeHold),float(strikeRelease));
        const float recoil=pulse(age,.1f,.2f,.24f,.45f);
        a.reach=hit;
        a.wink=heavy?pulse(age,.02f,.06f,.19f,.33f):0;
        a.bob=hit*26-16*recoil;
        a.nod=side*(4*hit-3*recoil);
        a.wag=-7*hit;
        a.flap=18*(hit-recoil);
        a.faceX=mix(a.faceX,float(side),hit);
        Point& hand=side<0?a.left:a.right;
        hand=mix(hand,{(girl?584.f:500.f)+side*(heavy?485.f:460.f),948},hit);
        break;
    }
    case Clip::Both: case Clip::Meow: {
        float cheer=clip==Clip::Meow?fabsf(sinf(2*w)):1.f;
        a.jump=-(55+28*cheer)*effort;
        a.flap=(22+10*cheer)*effort;
        a.wag=-9*effort;
        a.left=mix(a.left,{242,704-70*cheer},effort);
        a.right=mix(a.right,{girl?930.f:809.f,704-70*cheer},effort);
        a.happy=effort;
        a.blink=clip==Clip::Meow?effort:0;
        break;
    }
    case Clip::Drag:
        a.jump=-35-24*s;
        a.flap=18*c;
        a.nod=follow*4;
        (follow<0?a.left:a.right)={(girl?590.f:500.f)+follow*376,801+55*s};
        break;
    case Clip::Wait:
        a.nod=follow*(6-3*c);
        a.faceY=-.75f;
        a.left={488,811+15*s};
        a.blink=pulse(t,.56f,.6f,.64f,.68f);
        break;
    case Clip::Scroll:
        a.roll=pose.direction*360*ease(t,0,1);
        a.blink=effort;
        a.flap=24*effort;
        break;
    case Clip::Spin:
        a.spin=ease(t,0,1);
        a.jump=-64*effort;
        a.flap=-12*s;
        break;
    case Clip::Tumble:
        a.dizzy=effort;
        a.roll=7*sinf(3*w)*effort;
        a.nod=4*cosf(3*w)*effort;
        a.wag=10*sinf(4*w);
        a.faceX=0;
        break;
    default:break;
    }
    return a;
}

Action sample(const Pose& p,bool girl) {
    auto b=motion(p,girl,p.clip,p.phase,p.strikeSide);
    if(p.blend>=1) return b;
    auto a=motion(p,girl,p.previous,p.previousPhase,p.previousStrikeSide);
    // A completed turn is upright. Do not unwind it when a new clip starts.
    if(fabsf(a.roll)>180) a.roll-=copysignf(360,a.roll);
    if(a.spin>.5f) a.spin-=1;
    for(auto field:{&Action::bob,&Action::jump,&Action::nod,&Action::roll,&Action::flap,
            &Action::wag,&Action::curl,&Action::stride,&Action::sit,&Action::nap,&Action::blink,
            &Action::wink,&Action::happy,&Action::dizzy,&Action::spin,&Action::faceX,
            &Action::faceY,&Action::reach})
        b.*field=mix(a.*field,b.*field,p.blend);
    b.left=mix(a.left,b.left,p.blend);
    b.right=mix(a.right,b.right,p.blend);
    return b;
}
} // namespace

struct Dragon::Art {
    ID2D1Factory* factory;
    ID2D1DeviceContext* dc;
    ID2D1StrokeStyle* round;
    enum Color { Ink, White, Skin, Pink, Wing, Shade, Iris, Light, Plum, Spark, Count };
    ComPtr<ID2D1SolidColorBrush> brushes[Count];
    Art(ID2D1Factory* f,ID2D1DeviceContext* context,ID2D1StrokeStyle* style)
        : factory(f),dc(context),round(style) {
        constexpr unsigned rgb[Count]={0x492044,0xfffdff,0xffe8e1,0xffbab9,0xc09be4,0xd4b1ee,
                                       0x9862bf,0xc993e4,0x75478f,0xffcb59};
        for(int i=0;i<Count;++i)
            if(FAILED(dc->CreateSolidColorBrush(D::ColorF(rgb[i]),&brushes[i])))
                throw std::runtime_error("Dragon brush");
    }

    Geometry path(std::initializer_list<Segment> points,bool close=true) {
        Geometry result;
        ComPtr<ID2D1GeometrySink> sink;
        if(FAILED(factory->CreatePathGeometry(&result)) || FAILED(result->Open(&sink)))
            throw std::runtime_error("Dragon geometry");
        sink->BeginFigure(points.begin()->end,close?D2D1_FIGURE_BEGIN_FILLED:D2D1_FIGURE_BEGIN_HOLLOW);
        for(auto it=points.begin()+1;it!=points.end();++it) {
            if(it->curve) sink->AddBezier({it->a,it->b,it->end});
            else sink->AddLine(it->end);
        }
        sink->EndFigure(close?D2D1_FIGURE_END_CLOSED:D2D1_FIGURE_END_OPEN);
        if(FAILED(sink->Close())) throw std::runtime_error("Dragon path");
        return result;
    }
    void stroke(const Geometry& g,float width=17,Color color=Ink) {
        dc->DrawGeometry(g.Get(),brushes[color].Get(),width,round);
    }
    void shape(const Geometry& g,Color color=White,float border=17) {
        dc->FillGeometry(g.Get(),brushes[color].Get());
        if(border) stroke(g,border);
    }
    void oval(float x,float y,float rx,float ry,Color color,float outline=0) {
        auto e=D::Ellipse({x,y},rx,ry);
        dc->FillEllipse(e,brushes[color].Get());
        if(outline) dc->DrawEllipse(e,brushes[Ink].Get(),outline);
    }
    void line(Point a,Point b,float width,Color color=Ink) {
        dc->DrawLine(a,b,brushes[color].Get(),width,round);
    }

    // Face and hair in the human concept's 1254-unit drawing space. Both forms
    // share the fringe, segmented horns, temple knot and animated expression.
    Geometry horn=path({{298,438},{137,263,457,222,329,57},{306,20,479,36,453,209},
                        {448,279,353,413,298,438}});
    Geometry hornBase=path({{254,315},{312,249,368,255,408,288},{382,352,337,404,298,435},
                            {269,410,248,350,254,315}});
    Geometry hornRidge=path({{343,188},{374,166,414,184,449,213}},false);
    Geometry ear=path({{279,611},{223,601,157,616,120,640},{94,658,180,747,286,758}});
    Geometry earPink=path({{245,640},{212,637,170,647,157,658},{185,689,218,705,254,711}});
    Geometry locks=path({{250,610},{212,724,184,884,358,874},{302,842,279,784,306,703},
                         {295,788,334,841,419,824},{380,739,397,674,406,645}});
    Geometry fringe=path({{380,720},{255,775,181,656,233,568},{200,569,152,538,140,498},
                          {221,524,268,445,352,341},{488,171,766,197,890,351},
                          {965,442,1033,513,1110,500},{1087,556,1027,571,983,566},
                          {1002,670,971,734,854,731},{901,691,896,563,844,470},
                          {829,528,782,566,720,591},{749,528,725,482,694,427},
                          {686,491,570,546,610,640},{535,612,467,527,473,430},
                          {414,542,345,546,358,648},{339,616,328,577,329,553},
                          {283,625,311,705,380,720}});
    Geometry tuft=path({{535,246},{446,88,677,11,737,148},{626,96,563,192,604,278},
                         {579,274,552,264,535,246}});
    Geometry backLocks=path({{226,558},{197,456,307,420,354,340},
                            {500,160,765,210,892,350},{975,456,1040,483,1110,500},
                            {1089,549,1029,571,974,566},{1034,731,930,799,855,816},
                            {900,776,896,735,890,719},{862,825,735,893,625,833},
                            {508,912,365,859,342,760},{322,780,318,814,334,843},
                            {214,798,189,695,226,558}});
    Geometry backPart=path({{594,293},{595,449,718,599,625,833}},false);
    Geometry strand=path({{475,431},{475,409,482,382,498,348}},false);
    Geometry braid=path({{-67,-85},{-28,-126,54,-93,30,-12},{23,12}},false);
    Geometry drop=path({{0,0},{-15,21,-35,79,-33,109},{-17,118,16,118,33,109},{35,79,15,21,0,0}});
    Geometry eye=path({{-63,-56},{-82,91,81,91,63,-56}});
    Geometry shine=path({{-54,11},{-11,-4,22,-2,53,11},{33,68,-33,68,-54,11}});
    Geometry shut=path({{-71,0},{-34,24,39,24,71,0}},false);
    Geometry spiral=path({{12,0},{3,-40,-56,0,-17,35},{72,92,99,-77,-6,-75},
                          {-78,-73,-98,-12,-73,41}},false);

    void ornament(const Matrix& head,float swing) {
        auto base=move(881,463)*head;
        dc->SetTransform(turn(swing,904,590)*head);
        oval(904,613,29,30,White,15);
        dc->SetTransform(move(904,640)*turn(swing,904,590)*head);
        shape(drop,White,15);
        // Five scallops and overlapping curved seams read as one braided knot.
        for(int pass=0;pass<2;++pass) for(int k=0;k<5;++k) {
            dc->SetTransform(turn(72.f*k,0,0)*base);
            oval(0,-62,65,65,White,pass?0.f:16.f);
        }
        for(int k=0;k<5;++k) {
            dc->SetTransform(turn(72.f*k,0,0)*base);
            stroke(braid,15);
        }
    }

    void head(const Matrix& frame,const Action& a,bool girl,bool back) {
        auto h=turn(a.nod,590,754)*frame;
        for(int i:{-1,1}) {
            auto mirror=i<0?h:scale(-1,1,622,0)*h;
            dc->SetTransform(mirror);
            shape(horn,White,20);
            shape(hornBase,Shade,0);
            stroke(hornBase,10,Plum);
            stroke(horn,20);
            stroke(hornRidge,10,Plum);
            dc->SetTransform(i<0?h:scale(-1,1,600,0)*h);
            shape(ear,girl?Skin:White,20);
            shape(earPink,Pink,0);
            shape(locks,White,16);
        }
        dc->SetTransform(h);
        oval(590,579,335,264,back || !girl?White:Skin,18);
        if(!back) {
            for(int i:{-1,1}) {
                dc->SetTransform(h);
                oval(590+191.f*i,743,44,26,Pink);
                float blink=std::max(a.blink,i>0?a.wink:0.f);
                auto local=move(590+142.f*i+23*a.faceX,647+17*a.faceY)*h;
                dc->SetTransform(local);
                if(a.dizzy>.25f) {
                    dc->SetTransform(turn(a.curl*16,0,0)*local);
                    stroke(spiral,19);
                } else if(blink>.83f) {
                    dc->SetTransform(scale(1,a.happy>.5f?-1.f:1.f,0,0)*local);
                    stroke(shut,22);
                } else {
                    dc->SetTransform(scale(1,1-blink,0,0)*local);
                    shape(eye,Iris,9);
                    shape(shine,Light,0);
                    oval(24, -16,15,15,White);
                    line({-90,-56},{89,-56},32);
                }
            }
            dc->SetTransform(h);
            if(!girl) {
                oval(577,693,6,7,Ink);
                oval(603,693,6,7,Ink);
            }
            if(a.happy>.08f) oval(590,731,32,4+25*a.happy,Pink,10);
            else line({570,728},{610,728},10);
        }
        dc->SetTransform(h);
        if(back) {
            shape(backLocks,White,17);
            stroke(backPart,10,Shade);
        } else {
            shape(fringe,White,17);
            stroke(strand,10);
        }
        dc->SetTransform(turn(a.curl,564,240)*h);
        shape(tuft,White,18);
        if(!back) ornament(h,-a.curl-a.nod);
    }

    Geometry wing=path({{0,10},{-88,90,-119,-113,-202,-71},{-289,-39,-357,53,-371,140},
                        {-315,89,-241,79,-200,158},{-162,101,-112,104,-74,153},{-48,121,-23,102,0,112}});
    Geometry membrane=path({{-5,33},{-124,123,-155,-73,-197,-43},
                            {-268,-24,-328,48,-358,129},{-313,91,-240,85,-200,158},
                            {-162,101,-112,104,-74,153},{-48,121,-23,102,-5,109}});
    Geometry tail=path({{679,1022},{899,1109,1167,1006,1054,779},
                        {1036,744,1101,736,1133,772},{1306,935,1197,1294,706,1207}});
    Geometry tailShade=path({{720,1139},{993,1217,1241,1016,1131,776},
                             {1304,934,1197,1292,706,1205}});
    Geometry spines=path({{872,1066},{893,1028,917,950,969,1031},{980,933,1008,935,1059,985},
                           {1028,1094,957,1094,872,1066}});
    Geometry scaleMark=path({{0,-23},{15,0},{0,23},{-15,0}});
    Geometry hair=path({{287,648},{336,887,139,1017,337,1082},{332,1056,337,1042,345,1030},
                        {422,1134,784,1118,865,1006},{880,1047},
                        {1022,920,875,848,933,603}});
    Geometry skirt=path({{476,839},{405,1022,243,1094,374,1140},
                          {401,1165,443,1167,474,1147},{524,1180,603,1188,642,1155},
                          {693,1187,749,1170,762,1154},{865,1126,844,1083,779,1006},
                          {733,949,697,889,686,839}});
    Geometry hem=path({{334,1062},{374,1096,438,1119,478,1083},
                        {523,1113,583,1119,625,1083},{680,1127,769,1102,816,1065},
                        {853,1110,805,1139,762,1154},{749,1170,693,1187,642,1155},
                        {603,1188,524,1180,474,1147},{443,1167,401,1165,374,1140},
                        {334,1127,308,1095,334,1062}});
    Geometry cloak=path({{-30,-1},{-37,-48,-19,-55,6,-57},{95,-80},
                          {114,-48,114,49,95,80},{6,57},{-19,55,-37,47,-30,-1}});
    Geometry trim=path({{77,-72},{91,-43,91,43,77,72},{95,80},{114,49,114,-48,95,-80}});
    Geometry torso=path({{415,767},{384,907,382,933,313,1057},
                          {246,1188,350,1244,463,1232},{563,1248,674,1242,739,1165},
                          {822,1068,703,977,568,772}});
    Geometry foot=path({{-61,-11},{-14,-72,78,-49,75,9},{68,51,-76,41,-75,12},{-74,6,-69,-2,-61,-11}});
    Geometry star=path({{0,-50},{10,-13},{42,0},{10,13},{0,50},{-10,13},{-42,0},{-10,-13}});
    Geometry zed=path({{-20,-19},{18,-19},{-18,19},{22,19}},false);

    void wings(const Matrix& body,const Action& a,bool girl) {
        for(int side:{-1,1}) {
            const float x=girl?(side<0?410.f:770.f):(side<0?422.f:612.f);
            float span=girl?(side<0?1.f:.87f):1.f;
            auto m=Matrix::Scale(-side*span,1.f)*turn(-side*a.flap,0,0)*move(x,813)*body;
            dc->SetTransform(m);
            shape(wing,White,0);
            shape(membrane,girl?Wing:Shade,0);
            stroke(wing,girl?19.f:15.f);
        }
    }

    void lowerBody(const Matrix& base,const Matrix& body,const Action& a,bool girl) {
        dc->SetTransform(turn(a.wag,760,1120)*move(girl?0.f:-159.f,0)*base);
        shape(spines,White,14);
        shape(tail,White,0);
        if(girl) shape(tailShade,Shade,0);
        stroke(tail,girl?19.f:15.f);
        if(!girl) {
            for(int i:{0,1}) {
                dc->SetTransform(move(1062.f+47*i,1120.f-57*i)*turn(a.wag,760,1120)*move(-159,0)*base);
                shape(scaleMark,White,8);
            }
        }
        if(girl) {
            dc->SetTransform(body);
            shape(hair,White,17);
        } else {
            dc->SetTransform(body);
            shape(torso,White,16);
        }
        for(int i:{-1,1}) {
            float step=i*a.stride;
            float cx=girl?578.f+135*i:487.f+129*i;
            float lift=std::max(0.f,step*72);
            if(girl) {
                auto leg=turn(-step*28,cx,1100)*base;
                dc->SetTransform(leg);
                // Fold the legs out to either side and keep the soles on the floor.
                Point ankle{cx+42*i*a.sit,1191-lift-22*a.sit};
                line({cx,1100+42*a.sit},ankle,91);
                line({cx,1100+42*a.sit},ankle,63,Skin);
                dc->SetTransform(scale(1,1+.48f*a.sit,0,0)*turn(i*19*a.sit,0,0)*
                    move(ankle.x,ankle.y+9)*leg);
                shape(foot,White,18);
            } else {
                dc->SetTransform(move(cx+step*42,1179-lift)*base);
                oval(0,-34,98,94,White,15);
                oval(0,14,95,49,White,15);
                oval(0,-30,90,86,White);
                oval(-i*39.f,-76,76,76,White);
                for(float dx:{-28.f,7.f}) line({dx,39},{dx-4,56},9);
            }
        }
        if(girl) {
            dc->SetTransform(body);
            shape(skirt,White,0);
            shape(hem,Shade,0);
            stroke(skirt,18);
            oval(590,863,96,30,Shade,14);
        }
    }

    // Arm and paw share one endpoint. Use the actual transformed point for
    // cursor placement, even when a second press interrupts the first one.
    Point arm(const Matrix& body,const Action& a,bool girl,int side) {
        Point root=girl?Point{585+side*109.f,898}:Point{484+side*82.f,912};
        Point hand=side<0?a.left:a.right;
        float distance=hypotf(hand.x-root.x,hand.y-root.y);
        float angle=atan2f(hand.y-root.y,hand.x-root.x)*360/tau;
        float radius=(girl?51.f:64.f)+18*a.reach;
        const float width=girl?15.f:14.f;
        Color color=girl?Skin:White;
        dc->SetTransform(body);
        if(girl) {
            auto elbow=mix(root,hand,.35f);
            line(elbow,hand,84);
            line(elbow,hand,60,Skin);
            auto sleeve=Matrix::Scale(std::clamp(distance/180,.58f,1.65f),.88f)*
                        turn(angle,0,0)*move(root.x,root.y)*body;
            dc->SetTransform(sleeve);
            shape(cloak,White,0);
            shape(trim,Shade,0);
            stroke(cloak,width);
            dc->SetTransform(body);
            oval(hand.x,hand.y,radius,radius,color,width);
        } else {
            line(root,hand,2*radius+width);
            line(root,hand,2*radius-width,White);
            // Leave the shoulder open to the body, with a rounded paw at the tip.
            oval(root.x,root.y,radius+width*.55f,radius+width*.55f,White);
            dc->SetTransform(turn(angle-90,hand.x,hand.y)*body);
            for(float dx:{-22.f,14.f}) line({hand.x+dx,hand.y+radius-24},{hand.x+dx-4,hand.y+radius-5},9);
        }
        return body.TransformPoint(hand);
    }

    void accents(const Pose& p,const Matrix& scene,Point hand,int side) {
        auto flash=[&](float x,float y,float r) {
            if(r<=.04f) return;
            dc->SetTransform(Matrix::Scale(r,r)*move(x,y)*scene);
            shape(star,Spark,8);
        };
        float w=p.phase*tau;
        if(p.clip==Clip::Left || p.clip==Clip::Right) {
            float f=pulse(p.phase,.06f,.12f,.21f,.38f);
            flash(hand.x+side*63,hand.y-94,f);
            flash(hand.x-side*65,hand.y-128,.63f*f);
        } else if(p.clip==Clip::Meow || p.clip==Clip::Both) {
            float f=pulse(p.phase,.08f,.24f,.7f,.95f);
            for(int i:{-1,1}) flash(552+490.f*i,440+52*sinf(w*2),f);
        } else if(p.clip==Clip::Drag) {
            flash(hand.x+side*46,hand.y-103,1+.18f*sinf(w*2));
        } else if(p.clip==Clip::Sleep || p.clip==Clip::Doze) {
            for(int i=0;i<2;++i) {
                float f=.95f+.45f*i;
                dc->SetTransform(Matrix::Scale(f,f)*move(1038.f+58*i,364-87.f*i+20*sinf(w+i))*scene);
                stroke(zed,18,White);
                stroke(zed,10,Plum);
            }
        }
    }
};

Dragon::Dragon(ID2D1Factory* factory,ID2D1DeviceContext* canvas,ID2D1StrokeStyle* round)
    : art(std::make_unique<Art>(factory,canvas,round)) {
    hands.reserve(2);
}
Dragon::~Dragon()=default;

void Dragon::draw(Look look,const Pose& p,const Shot& shot,int samples) {
    hands.clear();
    const bool girl=look==Look::DragonGirl;
    const auto a=sample(p,girl);
    float cx=girl?625.f:550.f, cy=girl?638.f:678.f;
    float ratio=samples*shot.size/(girl?1215.f:1138.f);
    auto scene=move(-cx,-cy)*Matrix::Scale(ratio,ratio)*move(shot.width*samples*.5f,shot.height*samples*.5f);
    float yaw=cosf(tau*a.spin);
    float fit=1-.19f*fabsf(sinf(a.roll*tau/180));
    auto base=scale(fit*(.48f+.52f*fabsf(yaw)),fit,cx,cy)*turn(a.roll,cx,cy)*move(0,a.jump)*scene;
    float crouch=(girl?.22f:.14f)*a.sit+.16f*a.nap;
    auto body=scale(1,1-crouch,0,1230)*move(0,a.bob)*base;
    const bool travel=p.clip==Clip::Walk || p.clip==Clip::Run;
    const bool back=yaw<0 || (travel && p.facing==Facing::Back);
    auto head=girl?Matrix::Identity():Matrix::Scale(.77f,.81f)*move(42,98);
    if(travel) head=scale(1-.10f*fabsf(a.faceX),1,590,0)*head;
    head=head*move((travel?55:14)*a.faceX,425*crouch+52*a.nap+a.bob+7*a.faceY)*base;
    if(!back) art->wings(body,a,girl);
    art->lowerBody(base,body,a,girl);
    art->head(head,a,girl,back);
    if(back) {
        art->wings(body,a,girl);
        return;
    }
    int side=p.clip==Clip::Drag?(p.gazeX<0?-1:1):p.strikeSide?p.strikeSide:p.clip==Clip::Right?1:-1;
    for(int i:{-1,1}) {
        Point point=art->arm(body,a,girl,i);
        if(aimedStrike(look,p.clip))
            hands.push_back({-1,point.x/samples,point.y/samples,0,i<0?"Hand.L":"Hand.R"});
    }
    if(shot.effects) art->accents(p,body,side<0?a.left:a.right,side);
}
