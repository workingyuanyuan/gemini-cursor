// All colour in this shader uses display space. Convert to premultiplied
// BGRA only after ink, highlights and antialiasing have been resolved.
cbuffer Frame : register(b0) {
    row_major float3x4 skin[64]; // pre-multiplied transposed (invBind * absolute * camera)
    float4 size;       // output width, height, standing height, super-sampling
    float4 playback;   // clip id, phase, shadow y, shadow weight
    float4 feature;    // face in px, hand in px
    float4 options;    // edge treatment, effects, horizontal shadow centre, style
    float4 invDims;    // 1/(w*ss), 1/(h*ss), 0, 0
};
struct Vertex {
    float3 position : POSITION;
    float3 normal : NORMAL;
    float4 rgba : COLOR;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
    float4 shade : TEXCOORD0;
};
struct Fragment {
    float4 position:SV_POSITION;
    float3 normal:NORMAL;
    float3 rest:TEXCOORD0;
    float4 rgba:COLOR0;
    float2 ambient:TEXCOORD1;
};
Fragment skinVertex(Vertex v) {
    float3x4 m=skin[v.joints.x]*v.weights.x+skin[v.joints.y]*v.weights.y+
               skin[v.joints.z]*v.weights.z+skin[v.joints.w]*v.weights.w;
    float3 p=mul(m,float4(v.position,1));
    Fragment f;
    f.position=float4(p.x*2*size.z/(820*size.x),p.y*2*size.z/(820*size.y),.50-p.z/2300,1);
    f.normal=mul(m,float4(v.normal,0));
    f.rest=v.position;
    if((size.z<102 && v.shade.z>.8) || (size.z<84 && v.shade.z>.4)) f.position=float4(-3,-3,2,1);
    f.rgba=v.rgba;
    f.ambient=v.shade.xy;
    return f;
}

struct CatVertex {
    float3 position : POSITION;
    float4 rgba : COLOR;
    uint4 joints : BLENDINDICES;
    float4 weights : BLENDWEIGHT;
};
struct CatFragment {
    float4 position:SV_POSITION;
    float4 color:COLOR0;
};
CatFragment skinVertexCat(CatVertex v) {
    float3x4 m=skin[v.joints.x]*v.weights.x+skin[v.joints.y]*v.weights.y+
               skin[v.joints.z]*v.weights.z+skin[v.joints.w]*v.weights.w;
    float3 p=mul(m,float4(v.position,1));
    CatFragment f;
    f.position=float4(p.x*2*size.z/(820*size.x),p.y*2*size.z/(820*size.y),.50-p.z/2300,1);
    f.color=v.rgba;
    return f;
}

