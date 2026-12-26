"""Bake a local, pose-independent occlusion term for soft small-scale shading."""
import numpy as np
from embreex.rtcore_scene import EmbreeScene
from embreex.mesh_construction import TriangleMesh
from scipy import sparse
from sculpt import EYE, INK, JEWEL, FLAT


def ambient(vertices, triangles, rays=56):
    xyz=np.ascontiguousarray(vertices['xyz'])
    normals=np.ascontiguousarray(vertices['normal'])
    style=vertices['rgba'][:,3]
    # Ignore painted-on facial features so opening the eyes doesn't leave a
    # baked shadow behind on the cheeks. The gem facets are self-illuminated.
    mask=np.isin(style[triangles[:,0]],[INK,JEWEL,FLAT,EYE],invert=True)
    scene=EmbreeScene()
    mesh=TriangleMesh(scene,xyz,triangles[mask].astype('i4'))
    start=xyz+normals*1.25
    tangent=np.cross(normals,np.where((np.abs(normals[:,2:])<.94),[0,0,1.],[0,1.,0])).astype('f4')
    tangent/=np.maximum(1e-7,np.linalg.norm(tangent,axis=1,keepdims=True))
    bitangent=np.cross(normals,tangent)
    shade=np.zeros((len(vertices),2),'f4')
    light=np.array([-.40,.76,.51],'f4')
    for i in range(rays):
        t=(i+.5)/rays
        angle=i*2.39996323
        ray=(normals*np.sqrt(1-t)+np.sqrt(t)*(np.cos(angle)*tangent+np.sin(angle)*bitangent)).astype('f4')
        distance=scene.run(start,ray,query='DISTANCE')
        strength=np.exp(-np.minimum(distance,200)/48)*(distance<170)
        shade[:,0]+=strength/rays
        shade[:,1]+=strength*np.clip(ray@light,0,1)*2/rays
    # Relax across the same continuous surface only, never across a seam.
    a,b=triangles[:,[0,1,2]].ravel(),triangles[:,[1,2,0]].ravel()
    neighbors=sparse.coo_matrix((np.ones(len(a),'f4'),(a,b)),shape=(len(xyz),len(xyz))).tocsr()
    neighbors+=neighbors.T
    count=np.maximum(neighbors.sum(1).A,1)
    for _ in range(2):
        shade=.65*shade+.35*(neighbors@shade)/count
    result=np.zeros((len(xyz),4),'u1')
    result[:,:2]=np.rint(np.clip(shade,0,1)*255)
    # Store as bytes so that an aligned native vertex is only 40 bytes.
    del mesh
    return result
