"""Gemini kitten. Drafting space is y-down, with the face toward +z."""
from math import sin, cos, pi
import numpy as np
from scipy.interpolate import CubicSpline
from scipy.spatial.transform import Rotation
from sculpt import (Sculpt, chain, mix, ramp, normalize, TAU,
                    FUR, HAIR, SATIN, GOLD, EYE, INK, FLAT)
from choreography import CLIPS, FPS, arc, ease

SIDES = [(-1,'.R'), (1,'.L')]
CREAM='fff7ff'
LINER='31153e'
TAIL=[(0,594,-209,42),(96,646,-310,53),(220,641,-295,63),
      (298,572,-239,70),(328,460,-181,77),(300,376,-140,66),
      (265,345,-111,40),(234,323,-96,.2)]


def rig(m):
    j=m.joint
    j('Root',None,(0,410,0))
    j('Hips','Root',(0,570,-134))
    j('Chest','Hips',(0,580,90))
    j('Head','Chest',(0,455,90))
    j('Ahoge','Head',(-12,117,77))
    j('Mouth','Head',(0,453,300))
    j('Smile','Head',(0,442,300))
    for s,k in SIDES:
        j('Ear'+k,'Head',(s*179,202,60))
        j('Eye'+k,'Head',(s*112,356,292))
        j('Iris'+k,'Eye'+k,(s*112,356,292))
        j('Lid'+k,'Head',(s*112,364,292))
        j('Arm'+k,'Chest',(s*91,583,87))
        j('Hand'+k,'Arm'+k,(s*97,757,190))
        j('Pad'+k,'Hand'+k,(s*97,812,185))
        j('Thigh'+k,'Hips',(s*130,600,-159))
        j('Shoe'+k,'Thigh'+k,(s*154,761,-112))
    for i,p in enumerate(TAIL[:6]):
        name='Tail' if not i else f'Tail.{i}'
        j(name,'Hips' if not i else parent,p[:3])
        parent=name