float3 band(float x,float amount) {
    float3 c0=float3(.66,.61,.83);
    float3 c1=float3(.89,.875,.975);
    float3 c2=float3(1.04,1.025,1.045);
    float3 c=lerp(c0,c1,smoothstep(-.28,-.04,x));
    return lerp(1,lerp(c,c2,smoothstep(.24,.40,x)),amount);
}
float4 paintSurface(Fragment f,int style,float height) {
    float3 n=normalize(f.normal);
    if(n.z<0) n=-n;
    float3 L=normalize(float3(-.46,.70,.74));
    float3 h=normalize(L+float3(0,0,1));
    float diffuse=dot(n,L);
    float shine=saturate(dot(n,h));
    float edge=pow(1-saturate(n.z),3.5);
    float3 c=f.rgba.rgb;
    uint mat=(uint)round(f.rgba.w*255);
    float3 ice=float3(.57,.81,1);
    float3 glow=float3(1,.64,.94);
    float contact=saturate(f.ambient.x*1.32);
    float shade=saturate(.7*f.ambient.x+.3*f.ambient.y);
    float rim=smoothstep(.45,1,1-n.z);
    float haze=pow(saturate(.56+diffuse*.44),1.4);
    float sweep=f.rest.y-628+.00081*f.rest.x*f.rest.x+3.3*sin(f.rest.x*.125)+2*sin(f.rest.x*.265);
    float gleam=1-smoothstep(4,14,abs(sweep));
    gleam*=smoothstep(.20,.66,shine)*(.68+.32*abs(sin(.061*f.rest.x)));
    // Restrict the ribbon of reflected light to the face-framing locks.
    // Broad, normal-driven highlights carry the back and side views.
    gleam*=smoothstep(85,142,height)*smoothstep(-48,96,f.rest.z);
    float3 sheen=lerp(ice,glow,smoothstep(-70,90,f.rest.x));
    if(style==0) { // Soft illustration, cool shadow and translucent highlights
        if(mat==1 || mat==10) {
            float3 tint=lerp(float3(.49,.42,.78),float3(1.13,1.12,1.08),haze);
            c=c*tint+.039*float3(1.6,1.25,1.5);
            c+=float3(.034,.058,.08)*saturate(n.y+.3);
            c+=sheen*(.16*gleam+.10*pow(shine,28)+.05*pow(shine,9));
            c+=float3(.14,.17,.22)*rim*saturate(n.y+.66);
            c=lerp(c,c*float3(.46,.41,.77)+float3(.04,.03,.055),shade*.86);
        } else if(mat==2) {
            c*=lerp(float3(.99,.772,.82),float3(1.03,1,1),smoothstep(-.65,.56,diffuse));
            c*=1-float3(.09,.27,.225)*shade;
            c+=float3(.07,.028,.02)*pow(shine,6);
            c*=1-float3(.045,.090,.065)*smoothstep(510,574,f.rest.y)*shade;
        } else if(mat==3 || mat==11 || mat==9) {
            c=c*lerp(float3(.56,.49,.79),float3(1.17,1.14,1.14),haze)+float3(.033,.035,.065);
            c+=float3(.11,.085,.17)*pow(shine,mat==9?21.:14.)*(mat==9?2.1:.65);
            c+=float3(.16,.13,.25)*rim;
            c*=1-float3(.37,.38,.24)*shade;
        } else if(mat==4) {
            c*=.97+.12*n.y;
            c+=float3(.15,.135,.1)*(.5+sin(n.x*8+n.y*5));
        } else if(mat==5) c+=.116*pow(shine,6);
        else if(mat==7) c=lerp(c*.75+float3(.02,.002,.038),c+float3(.05,.045,.07),smoothstep(92,192,height));
        c=lerp(c,float3(.995,.958,1),.024);
    } else if(style==1) { // Soft-touch resin, with broad studio lighting
        if(mat==1 || mat==10 || mat==3 || mat==11 || mat==9) {
            float hair=(mat==1||mat==10)?1.:0.;
            float3 highlight=float3(1.,.956,.96);
            float3 under=float3(.45,.38,.67);
            c=lerp(c,float3(.85,.75,.91),.115+.115*hair);
            c=c*lerp(under,highlight*1.15,haze);
            c+=float3(.15,.116,.145)*pow(shine,6);
            c+=float3(.10,.16,.17)*rim;
            c+=float3(.13,.058,.12)*saturate(-n.y)*(.35+edge);
            c*=1-saturate(f.ambient.x*.92+f.ambient.y*.45)*float3(.52,.51,.365);
        } else if(mat==2) {
            c=c*lerp(float3(.94,.725,.75),float3(1.04,1.02,.99),haze);
            c*=1-float3(.13,.27,.215)*shade;
            c+=float3(.1,.051,.03)*pow(shine,4);
        } else if(mat==4) c=lerp(c,float3(1,.74,.41),.5)*(.86+.25*haze);
        else if(mat==5) c=lerp(c,float3(1,.89,1),.14+.24*pow(shine,24));
        else if(mat==7) c+=float3(.073,.046,.044);
        else if(mat==6) c=c*.955+float3(.042,.025,.024);
    } else if(style==2) { // Cel-painted, higher chroma with a faceted sweep
        if(mat==1 || mat==10) {
            c*=band(diffuse,.97);
            c+=float3(.016,.026,.072)*saturate(n.y+.30);
            c+=sheen*(.30*smoothstep(.12,.72,gleam)+.08*smoothstep(.33,.73,shine)+.14*pow(shine,43));
            c+=float3(.07,.09,.15)*edge*saturate(n.y+.80);
            c*=1-.31*smoothstep(.23,.92,edge);
            c*=1-float3(.54,.5,.21)*smoothstep(.18,.57,contact);
        } else if(mat==2) {
            c*=lerp(float3(1,.73,.78),float3(1.035,1.01,.99),smoothstep(-.46,.25,diffuse));
            c*=1-float3(.05,.24,.14)*shade;
        } else if(mat==3 || mat==11 || mat==9) {
            c*=band(diffuse,.94);
            c+=float3(.092,.080,.17)*pow(shine,mat==9?17.:24.)*(mat==9?2.4:1.);
            c+=float3(.12,.08,.21)*edge;
            if(mat==9) c+=.32*smoothstep(.970,.987,shine);
            c*=1-.29*shade;
        } else if(mat==4) {
            c*=.94+.18*n.y;
            c+=float3(.17,.15,.08)*(.4+sin(n.x*10+n.y*6));
        } else if(mat==5) c+=.11*pow(shine,6);
        c=lerp(dot(c,float3(.299,.587,.114)),c,1.12);
    } else { // Flat die-cut graphic
        if(mat==1 || mat==10) {
            float tip=1-smoothstep(267,410,f.rest.y);
            c=lerp(float3(.39,.46,.92),float3(.70,.49,.93),tip);
            c*=lerp(float3(.69,.70,.92),1,smoothstep(-.045,.055,diffuse-shade*.35));
            c=lerp(c,float3(.79,.84,1),.55*smoothstep(.21,.29,gleam));
        } else if(mat==2) {
            c=lerp(c,float3(1,.865,.78),.32);
            c*=lerp(float3(1,.86,.88),1,smoothstep(-.4,-.26,diffuse));
        } else if(mat==3 || mat==11 || mat==9) {
            c=lerp(c,float3(.087,.063,.24),.13);
            c*=lerp(float3(.81,.79,.96),1,smoothstep(-.10,-.025,diffuse));
        } else if(mat==4) c=float3(1,.78,.25);
        else if(mat==7) c=float3(.14,.06,.20);
    }
    if(mat==6) c=lerp(c,(c-.48)*1.16+.48,1-smoothstep(95,178,height));
    return float4(saturate(c),mat/32.);
}

