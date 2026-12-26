"""Small surface modelling toolkit for the Gemini figurine.

The drafting space follows the turnaround sheet (y down, z toward the viewer).
Only the writer changes it to a right-handed Y-up scene. All surfaces are real
triangles, with up to four armature influences per vertex.
"""
from dataclasses import dataclass
import numpy as np
from scipy.interpolate import PchipInterpolator, CubicSpline

A = np.asarray
sin, cos, pi = np.sin, np.cos, np.pi
TAU = 2*pi
FLOOR = 820
HAIR, SKIN, SATIN, GOLD, JEWEL, EYE, INK, FLAT, SHOE, FUR, SILK = range(1,12)


def rgb(c):
    if isinstance(c,str):
        return np.array(list(bytes.fromhex(c.lstrip('#'))),dtype=float)
    return A(c,dtype=float)


def mix(a,b,f):
    f=A(f)[...,None]
    return rgb(a)*(1-f)+rgb(b)*f


def ramp(values, *keys):
    x,cols=zip(*keys)
    return np.stack([np.interp(values,x,c) for c in np.array([rgb(c) for c in cols]).T],-1)


def normalize(p):
    n=np.linalg.norm(p,axis=-1,keepdims=True)
    return p/np.maximum(1e-9,n)


def mat_at(path,t,kind='natural'):
    if len(path)==2:
        a,b=map(A,path)
        return a+(b-a)*A(t)[...,None]
    steps=np.linalg.norm(np.diff(A(path)[:,:3],axis=0),axis=1)
    steps=np.maximum(steps,1e-4)
    u=np.r_[0,np.cumsum(steps)]/sum(steps)
    if kind=='pchip':
        return PchipInterpolator(u,path)(t)
    return CubicSpline(u,path,bc_type='natural')(t)


def path_samples(path,n):
    t=np.linspace(0,1,n+1)
    p=mat_at(path,t)
    if p.shape[1]>3:
        p[:,3:]=mat_at(path,t,'pchip')[:,3:]
    return p


def shaped(v, exponent):
    return np.sign(v)*np.abs(v)**exponent


def chain(t,keys):
    """Piecewise smooth skin weights. Keys are (distance, bone) pairs."""
    result={}
    t=A(t)
    k=[p[0] for p in keys]
    for i,(_,name) in enumerate(keys):
        a=np.interp(t,k,np.eye(len(keys))[i])
        result[name]=result.get(name,0)+a*a*(3-2*a)
    return result


@dataclass
class Joint:
    name:str
    parent:int
    pos:np.ndarray