def head(m):
    m.bone='Head'
    m.section='Mask'
    # Soft continuous cheeks, with a heart-shaped ivory mask painted on the fur.
    def front(x,y):
        return 85+224*np.maximum(.001,1-(abs(x)/292)**2.25-(abs(y-328)/226)**2.25)**(1/2.25)

    def paint(p,t):
        x,y,z=np.moveaxis(p,-1,0)
        base=ramp(y,(108,'718eff'),(320,'576cf3'),(450,'906af3'),(540,'e8a3ff'))
        lip=419-43*np.exp(-(x/69)**2)+.00091*x*x
        mask=np.clip((y-lip+18)/34,0,1)*np.clip((z-69)/60,0,1)
        blush=np.exp(-((abs(x)-175)/40)**2-((y-421)/21)**2)*np.clip(z/110,0,1)
        return mix(mix(base,'fff0fb',mask*mask*(3-2*mask)),'ff87ac',blush*.95)

    m.orb((0,328,85),(292,226,224),paint,FUR,seg=128,rings=88,power=2/2.25)
    def patch(cx,cy,w,h,d,col,b,mat=EYE,slope=0):
        a=TAU*np.arange(44)[None,:]/44
        r=np.linspace(.001,1,9)[:,None]
        x=cx+w*r*np.cos(a)
        y=cy+h*r*np.sin(a)+(x-cx)*slope
        v=np.stack([x,y,front(x,y)+d],-1)
        m.grid(v,col,mat,b,norm=normalize(v-[0,328,85]))
    def stroke(points,d,c,b):
        m.tube([(x,y,front(x,y)+d,r) for x,y,r in points],c,INK,b,seg=10,steps=22)
    for s,k in SIDES:
        x=113*s
        eye='Eye'+k
        iris='Iris'+k
        dark,mid,light,glint=(('411047','c11c85','ff65ae','ffcfef') if s<0 else
                              ('532034','d96814','ffb11f','fff8a4'))
        patch(x,356,74,78,3,LINER,eye,slope=-.065*s)
        patch(x,360,69,70,5,'fff6ff',eye)
        patch(x,357,58,71,9,dark,iris)
        patch(x,359,53,66,11,lambda p,t:ramp(p[...,1],(298,dark),(350,mid),
              (396,light),(422,glint)),iris)
        patch(x,347,27,43,13,'2a1039',iris)
        patch(x,357,17,26,14,dark,iris)
        patch(x,399,24,12,14,glint,iris)
        for dx,dy,r in [(-20,-32,16),(-3,-14,5),(31,14,6)]:
            patch(x+dx,356+dy,r,r,17,'ffffff',iris,FLAT)
        for a in (-1,1):
            patch(x+a*35,386,4,6,15,glint,iris)
        stroke([(s*a,b,r) for a,b,r in [(42,330,.4),(75,291,7),(129,280,10),
               (173,301,10),(198,292,.3)]],10,LINER,eye)
        stroke([(s*164,307,2),(s*182,320,7),(s*201,312,.3)],10,LINER,eye)
        stroke([(s*52,378,.6),(s*92,353,8),(s*140,352,9),(s*181,371,.5)],6,LINER,'Lid'+k)
        stroke([(s*100,248,.4),(s*143,239,5),(s*166,252,.4)],3,'383382','Head')
        m.section='Micro'
        for a in (158,174,190):
            stroke([(s*(a-5),435,.1),(s*a,425,2),(s*(a+4),418,.1)],3,'ff9abc','Head')
        m.section='Mask'
        # Long tapered whiskers follow the cheek before leaving the face.
        for i in range(2):
            m.tube([(s*187,445+15*i,front(187,445+15*i)+1,.2),
                    (s*240,440+27*i,225,3.7),(s*305,425+49*i,193,3),
                    (s*350,412+75*i,165,.2)],'514193',INK,steps=17)
        stroke([(0,433,4),(s*12,446,4.6),(s*31,448,4.7),(s*46,436,.6)],5,'592048','Smile')
    patch(0,455,27,25,4,'71153a','Mouth',INK)
    patch(0,463,21,14,6,'ff8499','Mouth',FLAT)
    m.orb((0,421,front(0,421)+4),(19,12,10),'8a305d',INK,seg=28)
    m.orb((-2,418,front(0,421)+10),(14,7,6),'ff90a6',FLAT)
    m.orb((-6,416,front(0,421)+16),(4,2,1),'fff9fb',FLAT)

    m.section='Crown'
    for s,k in SIDES:
        def mirror(path):
            return [(x*s,*rest) for x,*rest in path]
        # Cupped ears taper into the skull. The inner rose follows the outer ear.
        for inner in (False,True):
            knots=[(20,247,.2,36,.2),(32,244,19,37,13),(90,212,64,42,39),
                   (168,174,104,46,60),(225,173,96,41,54),(292,177,2,45,2)]
            y,cx,w,z,d=CubicSpline(np.arange(len(knots)),knots,bc_type='natural')(
                np.linspace(0,len(knots)-1,40)).T[:,:,None]
            a=np.arange(40)*TAU/40
            if inner:
                y=52+.77*(y-20)
                cx=9+.94*cx
                w=w*.69
                z=z+22+d*.42
                d=d*.44
            pts=np.stack(np.broadcast_arrays(s*(cx+w*np.sin(a)),y,z+d*np.cos(a)),-1)
            def ear_color(p,t):
                return (ramp(p[...,1],(56,'f170a6'),(163,'ffc2d7')) if inner else
                        ramp(p[...,1],(30,'989eff'),(190,'5969e9')))
            m.grid(pts,ear_color,SATIN if inner else FUR,'Ear'+k,reverse=s>0)
        for i in range(3):
            m.tube(mirror([(176+i*15,197+i*6,103,7,6),(188+i*14,158+i*9,114,25,14),
                           (205+i*17,119+i*19,111,.1,.1)]),CREAM,FUR,'Ear'+k,seg=12)
        for i in range(2):
            m.tube(mirror([(208,331+54*i,111,38,45),(253,374+54*i,113,49,45),
                           (292,398+56*i,91,29,25),(328-i*12,389+52*i,66,.2,.2)]),
                   lambda p,t:mix('6876ef','daa1ff',t),FUR,seg=16,steps=11)
    # Three swept locks and the hooked cowlick echo the sticker silhouette.
    for path in [
        [(-15,137,153,12,8),(-106,178,234,49,33),(-178,223,239,32,22),(-207,277,229,.2,.2)],
        [(6,138,161,13,8),(79,168,239,49,32),(105,211,273,37,24),(106,250,289,.2,.2)],
        [(-17,122,165,6,6),(-45,172,251,53,31),(-29,233,295,61,26),(16,273,313,32,16),
         (52,288,317,.2,.2)]]:
        m.tube(path,lambda p,t:ramp(t,(0,'5c74f0'),(.48,'718dff'),(1,'c188ff')),
               HAIR,seg=21,steps=15)
    m.tube([(-10,134,88,9),(-40,85,91,20),(-20,42,96,19),(36,23,97,13),
            (72,38,93,8),(77,62,88,.2)],'6989ff',HAIR,'Ahoge',seg=16,steps=24)
    m.orb((186,215,215),(48,40,40),'4b368c',SATIN)
    m.gem((202,215,258),78,rotation=.14,tilt=.66)
    m.section='Jewellery'
    m.gem((249,280,222),25,small=True,tilt=.78)
    m.gem((155,260,294),17,small=True,tilt=.42)