float4 pigment(Fragment f) : SV_Target {
    return paintSurface(f,(int)options.w,size.z);
}

float4 pigmentCat(CatFragment f) : SV_Target {
    return f.color;
}

float4 canvasVertex(uint id:SV_VERTEXID) : SV_POSITION {
    float2 a=float2((id<<1)&2,id&2);
    return float4(a*float2(2,-2)+float2(-1,1),0,1);
}
Texture2D<float4> pigmentMap : register(t0);
Texture2D<float> depthMap : register(t1);
SamplerState depthSampler : register(s0);

float depthAt(int2 p) {
    return depthMap.SampleLevel(depthSampler,(float2(p)+.5)*invDims.xy,0);
}

float ringCoverage(int2 p,int radius) {
    int diag=max(1,(int)round(radius*.707));
    int2 x=int2(radius,0),y=int2(0,radius),a=int2(diag,diag),b=int2(-diag,diag);
    float4 axial=float4(depthAt(p+x),depthAt(p-x),depthAt(p+y),depthAt(p-y));
    float4 oblique=float4(depthAt(p+a),depthAt(p-a),depthAt(p+b),depthAt(p-b));
    return dot(1-step(.9999,axial),1)+dot(1-step(.9999,oblique),1);
}

float4 applyShadow(float4 c,float2 xy) {
    float2 uv=(xy-float2(options.z,playback.z))/size.z;
    float shadow=exp(-dot(uv*float2(6.,37.),uv*float2(6.,37.)))*.21*playback.w;
    return c+float4(.20,.095,.43,1)*shadow*(1-c.a);
}

