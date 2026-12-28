"""Export identical skin, triangles and clips to glTF and the compact native resource."""
import argparse
import glb
from pathlib import Path
import struct
import numpy as np

from character import create
from choreography import motion
from sculpt import FLOOR, normalize, FLAT
from lighting import ambient

ROOT=Path(__file__).resolve().parents[1]
SCALE=1./FLOOR
VERTEX=np.dtype([('xyz','<3f4'),('normal','<3f4'),('rgba','4u1'),('joints','4u1'),('skin','4u1'),('shade','4u1')])


def world(v):
    p=np.array(v,dtype='f4')
    p[...,1]=FLOOR-p[...,1]
    return p


def geometry(m):
    pos,n,col,mat,joints,w=[np.concatenate(a) for a in zip(*m.verts)]
    n=normalize(n)
    n[np.linalg.norm(n,axis=1)<.5]=[0,0,1]
    n[:,1]*=-1
    vertices=np.zeros(m.n,dtype=VERTEX)
    vertices['xyz']=world(pos)
    vertices['normal']=n
    vertices['rgba'][:,:3]=np.rint(col)
    vertices['rgba'][:,3]=mat
    vertices['joints']=np.where(w==0,0,joints)
    vertices['skin']=w
    idx=np.concatenate(m.indices)[:,::-1].copy().astype('<u4')
    # Flat meshes don't need a material ID in the native pigment pass.
    # Named regions let the dragon shader ink overlaps between white parts.
    if any(name=='Porcelain' for name,_ in m.sections):
        assert np.all(mat==FLAT)
        regions={'Porcelain':1}
        vertices['rgba'][:,3]=np.concatenate([
            np.full(len(v[0]),regions.setdefault(name,len(regions)+1),dtype='u1')
            for (name,_),v in zip(m.sections,m.verts)
        ])
    if not np.all(mat==FLAT):
        vertices['shade']=ambient(vertices,idx)
    vertices['shade'][:,2]=np.concatenate([
        np.full(len(v[0]),255 if name=='Micro' else 125 if name=='Jewellery' else 0,dtype='u1')
        for (name,_),v in zip(m.sections,m.verts)
    ])
    return vertices,idx


def native(dest,m,mesh,animations):
    v,idx=mesh
    assert (v["skin"].sum(1)==255).all(), "Weights must add to one"
    with dest.open('wb') as f:
        f.write(struct.pack('<4s4I',b'GMC2',len(v),idx.size,len(m.joints),len(animations)))
        f.write(v.tobytes())
        f.write(idx.tobytes())
        for b in m.joints:
            f.write(struct.pack('<i3f32s',b.parent,*world(b.pos),b.name.encode('ascii')))
        for name,length,data in animations:
            f.write(struct.pack('<If',len(data),length))
            f.write(data.astype('<f4').tobytes())