def body(m):
    m.section='Coat'
    def coat(p,t):
        x,y,z=np.moveaxis(p,-1,0)
        bib=np.clip((z-123-.006*x*x)/27,0,1)
        return mix(ramp(y,(400,'566ae1'),(620,'677cfc'),(745,'b584fe')),CREAM,bib)
    # A single broad surface from the rump through the chest.
    m.orb((0,581,-50),(187,167,273),coat,FUR,seg=64,rings=38,power=.91,
          bind=lambda p,t:chain(p[...,2],[(-139,'Hips'),(90,'Chest')]))
    m.section='Collar'
    m.bone='Chest'
    m.lathe([(477,127,130),(496,182,187),(551,199,193),(575,188,182),
             (581,162,149)],'282059',SATIN,seg=64,steps=21,z=54)
    m.lathe([(557,198,193),(563,198,193),(569,194,190)],
            'ffd378',GOLD,seg=64,z=54)
    m.tube([(0,555,246,7),(0,574,249,8),(0,588,240,5)],'ffd378',GOLD,seg=16)
    m.gem((0,589,251),42)
    for s,k in SIDES:
        for front in (False,True):
            m.section='Legs'
            base=('Arm' if front else 'Thigh')+k
            paw=('Hand' if front else 'Shoe')+k
            x,y,z=m.joints[m.ids[paw]].pos
            def weight(p,t):
                return chain(t,[(.17,base),(.88,paw)])
            path=[(s*92,521,81,40),(s*99,583,115,78),(s*101,656,132,66),
                  (x,730,169,63),(x,y,z,30)] if front else [
                  (s*118,503,-160,23),(s*132,602,-177,98),(s*152,685,-163,81),
                  (x,738,-144,58),(x,y,z,35)]
            m.tube(path,lambda p,t:ramp(t,(.18,'617dfc'),(.54,'9685ff'),(.75,'e5c8ff'),
                   (.78,CREAM)),FUR,weight,seg=20,steps=14)
            m.bone=paw
            m.section='Mittens'
            # Shape the toes on the continuous mitten surface to avoid ball seams.
            a=TAU*np.arange(64)[None,:]/64
            lat=np.linspace(-pi/2+.0001,pi/2-.0001,33)[:,None]
            xx=80*np.cos(lat)*np.sin(a)
            yy=57*np.sin(lat)+0*xx
            zz=86*np.cos(lat)*np.cos(a)
            tips=np.clip((zz-12)/55,0,1)*np.clip((yy+44)/41,0,1)
            valley=np.exp(-((np.abs(xx)-23)/5)**2)
            zz+=tips*(8-8*valley)
            yy+=tips*(4-5*valley)
            m.grid(np.stack([x+xx,y+yy,z+zz],-1),CREAM,FUR,reverse=True)
            if front:
                m.bone='Pad'+k
                m.orb((x,y+52,z-13),(41,10,31),'ff7ba2',SATIN,seg=32,rings=16)
                for a in (-1,1):
                    m.orb((x+22*a,y+50,z-20),(23,10,20),'ff7ba2',SATIN,seg=20)
                for a in (-1,0,1):
                    m.orb((x+a*39,y+50-6*abs(a),z+42-abs(a)*10),(17,11,20),'ff91b0',SATIN,seg=22)
    m.section='Plume'
    lengths=np.r_[0,np.cumsum(np.linalg.norm(np.diff(np.array(TAIL)[:,:3],axis=0),axis=1))]
    weights=[(v/lengths[-1],f'Tail.{i}' if i else 'Tail') for i,v in enumerate(lengths[:6])]
    m.tube(TAIL,lambda p,t:ramp(t,(.05,'545cea'),(.39,'688aff'),(.69,'ab7cfc'),
           (.88,'e69bff'),(1,'ffdbff')),FUR,lambda p,t:chain(t,weights),seg=24,steps=34)