// Direct2D has already composited these layers in premultiplied display space.
// Add a narrow white keyline behind the desktop sprite only, before resolving.
float4 decal(int2 p,int r,int d) {
    float4 pixel=pigmentMap.Load(int3(p,0));
    if(options.x>.5 && pixel.a<1) {
        int2 a=int2(r,0),b=int2(0,r),c=int2(d,d),e=int2(d,-d);
        float4 pos=float4(pigmentMap.Load(int3(p+a,0)).a,pigmentMap.Load(int3(p+b,0)).a,
                          pigmentMap.Load(int3(p+c,0)).a,pigmentMap.Load(int3(p+e,0)).a);
        float4 neg=float4(pigmentMap.Load(int3(p-a,0)).a,pigmentMap.Load(int3(p-b,0)).a,
                          pigmentMap.Load(int3(p-c,0)).a,pigmentMap.Load(int3(p-e,0)).a);
        float4 rim=max(pos,neg);
        pixel+=max(max(rim.x,rim.y),max(rim.z,rim.w))*(1-pixel.a);
    }
    return pixel;
}

float4 inkHuman(int2 p,int style,int width) {
    float z=depthAt(p);
    float4 nearZ=float4(depthAt(p+int2(width,0)),depthAt(p-int2(width,0)),
                        depthAt(p+int2(0,width)),depthAt(p-int2(0,width)));
    float back=max(max(nearZ.x,nearZ.y),max(nearZ.z,nearZ.w));
    float front=min(min(nearZ.x,nearZ.y),min(nearZ.z,nearZ.w));
    float4 result=0;
    if(z>=.9999) {
        // A softly sampled ivory keyline stays legible on a night wallpaper.
        if(options.x>.5 && style!=3) {
            int grow=clamp((int)round((.0033*size.z+.54)*size.w),1,12);
            float hits=ringCoverage(p,grow);
            float weight=saturate(.20*hits+(front<.9999?.42:0));
            result=float4(.985,.969,1,1)*weight*.82;
        }
        if (style==3) {
            int w2=clamp((int)round((.011*size.z+.40)*size.w),1,28);
            float coverage=.35*ringCoverage(p,w2)+.54*ringCoverage(p,(w2+width)>>1);
            result=float4(1,.988,.98,1)*(front<.9999?1:saturate(coverage));
        }
    } else {
        float4 raw=pigmentMap.Load(int3(p,0));
        uint mat=(uint)round(raw.w*32);
        float3 c=raw.rgb;
        // A discontinuity in depth inks the front surface; avoid hatching steep,
        // continuous slopes by testing the two opposing samples together.
        float2 jump=nearZ.xz+nearZ.yw-2*z;
        float delta=2300*max(jump.x,jump.y);
        float contour=smoothstep(5,16,delta);
        float3 purple=float3(.12,.075,.26);
        if(mat==2) purple=float3(.50,.19,.24);
        if(mat==4 || mat==5) purple=float3(.29,.12,.21);
        float intensity=mat==1 || mat==10?.66:.80;
        if (mat==6 || mat==7 || mat==8) intensity=0;
        if (back>.9999) { intensity=.91; contour=1.; }
        else if (mat==2 && front<z-.01) intensity=.2;
        if(style==0) {
            purple=lerp(purple,c*.43,.46);
            intensity*=back>.9999?.84:.51;
            // A four-way edge stencil alone thins out on a diagonal. Resolve
            // diagonal neighbours near silhouettes to keep the outline even.
            if (back>.9999 || mat==1 || mat==10) {
                int d=max(1,(int)round(width*.707));
                int2 a=int2(d,d),b=int2(d,-d);
                float4 diagonal=float4(depthAt(p+a),depthAt(p-a),depthAt(p+b),depthAt(p-b));
                float coverage=dot(step(.9999,diagonal),1)+dot(step(.9999,nearZ),1);
                if (coverage>0.) {
                    contour=1.;
                    intensity=.765*smoothstep(0.,2.55,coverage);
                }
            }
        } else if(style==1) {
            purple=c*float3(.53,.48,.79);
            intensity*=back>.9999?.44:.08;
        } else if(style==2) {
            intensity*=lerp(.69,1,smoothstep(80,174,size.z));
        } else if(style==3) {
            purple=mat==2?float3(.51,.21,.32):float3(.14,.106,.32);
            intensity*=back>.9999?1.:.67;
        }
        c=lerp(c,purple,contour*intensity);
        result=float4(c,1);
    }
    return result;
}

