"""Single-colour kitten with ring eyes and a violet tail. Draft in Y-down, +Z forward."""
from math import sin, cos, pi
import numpy as np
from scipy.interpolate import CubicSpline, LinearNDInterpolator
from scipy.spatial.transform import Rotation
from sculpt import Sculpt, chain, ramp, TAU, FLAT
from choreography import CLIPS, FPS, arc, ease

SIDES = [(-1,'.R'), (1,'.L')]
INDIGO='333992'
TAIL=[(0,491,-233,55),(12,425,-327,49),(31,345,-393,43),
      (40,257,-439,39),(39,167,-455,34),(21,88,-450,30),
      (16,73,-445,24),(13,64,-442,14),(11,60,-440,.1)]


def rig(m,tail=TAIL):
    j=m.joint
    j('Root',None,(0,410,0))
    j('Hips','Root',(0,505,-146))
    j('Chest','Hips',(0,504,127))
    j('Head','Chest',(0,405,205))
    for s,k in SIDES:
        j('Ear'+k,'Head',(s*135,227,206))
        j('Eye'+k,'Head',(s*88,353,315))
        j('Lid'+k,'Head',(s*88,353,315))
        j('Arm'+k,'Chest',(s*89,508,173))
        j('Hand'+k,'Arm'+k,(s*104,724,259))
        j('Pad'+k,'Hand'+k,(s*104,746,272))
        j('Thigh'+k,'Hips',(s*89,505,-133))
        j('Shoe'+k,'Thigh'+k,(s*119,715,-216 if s>0 else -112))
    parent='Hips'
    for i,p in enumerate(tail[:6]):
        name='Tail' if not i else f'Tail.{i}'
        j(name,parent,p[:3])
        parent=name