def gltf(dest,m,mesh,animations,model_name='Gemini'):
    v,idx=mesh
    assert (v["skin"].sum(1)==255).all(), "Weights must add to one"
    blob=bytearray()
    views=[]
    accessors=[]
    def accessor(a,kind,normal=False,ends=False,target=None):
        a=np.ascontiguousarray(a)
        blob.extend(b'\0'*(-len(blob)%4))
        view=dict(buffer=0,byteOffset=len(blob),byteLength=a.nbytes)
        if target: view['target']=target
        fields=dict(bufferView=len(views),type=kind,count=len(a),
                    componentType={'float32':5126,'uint8':5121,'uint32':5125}[a.dtype.name])
        if normal: fields.update(normalized=True)
        if ends:
            fields.update(min=np.atleast_1d(a.min(0)).tolist(),max=np.atleast_1d(a.max(0)).tolist())
        views.append(view)
        blob.extend(a.tobytes())
        accessors.append(fields)
        return len(accessors)-1
    colors=v['rgba'][:,:3].astype(float)/255
    linear=glb.linear_rgb(colors)
    rgb=np.column_stack([linear,np.ones(len(linear))]).astype('f4')
    attrs=dict(POSITION=accessor((v['xyz']*SCALE).astype('f4'),'VEC3',ends=True,target=34962),
               NORMAL=accessor(v['normal'],'VEC3',target=34962),
               COLOR_0=accessor(rgb,'VEC4',target=34962),
               JOINTS_0=accessor(v['joints'],'VEC4',target=34962),
               WEIGHTS_0=accessor(v['skin'],'VEC4',normal=True,target=34962))
    attr_positions=world([b.pos for b in m.joints])*SCALE
    count=len(m.joints)
    nodes=[]
    local=[]
    for i,b in enumerate(m.joints):
        t=attr_positions[i]-(attr_positions[b.parent] if b.parent>=0 else 0)
        local.append(t)
        node=dict(name=b.name,translation=t.tolist())
        if b.name in ('Mouth','Lid.R','Lid.L'):
            initial=animations[0][2][0,i]
            node.update(translation=(t+initial[:3]*SCALE).tolist(),scale=initial[7:].tolist())
        children=[j for j,child in enumerate(m.joints) if child.parent==i]
        if children: node['children']=children
        nodes.append(node)
    inv=np.tile(np.eye(4,dtype='f4'),(count,1,1))
    inv[:,3,:3]=-attr_positions
    skin=dict(name=model_name,skeleton=0,joints=list(range(count)),
              inverseBindMatrices=accessor(inv,'MAT4'))
    mesh_name='Gemini • Starfall' if model_name=='Gemini' else model_name
    nodes.append(dict(name=mesh_name,mesh=0,skin=0))
    primitive=dict(attributes=attrs,indices=accessor(idx.reshape(-1),'SCALAR',target=34963),material=0)
    tracks=[]
    for name,length,frames in animations:
        channels=[]
        samplers=[]
        times=accessor(np.linspace(0,length,len(frames),dtype='f4'),'SCALAR',ends=True)
        for j in range(count):
            data=frames[:,j,:]
            for field,start,end,default in [('translation',0,3,[0,0,0]),('rotation',3,7,[0,0,0,1]),('scale',7,10,[1,1,1])]:
                value=data[:,start:end]
                # Keep every channel affected by another clip, including reset keys.
                if not any(np.any(np.abs(other[:,j,start:end]-default)>1.e-5) for _,_,other in animations): continue
                if field=='translation': value=value*SCALE+local[j]
                if np.all(np.abs(value-value[0])<1.e-6):
                    value=value[:1]
                    tx=accessor(np.array([0],dtype='f4'),'SCALAR',ends=True)
                else: tx=times
                out=accessor(value,'VEC4' if field=='rotation' else 'VEC3')
                channels.append(dict(sampler=len(samplers),target=dict(node=j,path=field)))
                samplers.append(dict(input=tx,output=out,interpolation='LINEAR'))
        tracks.append(dict(name=name,samplers=samplers,channels=channels))
    doc=dict(asset=dict(version='2.0',generator='Gemini cursor / tools/bake.py'),scene=0,
             scenes=[dict(nodes=[0,count],name=model_name)],nodes=nodes,skins=[skin],animations=tracks,
             meshes=[dict(name=model_name,primitives=[primitive])],
             materials=[dict(name='Hand-painted',doubleSided=True,pbrMetallicRoughness=dict(metallicFactor=0,roughnessFactor=.8))],
             accessors=accessors,bufferViews=views,buffers=[dict(byteLength=len(blob))])
    if model_name in ('GeminiCat','WhiteDragon'):
        doc['extensionsUsed']=['KHR_materials_unlit']
        doc['materials'][0].update(name='Indigo' if model_name=='GeminiCat' else 'White Dragon',
                                   extensions={'KHR_materials_unlit':{}})
    glb.write(dest,doc,blob)


def bake(name,model_name,create_model,make_motion):
    model=create_model()
    mesh=geometry(model)
    clips=list(make_motion(model))
    native(ROOT/f'build/{name}.bin',model,mesh,clips)
    gltf(ROOT/f'models/{model_name}.glb',model,mesh,clips,model_name)
    print(f'{model_name}: {model.n:,} vertices / {len(mesh[1]):,} triangles / '
          f'{len(model.joints)} joints / {len(clips)} clips')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('model',nargs='?',choices=('gemini','cat','dragon'),
                        help='Bake a single model (default: all).')
    args=parser.parse_args()
    for d in ('build','models'): (ROOT/d).mkdir(exist_ok=True)
    if args.model in (None,'gemini'):
        bake('gemini','Gemini',create,motion)
    if args.model in (None,'cat'):
        from cat import create as create_cat, motion as cat_motion
        bake('cat','GeminiCat',create_cat,cat_motion)
    if args.model in (None,'dragon'):
        from dragon import create as create_dragon, motion as dragon_motion
        bake('dragon','WhiteDragon',create_dragon,dragon_motion)