float spark(float2 p,float r) {
    p=abs(p)/max(r,.01);
    float u=sqrt(p.x)+sqrt(p.y*.83);
    return 1-smoothstep(.92,1.08,u);
}
float segment(float2 p,float2 a,float2 b,float w) {
    float2 v=b-a;
    return 1-smoothstep(w-.8,w+.75,length(p-a-v*saturate(dot(p-a,v)/dot(v,v))));
}
void over(inout float4 v,float3 col,float a) {
    v=v*(1-a)+float4(col*a,a);
}
void sparkle(inout float4 v,float2 p,float r,float phase) {
    float3 c=lerp(float3(1,.62,.85),float3(.45,.83,1),saturate(.5+p.y/max(r,.01)));
    over(v,float3(.31,.19,.67),spark(p,r*1.26)*phase);
    over(v,c,spark(p,r)*phase);
    over(v,1,spark(p,r*.52)*phase);
}

float4 finishCat(float4 frag:SV_POSITION) : SV_Target {
    int ss=int(size.w);
    int2 p=int2(frag.xy)*ss;
    // The snow-white dragon needs a smaller violet rim than the indigo cat.
    bool dragon=options.w==7;
    int radius=max(1,(int)round(((dragon?.011:.024)*size.z+.18)*size.w));
    int a=(int)round(.924*radius),b=(int)round(.383*radius);
    float4 c=0;
    [loop] for(int j=0;j<ss;j++) {
        [loop] for(int i=0;i<ss;i++) {
            int2 q=p+int2(i,j);
            float z=depthAt(q);
            if(z<.9999) {
                float4 paint=pigmentMap.Load(int3(q,0));
                float3 pigment=paint.rgb;
                if(dragon) {
                    // Ink adjacent parts on one side only. The face and neck
                    // share a region so the chin blends into the chest.
                    int d=max(1,(int)round(.009*size.w*size.z));
                    int2 dx=int2(d,0),dy=int2(0,d);
                    float4 tags=float4(pigmentMap.Load(int3(q+dx,0)).a,pigmentMap.Load(int3(q-dx,0)).a,
                                       pigmentMap.Load(int3(q+dy,0)).a,pigmentMap.Load(int3(q-dy,0)).a);
                    float neighbour=max(max(tags.x,tags.y),max(tags.z,tags.w));
                    float ink=neighbour>paint.a+.001 ? .89 : 0;
                    // Fade out the interior contour where two white surfaces meet.
                    if(paint.a<1.5/255) {
                        float2 jump=float2(depthAt(q+dx)+depthAt(q-dx),depthAt(q+dy)+depthAt(q-dy))-2*z;
                        ink=max(ink,.84*smoothstep(12,46,2300*max(jump.x,jump.y)));
                    }
                    pigment=lerp(pigment,float3(.31,.16,.37),ink);
                }
                c+=float4(pigment,1);
            }
            else {
                float4 offAxis=float4(depthAt(q+int2(a,b)),depthAt(q+int2(-a,b)),
                                      depthAt(q+int2(b,-a)),depthAt(q+int2(-b,-a)));
                float4 opposite=float4(depthAt(q-int2(a,b)),depthAt(q-int2(-a,b)),
                                       depthAt(q-int2(b,-a)),depthAt(q-int2(-b,-a)));
                float coverage=saturate(ringCoverage(q,radius)+dot(1-step(.9999,min(offAxis,opposite)),1));
                c+=coverage*(dragon?float4(.31,.16,.37,1):float4(1,1,1,1));
            }
        }
    }
    c/=size.w*size.w;
    c=applyShadow(c,frag.xy);
    if(options.y<.5) return c;
    uint id=(uint)playback.x;
    if(id>=7 && id<=9) {
        float t=playback.y;
        float2 hand=(frag.xy-feature.zw)*(820/size.z);
        // A short pulse outside the paw leaves the solid silhouette intact.
        float age=t*(id==9?.7:.6)-2./30.;
        float k=saturate(age/.11);
        float alpha=smoothstep(-.006,0.,age)*(1-smoothstep(.12,1.,k));
        float side=id==7?-1:1;
        float2 q=float2(hand.x*side,hand.y);
        if(id==9) q.x=abs(q.x)-95;
        float r=(id==8?116.:95.)+12*k;
        float pulse=segment(q,float2(r,0),float2(r+21,0),6);
        pulse=max(pulse,segment(float2(q.x,abs(q.y)),float2(.8,.6)*r,float2(.8,.6)*(r+16),6));
        over(c,float3(1.,.82,.35),pulse*alpha*(1-c.a));
    }
    return c;
}