def create():
    m=Sculpt()
    rig(m)
    head(m)
    body(m)
    return m


def frame(m,action,t,length):
    u=t*TAU
    data=np.zeros((len(m.joints),10),dtype='f4')
    data[:,7:]=1
    angles=np.zeros((len(m.joints),3))
    def turn(name,x=0,y=0,z=0):
        angles[m.ids[name]]+=(x,y,z)
    def move(name,x=0,y=0,z=0):
        data[m.ids[name],:3]+=(x,y,z)
    def scale(name,x,y,z):
        data[m.ids[name],7:]=(x,y,z)
    def reveal(name,f):
        v=max(.0005,f)
        scale(name,v,v,v)
        move(name,z=-62*(1-ease(f,0,.3)))
    mouth=0
    blink=arc(t,.31,.348,.38,.42) if action in ('Idle','Sit','Wait') else 0
    hit=wind=recoil=0
    raised=set()
    if action in ('Idle','Wait','Meow'):
        move('Chest',y=5*sin(2*u))
        turn('Head',1.6*sin(2*u),5*sin(u),4*cos(u))
        turn('Ear.R',z=-16*arc(t,.07,.11,.13,.18))
        turn('Ear.L',z=13*arc(t,.52,.55,.57,.65))
        if action=='Wait':
            turn('Head',-9,8*sin(u),8*cos(u))
            move('Hand.R',-30,97,68)
            turn('Hand.R',-44)
        if action=='Meow':
            mouth=arc(t,.09,.28,.51,.83)
            blink=arc(t,.17,.27,.50,.76)
            turn('Head',-14*mouth,z=6*mouth)
            move('Chest',y=25*mouth)
    elif action in ('Walk','Run','Drag'):
        fast=action=='Run'
        step=sin(u)
        bounce=(31 if fast else 10)*step**2
        move('Hips',x=8*step,y=bounce)
        turn('Chest',3 if fast else 1,5*cos(u),-3*step)
        turn('Head',2*sin(2*u),-4*cos(u),4*step)
        for s,k in SIDES:
            for foot,diagonal in [('Hand',s),('Shoe',-s)]:
                stride=diagonal*(92 if fast else 58)*cos(u)
                lift=max(0,diagonal*step)*(74 if fast else 50)
                if action=='Drag' and foot=='Hand':
                    move(foot+k,s*40,102,110)
                    turn(foot+k,-75)
                else:
                    move(foot+k,y=lift-bounce*.45,z=stride)
                    turn(foot+k,x=-lift*.25)
        mouth=.65 if fast else 0
    elif action in ('Sit','Doze','Sleep','Wake'):
        nap={'Doze':ease(t,0,1),'Sleep':1,'Wake':1-ease(t,.02,.45)}.get(action,0)
        sit={'Sit':ease(t,.01,.22),'Wake':1-ease(t,.09,.66)}.get(action,1)
        stretch=arc(t,.19,.42,.62,.96) if action=='Wake' else 0
        move('Hips',y=-65*sit)
        move('Chest',y=51*sit-73*nap-56*stretch)
        turn('Head',3*sit+12*nap,7*nap,14*nap+2*sin(u))
        move('Head',y=-12*nap+4*sin(2*u))
        for s,k in SIDES:
            move('Shoe'+k,s*29*sit,65*sit,120*sit)
            move('Hand'+k,s*12*stretch,14*sit+73*nap+56*stretch,43*nap+118*stretch)
            turn('Ear'+k,z=-s*17*nap)
        turn('Tail',z=16*sit)
        turn('Tail.1',z=-9*sit)
        blink=max(blink,nap,.98*stretch)
        mouth=stretch
    elif action in ('Left','Right','Both'):
        # At 30 Hz: cock on frame one, hit on two, pin through three.
        # The paw rotates about the wrist, exposing the pads against the glass.
        f=t*length*FPS
        wind=arc(f,0,1,1,2)
        hit=arc(f,1,2,3,6)
        recoil=arc(f,3,6,6,11)
        settle=arc(f,6,10,10,15)
        both=action=='Both'
        sign=0 if both else -1 if action=='Left' else 1
        move('Chest',sign*(35*hit-14*wind),20*wind-48*hit+16*recoil,52*hit-19*wind)
        turn('Head',-5*wind+7*hit-4*recoil,-7*sign*hit,sign*(8*wind-9*hit+5*recoil))
        scale('Head',1+.044*hit,1-.074*hit,1)
        blink=.97*hit
        for s,k in SIDES:
            if both or sign==s:
                raised.add(k)
                swipe=action=='Right'
                move('Hand'+k,s*((180 if swipe else 105)*wind+(4 if both else 47)*hit+62*recoil),
                     (180 if swipe else 273)*wind+187*hit+91*recoil-9*settle,
                     113*wind+151*hit+81*recoil)
                turn('Hand'+k,-64*wind-94*hit-35*recoil,9*s*wind,s*(23*wind-9*hit+13*recoil))
                scale('Hand'+k,1+.37*hit,1-.30*hit,1+.33*hit)
            else:
                move('Hand'+k,-sign*35*hit,48*hit-20*wind-16*recoil,-51*hit)
            turn('Ear'+k,z=s*(7*wind-27*hit+12*recoil-4*settle))
        turn('Tail',z=11*hit-7*recoil)
        turn('Tail.1',z=14*recoil)
    else:
        fall=action=='Tumble'
        roll=action=='Scroll'
        q=ease(t,.05,.70 if fall else .93)
        tuck=arc(t,.02,.17,.77,.99)
        down=arc(t,.58,.74,.86,1) if fall else 0
        if roll:
            turn('Root',z=-360*q)
        else:
            turn('Root',y=(720 if fall else 360)*q,z=11*tuck+42*down)
        move('Root',y=25*sin(pi*q)-30*down)
        turn('Head',x=8*tuck,z=8*down)
        for s,k in SIDES:
            move('Hand'+k,s*44*tuck,86*tuck,40*tuck)
            turn('Hand'+k,-59*tuck)
            move('Shoe'+k,0,55*tuck,46*tuck)
        blink=tuck
        mouth=.9*tuck
    turn('Ahoge',z=9*sin(2*u)-28*hit+18*recoil)
    for i in range(2,6):
        turn(f'Tail.{i}',y=5*sin(u-.51*i),z=5*sin(u-.73*i)-4*recoil)
    for s,k in SIDES:
        # Planted paws compress into the fur. Expose the pads when lifted.
        exposed=hit+.95*wind+.6*recoil if k in raised else (1 if action=='Drag' else 0)
        move('Pad'+k,y=13*(1-exposed))
        turn('Ear'+k,z=s*2*sin(2*u+s))
        closed=ease(blink,0,.8)
        scale('Eye'+k,1-.12*closed,max(.001,1-closed),1)
        move('Eye'+k,z=-86*ease(closed,.75,1))
        reveal('Lid'+k,ease(closed,.32,.76))
    reveal('Mouth',mouth)
    reveal('Smile',1-ease(mouth,.05,.3))
    data[:,3:7]=Rotation.from_euler('xyz',angles,degrees=True).as_quat()
    return data


def motion(m):
    for action,length in CLIPS:
        frames=np.stack([frame(m,action,t,length) for t in np.linspace(0,1,round(length*FPS)+1)])
        for prev,cur in zip(frames,frames[1:]):
            cur[(prev[:,3:7]*cur[:,3:7]).sum(axis=1)<0,3:7]*=-1
        yield action,length,frames
