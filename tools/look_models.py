"""Make standalone, rigged GLBs from the palettes produced by appearance.exe."""
from pathlib import Path
import numpy as np
import glb

ROOT=Path(__file__).resolve().parents[1]
LOOKS=[('Mist',1.08),('Cream',1.205),('Prism',1.0),('Paper',1.32)]


def apply(doc,blob,rgba,name,head):
    # Mirror the native local transforms. Inverse binds remain in the original
    # rest space. Absolute root translation keys must receive the floor offset.
    body=820/(820+(head-1)*394)
    scale={'Root':[body]*3,'Head':[head]*3,'Locks':[1/head]*3,
           'Tail':[1+(head-1)*.6,1.,1.]}
    delta={'Root':-(1-body)*408/820,'Locks':-12*(head-1)/820}
    for node in doc['nodes']:
        key=node['name']
        if key in scale: node['scale']=scale[key]
        if key in delta: node['translation'][1]+=delta[key]
    for clip in doc['animations']:
        for channel in clip['channels']:
            target=channel['target']
            key=doc['nodes'][target['node']]['name']
            if key in scale and target['path']=='scale':
                raise ValueError(f'Unexpected animated scale of {key}')
            if key in delta and target['path']=='translation':
                attr=clip['samplers'][channel['sampler']]['output']
                glb.floats(doc,blob,attr)[:,1]+=delta[key]
    primitive=doc['meshes'][0]['primitives'][0]
    colors=glb.floats(doc,blob,primitive['attributes']['COLOR_0'])
    if rgba.shape!=colors.shape or (rgba[:,3]!=255).any():
        raise ValueError('Palette does not match the rig. Rebuild both in the same directory.')
    colors[:,:3]=glb.linear_rgb(rgba[:,:3]/255.)
    # Keep the illustrated colours in glTF viewers regardless of their lights.
    doc['extensionsUsed']=['KHR_materials_unlit']
    doc['materials'][0].update(name=name,extensions={'KHR_materials_unlit':{}})
    doc['scenes'][0]['name']='Gemini / '+name


def build():
    dest=ROOT/'dist/looks'
    dest.mkdir(parents=True,exist_ok=True)
    swatches=np.fromfile(ROOT/'build/looks.rgba','u1').reshape(len(LOOKS),-1,4)
    for i,(name,head) in enumerate(LOOKS):
        doc,blob=glb.load(ROOT/'models/Gemini.glb')
        apply(doc,blob,swatches[i],name,head)
        out=dest/f'{i+1:02}-Gemini-{name}.glb'
        glb.write(out,doc,blob)
        print(f'{out.name}: {len(doc["skins"][0]["joints"])} joints / {len(doc["animations"])} clips')


if __name__=='__main__':
    build()