float4 finishWhale(float4 frag:SV_POSITION) : SV_Target {
    int ss=int(size.w);
    int2 p=int2(frag.xy)*ss;
    int r=max(1,(int)round((.008*size.z+.5)*size.w));
    int d=max(1,(int)round(r*.707));
    float4 c=0;
    [loop] for(int j=0;j<ss;j++) {
        [loop] for(int i=0;i<ss;i++) {
            c+=decal(p+int2(i,j),r,d);
        }
    }
    c/=size.w*size.w;
    return applyShadow(c,frag.xy);
}

float4 finishHuman(float4 frag:SV_POSITION) : SV_Target {
    int ss=int(size.w);
    int2 p=int2(frag.xy)*ss;
    int style=(int)options.w;
    float scale=style==0?.00145:style==1?.0008:style==2?.0020:.0045;
    int width=clamp((int)round((scale*size.z+.225)*size.w),1,12);
    float4 c=0;
    [loop] for(int j=0;j<ss;j++) {
        [loop] for(int i=0;i<ss;i++) {
            c+=inkHuman(p+int2(i,j),style,width);
        }
    }
    c/=size.w*size.w;
    c=applyShadow(c,frag.xy);
    if(options.y<.5) return c;
    uint id=(uint)playback.x;
    float t=playback.y;
    float wave=t*6.2831853;
    float2 face=(frag.xy-feature.xy)*(820/size.z);
    float2 hand=(frag.xy-feature.zw)*(820/size.z);
    float f=smoothstep(.06,.25,t)*(1-smoothstep(.64,.96,t));
    if(id==7 || id==8 || id==9 || id==10 || id==13) {
        float side=(id==7?-1:1);
        if(id==10) f=1;
        float2 q=hand-float2(side*44,-29+9*sin(wave));
        sparkle(c,q,38+8*cos(wave*2),f);
        sparkle(c,q-float2(side*39,-34),15,f);
        sparkle(c,q+float2(side*33,39),10,f);
        if(id==9 || id==13)
            sparkle(c,face-float2(-229,-61+10*cos(wave)),27,f);
    }
    if(id==4 || id==5) {
        [unroll] for(int i=0;i<3;i++){
            float g=frac(t+i/3.);
            float2 q=(face-float2(199+48*g+14*sin(6.28*g),-70-158*g))/(.65+.60*g);
            float z=max(segment(q,float2(-12,-12),float2(12,-12),4),segment(q,float2(12,-12),float2(-12,12),4));
            z=max(z,segment(q,float2(-12,12),float2(12,12),4));
            float alpha=smoothstep(0,.15,g)*(1-smoothstep(.74,1,g))*(id==4?t:1.);
            float halo=max(segment(q,float2(-12,-12),float2(12,-12),6),segment(q,float2(12,-12),float2(-12,12),6));
            halo=max(halo,segment(q,float2(-12,12),float2(12,12),6));
            over(c,float3(.98,.97,1),halo*alpha*.94);
            over(c,float3(.39,.27,.73),z*alpha);
        }
    }
    if(id==11 || id==15 || id==14) {
        [unroll] for(int i=0;i<3;i++) {
            float a=wave*(id==15?3:1)+i*2.094395;
            float2 shift=id==14?float2(261*cos(a),142*sin(a)):float2(164*cos(a),-192+33*sin(a));
            sparkle(c,face-shift,21+8*sin(a),id==11?1.:f);
        }
    }
    return c;
}
