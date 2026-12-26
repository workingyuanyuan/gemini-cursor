"""Pose curves for the 16 clips. Angles use local right-handed X, Y, Z degrees."""
from math import sin, cos, pi
import numpy as np
from scipy.spatial.transform import Rotation
from sculpt import FLOOR

# Order, length and sample rate are also checked against the native player in tests.
FPS=30
CLIPS=[
    ('Idle',4), ('Walk',.8), ('Run',.5), ('Sit',3), ('Doze',2), ('Sleep',4),
    ('Wake',1.5), ('Left',.6), ('Right',.6), ('Both',.7), ('Drag',1), ('Wait',2),
    ('Scroll',.8), ('Meow',1.2), ('Spin',1.8), ('Tumble',2.4)
]


def ease(x,a,b):
    u=max(0,min(1,(x-a)/(b-a)))
    return u*u*(3-2*u)


def arc(x,a,b,c,d):
    return ease(x,a,b)*(1-ease(x,c,d))


def frame(m,action,t):
    u=2*pi*t
    matrix=np.zeros((len(m.joints),10),dtype=np.float32)
    matrix[:,7:]=1
    rot=np.zeros((len(m.joints),3))
    def turn(joint,x=0,y=0,z=0):
        rot[m.ids[joint]]+=(x,y,z)
    def move(joint,x=0,y=0,z=0):
        matrix[m.ids[joint],:3]+=(x,y,z)
    def scale(joint,x=1,y=1,z=1):
        matrix[m.ids[joint],7:]=(x,y,z)
    def visible(joint,factor):
        f=max(.0005,factor)
        scale(joint,f,f,f)
    # A blink on every stride flickers at desktop scale. Use it on quiet beats.
    blink=arc(t,.315,.350,.377,.414) if action in ('Idle','Sit','Wait') else 0
    blinkR=blinkL=blink
    mouth=0
    damp=1
    if action in ('Idle','Sit','Sleep','Wait'):
        move('Chest',0,2.6*sin(u*2),0)
        turn('Chest',2*sin(u*2))
        turn('Head',1.4*sin(u*2-.38),3*sin(u),3*sin(u))
    if action=='Idle':
        turn('Head',1+sin(2*u),-5*cos(u),-4*cos(u))
        turn('Ear.L',z=15*arc(t,.08,.11,.120,.16))
        turn('Ear.R',z=-16*arc(t,.60,.633,.64,.687))
        turn('Thigh.R',0,-6,-1)
        turn('Shoe.L',0,8)
        turn('Tail.2',z=9*sin(u-.55))
        turn('Tail.3',z=-10*sin(u*2))
        turn('Spine',y=2*sin(u))
        for s,k in [(-1,'.R'),(1,'.L')]:
            turn('Arm'+k,z=-s*(10+4*cos(u+s*.3)))
            turn('Sleeve'+k,z=s*(6+3*sin(u*2)))
    elif action in ('Walk','Run','Drag'):
        fast=action=='Run'
        reach=action=='Drag'
        step=(35 if fast else 23)*sin(u)
        lift=(38 if fast else 16)*(sin(u+.32)**2)
        move('Hips',7*sin(u),lift-5)
        turn('Chest',10 if fast else 5,8*cos(u),-4*sin(u))
        turn('Head',-6 if fast else -2,-5*cos(u),3*sin(u+.5))
        for s,k in [(-1,'.R'),(1,'.L')]:
            heel=max(0,-s*cos(u-.52))
            turn('Thigh'+k,step*s-6-heel*(15 if fast else 8),0,2*s)
            turn("Shin"+k,9+heel*(62 if fast else 34))
            turn("Hem"+k,-max(0,-step*s-10)*.38-heel*4)
            turn('Shoe'+k,heel*6-10-s*step*.3,4*s)
            if reach:
                turn("Arm"+k,-37,-24*s,15*s)
                turn("Sleeve"+k,-8,y=-s*16,z=12*s)
                turn('Hand'+k,y=6*s,z=s*12)
            else:
                turn('Arm'+k,-s*step*1.16,0,-s*(14 if fast else 8))
                turn('Sleeve'+k,-18 if fast else -6,0,s*4)
            turn('Ribbon'+k,12+8*cos(u+s*.7),0,s*3)
            turn('Wave'+k,8+3*sin(u*2-s),0,s*5)
        turn('Skirt',3,5*cos(u),-4*sin(u))
        turn('Tail',10,7*sin(u),5*sin(u))
        turn('Tail.1',0,12*sin(u-.5),9*sin(u-.7))
        turn('Locks',9 if fast else 4,-5*cos(u-.45),4*sin(u-.4))
        turn('Ends',5 if fast else 2,0,4*sin(u-.8))
        if fast: mouth=.58
    elif action in ('Sit','Doze','Sleep','Wake'):
        nap={'Doze':ease(t,0,1),'Sleep':1,'Wake':1-ease(t,.05,.48)}.get(action,0)
        sit={'Sit':ease(t,.01,.20),'Wake':1-ease(t,.12,.54)}.get(action,1)
        stretch=arc(t,.22,.52,.68,1) if action=='Wake' else 0
        move('Hips',0,-sit*164+14*stretch,0)
        turn('Spine',4*sit+4*nap-13*stretch,0,-4*nap)
        turn('Head',3*sit+4*nap-6*stretch,6*nap,19*nap+2*sit)
        turn("Skirt",-21*sit)
        move('Skirt',0,5*sit,0)
        turn("Hem.R",-17*sit)
        turn("Hem.L",-17*sit)
        turn('Locks',-15*sit,0,-7*nap)
        turn('Ends',-12*sit)
        turn('Tail',0,8*sit,18*sit)
        turn('Tail.1',0,-14*sit,-12*sit)
        turn('Tail.2',-8*nap,-27*sit,-7*sit)
        turn('Tail.3',0,-8*sit,-11*sit)
        for s,k in [(-1,'.R'),(1,'.L')]:
            turn('Ribbon'+k,z=17*s*sit)
            turn('Thigh'+k,-83*sit,s*9*sit,0)
            turn('Shin'+k,25*sit)
            turn('Shoe'+k,-14*sit,s*10*sit)
            turn('Arm'+k,-40*sit-16*nap,-18*s*sit,s*(-20*sit+64*stretch))
            turn('Sleeve'+k,-28*sit-60*nap,-37*s*sit,s*(10*sit+35*stretch))
            turn('Ear'+k,z=-s*16*nap)
        if action!='Sit':
            blinkL=blinkR=max(nap,.96*stretch)
            mouth=stretch
        damp=.38 if action=='Sleep' else .72
    elif action in ('Left','Right','Both','Meow'):
        f=arc(t,.02,.3,.5,.98)
        both=action in ('Both','Meow')
        sign=1 if action in ('Right','Meow') else -1
        move('Hips',sign*9*f,f*(21 if both else 9))
        turn('Head',-6*f,sign*9*f,-sign*10*f)
        turn('Spine',-3*f,sign*8*f,sign*5*f)
        for s,k in [(-1,'.R'),(1,'.L')]:
            if both or s==sign:
                turn('Arm'+k,-24*f,-s*12*f,s*(53 if both else 62)*f)
                turn('Sleeve'+k,-23*f,-s*26*f,s*(46 if both else 14)*f)
                turn('Hand'+k,z=s*18*f)
            else:
                turn('Arm'+k,-12*f,0,-s*22*f)
                turn('Sleeve'+k,-15*f,-s*14*f,s*23*f)
            turn('Ear'+k,z=s*11*f)
        turn('Tail.1',z=19*f)
        if action=='Right': blinkL=arc(t,.12,.26,.63,.84)
        if action=='Meow': blinkR=blinkL=arc(t,.23,.32,.58,.73)
        mouth=f*(1 if both or action=='Left' else .0)
    elif action=='Wait':
        turn('Head',-10,10*sin(u),11*cos(u))
        for s,k in [(-1,'.R'),(1,'.L')]:
            turn('Arm'+k,-21,-26*s,s*(20+9*sin(u+s)))
            turn('Sleeve'+k,-45,-26*s,s*(30+12*sin(u+s)))
        turn('Tail.1',y=17*sin(u))
        mouth=.67
    elif action in ('Spin','Tumble','Scroll'):
        roll=action=='Scroll'
        fall=action=='Tumble'
        q=ease(t,.055,.72 if fall else .92)
        f=arc(t,0,.17,.76,.98)
        down=arc(t,.54,.70,.86,1) if fall else 0
        if roll:
            turn("Root",z=-360*q)
            move('Root',0,70*sin(pi*t)**2)
        else:
            turn('Root',0,(720 if fall else 360)*q,16*f*sin(pi*t)+down*46)
            move('Root',0,50*sin(pi*q)-down*75)
        turn('Head',12*f,0,9*f)
        turn('Spine',8*f,0,-10*down)
        turn('Locks',8*f,0,12*f)
        turn('Tail.1',0,14*f,-11*f)
        for s,k in [(-1,'.R'),(1,'.L')]:
            turn('Thigh'+k,-35*f+11*s*f,0,8*s*f)
            turn('Shin'+k,48*f-21*s*f)
            turn('Hem'+k,-(10-4*s)*f)
            turn('Arm'+k,-21*f,5*s*f,(27+18*s)*s*f)
            turn('Sleeve'+k,-8*f,0,14*s*f)
            turn('Ribbon'+k,0,0,s*11*f)
        blinkL=blinkR=f if not fall else .88*down
        mouth=.9*f
    # Phased follow-through along each secondary chain.
    turn('Ahoge',4*sin(u*2),0,10*damp*sin(u*2-.75))
    turn('Fringe',0,0,1.45*sin(u-.4)*damp)
    turn('Ends',0,4*damp*sin(u-.6),-3*damp*sin(u-.8))
    turn('Tail.2',0,6*damp*sin(u-.6),6*damp*sin(u-1))
    turn('Tail.3',0,7*damp*sin(u-.9),8*damp*sin(u-1.4))
    for s,k,closed in [(-1,'.R',blinkR),(1,'.L',blinkL)]:
        turn('Ear'+k,0,0,s*(2.8*sin(u+s*.34)*damp))
        turn('Tress'+k,1.5*sin(u*2),0,3*sin(u-.28)*damp)
        turn('Curl'+k,2.1*sin(u*2-.5),0,5*sin(u-.64)*damp)
        turn('Bun'+k,z=3*sin(2*u+s)*damp)
        # Shift the dormant expression inside the head. This keeps GLB exporters
        # and skinners happy without singular zero-scale matrices.
        w=ease(closed,.0,.80)
        scale('Eye'+k,1-.14*w,max(.001,1-w),1)
        move('Eye'+k,0,0,-75*ease(w,.84,1))
        visible("Lid"+k,ease(w,.40,.78))
        move('Lid'+k,0,0,-53*(1-ease(w,.30,.60)))
    visible('Mouth',mouth)
    move('Mouth',0,0,-50*(1-ease(mouth,.0,.28)))
    visible('Smile',1-ease(mouth,.05,.28))
    move('Smile',0,0,-55*ease(mouth,.05,.28))
    matrix[:,3:7]=Rotation.from_euler('xyz',rot,degrees=True).as_quat()
    return matrix