def face(m):
    # One continuous outline from chin to ear tips. The front and back
    # bulge gently toward their poles, sharing the same equator.
    half=[(0,210),(22,201),(86,135),(146,72),(160,65),(173,73),
          (180,98),(198,193),(214,286),(216,365),(181,449),(106,506),(0,528)]
    outline=np.array(half+[(-x,y) for x,y in half[-2::-1]])
    length=np.r_[0,np.cumsum(np.linalg.norm(np.diff(outline,axis=0),axis=1))]
    cx,cy=CubicSpline(length,outline,bc_type='periodic')(
        np.arange(160)*length[-1]/160).T
    r=np.linspace(-pi/2+.0001,pi/2-.0001,69)[:,None]
    x=np.cos(r)*cx
    y=349+np.cos(r)*(cy-349)
    z=205+125*np.sin(r)+0*x
    def ears(p,t):
        w=np.clip((216-p[...,1])/113,0,1)
        e=w*np.clip((np.abs(p[...,0])-25)/75,0,1)
        return {'Head':1-e,'Ear.L':e*(p[...,0]>0),'Ear.R':e*(p[...,0]<0)}
    pts=np.stack([x,y,z],-1)
    m.grid(pts,INDIGO,FLAT,ears,reverse=True)
    # Project the flat markings onto the actual mesh, including the ear slope.
    front=pts[len(r)//2:].reshape(-1,3)
    depth=LinearNDInterpolator(front[:,:2],front[:,2])
    def patch(x,y,col,bone):
        z=depth(x,y)
        assert np.all(np.isfinite(z))
        m.grid(np.stack([x,y,z+2],-1),col,FLAT,bone,reverse=True)
    a=TAU*np.arange(64)/64
    for s,k in SIDES:
        colour='ff89c5' if s<0 else 'ffd15a'
        radius=np.linspace(32,54,6)[:,None]
        patch(88*s+radius*np.cos(a),353+radius*np.sin(a),colour,'Eye'+k)
        line=[]
        for u in np.linspace(-1,1,23):
            x=88*s+43*u
            y=348+15*(1-u*u)
            line.append((x,y,float(depth(x,y))+4,10*(1-.75*u**6)))
        m.tube(line,colour,FLAT,'Lid'+k,seg=12,steps=24)
    # Concave four-point star, no setting or additional glints.
    r=np.linspace(.001,1,20)[:,None]
    patch(123+51*r*np.cos(a)**3,229+61*r*np.sin(a)**3,'fffdf0',ears)


def legs(m,colour):
    for s,k in SIDES:
        for front in (False,True):
            base=('Arm' if front else 'Thigh')+k
            paw=('Hand' if front else 'Shoe')+k
            x,y,z=m.joints[m.ids[paw]].pos
            def weight(p,t):
                return chain(t,[(.14,base),(.76,paw)])
            # One rounded, tapered leg with a continuous paw. The pad joints
            # are screen anchors only, so the hand silhouette stays solid.
            path=[(s*83,412,147 if front else -135,28),
                  (s*86,510,146 if front else -179,91),
                  (s*87,610,173 if front else .9*z,80),
                  (x,y-42,z-23 if front else z+8,65),
                  (x,y,z,62)]
            # Sample the cap by angle to keep the toe round even at studio zoom.
            path.extend((x,y+10+62*sin(a),z+4,62*cos(a)) for a in np.linspace(0,pi/2,18))
            m.tube(path,colour,FLAT,weight,seg=40,steps=96)


def body(m):
    m.orb((0,516,-26),(180,173,348),INDIGO,FLAT,seg=64,rings=38,power=.82,
          bind=lambda p,t:chain(p[...,2],[(-145,'Hips'),(152,'Chest')]))
    legs(m,INDIGO)
    lengths=np.r_[0,np.cumsum(np.linalg.norm(np.diff(np.array(TAIL)[:,:3],axis=0),axis=1))]
    weights=[(v/lengths[-1],f'Tail.{i}' if i else 'Tail') for i,v in enumerate(lengths[:6])]
    m.tube(TAIL,lambda p,t:ramp(t,(.24,INDIGO),(.59,'7265cc'),(.94,'c18bff')),
           FLAT,lambda p,t:chain(t,weights),seg=32,steps=62,axis=(1,0,0))


def create():
    m=Sculpt()
    rig(m)
    face(m)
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
    turn('Head',y=10)
    blink=arc(t,.31,.348,.38,.42) if action in ('Idle','Sit','Wait') else 0
    hit=wind=recoil=0
    if action in ('Idle','Wait','Meow'):
        move('Chest',y=5*sin(2*u))
        turn('Head',1.6*sin(2*u),3*sin(u),4*cos(u))
        turn('Ear.R',z=-7*arc(t,.07,.11,.13,.18))
        turn('Ear.L',z=13*arc(t,.52,.55,.57,.65))
        if action=='Wait':
            turn('Head',-9,8*sin(u),8*cos(u))
            move('Hand.R',-30,97,68)
            turn('Hand.R',-44)
        if action=='Meow':
            call=arc(t,.09,.28,.51,.83)
            blink=arc(t,.17,.27,.50,.76)
            turn('Head',-14*call,z=6*call)
            move('Chest',y=25*call)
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
        turn('Tail',z=13*sit)
        turn('Tail.1',z=-9*sit)
        blink=max(blink,nap,.98*stretch)
    elif action in ('Left','Right','Both'):
        # At 30 Hz: cock on frame one, hit on two, pin through three.
        # Change the silhouette with a wide swing, then plant the paw.
        f=t*length*FPS
        wind=arc(f,0,1,1,2)
        hit=arc(f,1,2,3,6)
        recoil=arc(f,3,6,6,11)
        settle=arc(f,6,10,10,15)
        both=action=='Both'
        sign=0 if both else -1 if action=='Left' else 1
        pivot=13*wind+20*hit+7*recoil if sign>0 else 0
        turn('Root',y=pivot)
        turn('Head',y=-.7*pivot)
        move('Chest',sign*(35*hit-14*wind),20*wind-62*hit+16*recoil,20*hit-19*wind)
        turn('Head',-5*wind+3*hit-4*recoil,4*sign*hit,sign*(8*wind-9*hit+5*recoil))
        scale('Head',1+.044*hit,1-.074*hit,1)
        blink=.12*hit
        for s,k in SIDES:
            if both or sign==s:
                swipe=action=='Right'
                move('Hand'+k,s*((157 if swipe else 122)*wind+(50 if both else 184)*hit+62*recoil),
                     (171 if swipe else 240)*wind+70*hit+91*recoil-9*settle,
                     30*wind+(16 if both else -122 if swipe else -62)*hit+37*recoil)
                turn('Hand'+k,-40*wind-42*hit-35*recoil,9*s*wind,s*(23*wind-9*hit+13*recoil))
                scale('Hand'+k,1+.23*hit,1-.18*hit,1+.16*hit)
            else:
                move('Hand'+k,-sign*35*hit,48*hit-20*wind-16*recoil,-51*hit)
            turn('Ear'+k,z=s*(7*wind-14*hit+9*recoil-4*settle))
        turn('Tail',z=5*hit-5*recoil-.8*pivot)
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
        turn('Tail',x=13*tuck)
        turn('Head',x=8*tuck,z=8*down)
        for s,k in SIDES:
            move('Hand'+k,s*44*tuck,86*tuck,40*tuck)
            turn('Hand'+k,-59*tuck)
            move('Shoe'+k,0,55*tuck,46*tuck)
        blink=tuck
    for i in range(2,6):
        turn(f'Tail.{i}',y=5*sin(u-.51*i),z=5*sin(u-.73*i)-4*recoil)
    for s,k in SIDES:
        turn('Ear'+k,z=s*2*sin(2*u+s))
        closed=ease(blink,0,.8)
        scale('Eye'+k,1-.12*closed,max(.001,1-closed),1)
        move('Eye'+k,z=-86*ease(closed,.75,1))
        reveal('Lid'+k,ease(closed,.32,.76))
    data[:,3:7]=Rotation.from_euler('xyz',angles,degrees=True).as_quat()
    return data


def motion(m):
    for action,length in CLIPS:
        frames=np.stack([frame(m,action,t,length) for t in np.linspace(0,1,round(length*FPS)+1)])
        for prev,cur in zip(frames,frames[1:]):
            cur[(prev[:,3:7]*cur[:,3:7]).sum(axis=1)<0,3:7]*=-1
        yield action,length,frames