class Sculpt:
    def __init__(self):
        self.joints=[]
        self.ids={}
        self.verts=[]
        self.indices=[]
        self.sections=[]
        self.n=0
        self.section='Gemini'
        self.bone='Root'

    def joint(self,name,parent,pos):
        assert name not in self.ids
        self.ids[name]=len(self.joints)
        self.joints.append(Joint(name,self.ids[parent] if parent else -1,A(pos,dtype=float)))

    def binding(self,bind,xyz,t):
        if bind is None: bind=self.bone
        if callable(bind): bind=bind(xyz,t)
        if isinstance(bind,str): bind={bind:1.}
        w=np.column_stack([np.broadcast_to(v,xyz.shape[:-1]).reshape(-1) for v in bind.values()])
        b=np.array([self.ids[k] for k in bind],dtype=np.uint8)
        sel=np.argsort(-w,axis=1)[:,:4]
        wt=np.take_along_axis(w,sel,1)
        wt=wt/np.maximum(1e-7,wt.sum(1)[:,None])
        assert np.all(wt.sum(1)>.999)
        bw=np.zeros((len(wt),4),dtype=np.uint8)
        bi=np.zeros_like(bw)
        bw[:,:wt.shape[1]]=np.rint(wt*255).astype('u1')
        bw[:,0]=(bw[:,0].astype(int)+255-bw.sum(1).astype(int)).astype('u1')
        bi[:,:wt.shape[1]]=b[sel]
        return bi,bw

    def surface(self,p,idx,col,mat,bind=None,norm=None,t=0):
        p=A(p)
        c=col(p,t) if callable(col) else rgb(col)
        c=np.clip(np.broadcast_to(c,p.shape).reshape(-1,3),0,255)
        bi,bw=self.binding(bind,p,t)
        v=p.reshape(-1,3)
        idx=A(idx,dtype=int).reshape(-1,3)
        tris=v[idx]
        cross=np.cross(tris[:,1]-tris[:,0],tris[:,2]-tris[:,0])
        ok=np.linalg.norm(cross,axis=-1)>1e-6
        idx=idx[ok]
        if norm is None:
            normals=np.zeros_like(v,dtype=float)
            for i in range(3):
                np.add.at(normals,idx[:,i],cross[ok])
            normals=normalize(normals)
        else:
            normals=normalize(np.broadcast_to(norm,p.shape).reshape(-1,3))
            rev=(normals[idx].sum(1)*cross[ok]).sum(1)<0
            idx[rev]=idx[rev,::-1]
        self.sections.append((self.section,len(idx)*3))
        self.indices.append(idx+self.n)
        self.verts.append((v,normals,c,np.full(len(v),mat,'u1'),bi,bw))
        self.n+=len(v)

    def grid(self,p,col,mat,bind=None,wrap=True,norm=None,t=0,reverse=False):
        rows,cols=p.shape[:2]
        ii=np.arange(cols if wrap else cols-1)
        a=np.arange(rows-1)[:,None]*cols+ii
        b=a-ii+(ii+1)%cols
        fs=np.array([[a,a+cols,b],[b,a+cols,b+cols]]).transpose(0,2,3,1).reshape(-1,3)
        self.surface(p,fs[:,::-1] if reverse else fs,col,mat,bind,norm,t)

    def orb(self,center,radii,col,mat=SATIN,bind=None,seg=18,rings=12,rot=None,power=1):
        theta=np.arange(seg)[None,:]*TAU/seg
        lat=np.linspace(-pi/2+.0001,pi/2-.0001,rings+1)[:,None]
        u=np.stack(np.broadcast_arrays(cos(lat)*sin(theta),sin(lat),cos(lat)*cos(theta)),axis=-1)
        a=shaped(u,power)*A(radii)
        n=shaped(u,2-power)/A(radii)
        if rot is not None:
            a=a@rot.T
            n=n@rot.T
        self.grid(a+A(center),col,mat,bind,norm=n,t=lat/pi+.5)

    def lathe(self,profile,col,mat=SATIN,bind=None,seg=28,steps=None,pleat=None,power=1,x=0,z=0):
        # Profiles run from crown to hem, [y, radiusX, radiusZ, (offsetZ)].
        p=A(profile,float)
        if steps:
            y=np.linspace(p[0,0],p[-1,0],steps+1)
            p=PchipInterpolator(p[:,0],p)(y)
        a=np.arange(seg)[None,:]*TAU/seg
        yy,rx,rz=[v[:,None] for v in p[:,:3].T]
        zz=z+(p[:,3,None] if p.shape[1]>3 else 0)
        r=1
        dy=0
        if pleat is not None:
            r,dy=pleat(a,yy)
        pts=np.stack(np.broadcast_arrays(x+rx*shaped(sin(a),power)*r,yy+dy,zz+rz*shaped(cos(a),power)*r),-1)
        self.grid(pts,col,mat,bind,t=np.linspace(0,1,len(p))[:,None],reverse=True)

    def tube(self,path,col,mat=SATIN,bind=None,seg=10,steps=None,axis=(0,0,1),power=1,twist=0,accent=None):
        # Control knots are [x,y,z,radius,(depth)].
        path=A(path,float)
        # Long curls and rounded hems are visible even when the user zooms in.
        # Keep the small bevels economical; spend extra radial samples on the silhouette.
        if mat in (HAIR,FUR) and max(path[:,3])>=8:
            seg=max(15,int(seg*1.42))
            steps=int((steps or 3*(len(path)-1))*1.80)
        elif mat in (SKIN,SATIN,SILK) and max(path[:,3])>=16:
            seg=max(15,int(seg*1.2))
            steps=int((steps or 3*(len(path)-1))*1.25)
        if path.shape[1]==4:
            path=np.column_stack((path,path[:,3]))
        if steps is None: steps=max(5,(len(path)-1)*3)
        knots=path_samples(path,steps)
        line=knots[:,:3]
        d=normalize(np.gradient(line,axis=0))
        ax=A(axis,dtype=float)
        e=np.cross(d,ax)
        for i in range(len(e)):
            if np.linalg.norm(e[i])<.05:
                e[i]=e[i-1] if i else np.cross(d[i],(1,0,0))
            if i and np.dot(e[i],e[i-1])<0: e[i]*=-1
        e=normalize(e)
        f=normalize(np.cross(e,d))
        a=np.arange(seg)[None,:]*TAU/seg+np.linspace(0,twist,len(line))[:,None]
        t=np.linspace(0,1,len(line))[:,None]
        pts=(line[:,None]+e[:,None]*(knots[:,3,None]*shaped(sin(a),power))[...,None]
             +f[:,None]*(knots[:,4,None]*shaped(cos(a),power))[...,None])
        if accent is not None:
            col=accent(pts,t,a)
        self.grid(pts,col,mat,bind,t=t,reverse=True)
        return pts

    def fan(self,outline,center,col,mat=GOLD,bind=None):
        outline=A(outline,float)
        pts=np.vstack([center,outline])
        k=np.arange(len(outline))+1
        faces=np.column_stack([np.zeros(len(k),int),k,k%len(k)+1])
        self.surface(pts,faces,col,mat,bind)

    def gem(self,center,size,bind=None,rotation=0,small=False,tilt=0):
        # Four-point setting, bevel, eight coloured facets and a central glint.
        a=np.arange(8)*pi/4+rotation
        r=np.where(np.arange(8)%2==0,1,.435)
        x,y=sin(a)*r,-cos(a)*r*1.13
        b=A([[cos(tilt),0,-sin(tilt)],[0,1,0],[sin(tilt),0,cos(tilt)]])
        def ring(scale,h):
            return A(center)+np.column_stack((x*scale,y*scale,np.full(8,h)))@b*size
        for sc,h,c,m in [(1.06,-.055,'542e54',INK),(1,.0,'f7a637',GOLD),(.92,.045,'ffeb96',GOLD),(.81,.085,'734376',SATIN)]:
            if small and sc in [1.06,.81]:continue
            self.fan(ring(sc,h),ring(0,h)[0],c,m,bind)
        edge=ring(.755,.115)
        peak=ring(0,.34)[0]
        cols=['c383ff','ff85ed','9049ea','5371ff','4cbcff','37e7fc','b6f6ff','ffeaf9']
        for i,c in enumerate(cols):
            tri=[peak,edge[i],edge[(i+1)%8]]
            self.surface(tri,[[0,1,2]],[mix(c,'ffffff',.48),rgb(c),rgb(c)],JEWEL,bind)
        if not small:
            self.fan(ring(.145,.346),ring(0,.35)[0],'fffffd',FLAT,bind)