def ground(m,frames,name,soles):
    """Fit the ground plane to the skinned shoe soles, retaining airborne beats."""
    if name not in ('Walk','Run','Drag','Sit','Wake'): return
    # Y-up transforms in joint space. Only the hip-to-sole chains are needed.
    y_up=np.array([1.,-1.,1.])
    hip=m.ids['Hips']
    lowest=np.full(len(frames),np.inf)
    for side in ('.L','.R'):
        foot=m.ids['Shoe'+side]
        points=(soles[foot]-m.joints[foot].pos)*y_up
        offset=np.zeros((len(frames),3))
        orient=np.broadcast_to(np.eye(3),(len(frames),3,3))
        joint=foot
        while joint!=hip:
            bone=m.joints[joint]
            spin=Rotation.from_quat(frames[:,joint,3:7]).as_matrix()
            orient=spin@orient
            offset=np.einsum('ijk,ik->ij',spin,offset)+(bone.pos-m.joints[bone.parent].pos)*y_up
            joint=bone.parent
        y=(orient[:,1]@points.T).min(axis=1)+offset[:,1]+FLOOR-m.joints[hip].pos[1]
        lowest=np.minimum(lowest,y)
    # The movement is authored in the hips. The root stays still for foot plants.
    t=np.linspace(0,1,len(frames))
    if name=='Run':
        lift=46*np.maximum(0,np.sin(2*pi*t+.08)**2-.15)**1.4
    elif name=='Wake':
        lift=14*np.array([arc(s,.22,.52,.68,1) for s in t])
    else:
        lift=0
    frames[:,hip,1]=lift-lowest


def motion(m):
    soles={}
    for side in ('.L','.R'):
        j=m.ids['Shoe'+side]
        soles[j]=np.concatenate([v for (part,_),(v,_,_,_,b,_) in zip(m.sections,m.verts)
                                 if part=='Shoes' and b[0,0]==j])
    for name,length in CLIPS:
        frames=np.stack([frame(m,name,t) for t in np.linspace(0,1,round(FPS*length)+1)])
        ground(m,frames,name,soles)
        for prev,current in zip(frames,frames[1:]):
            swapped=(prev[:,3:7]*current[:,3:7]).sum(axis=1)<0
            current[swapped,3:7]*=-1
        yield name,length,frames
