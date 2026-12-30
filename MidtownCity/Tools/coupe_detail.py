"""Create a shared close-range mesh from the original Artec photogrammetry OBJ.
Run coupe_uv.js first. Retain UV islands while welding the geometry across them.
"""
from pathlib import Path
import numpy as np,struct
base=Path(__file__).resolve().parents[2]
d=base/'MergeTools'/'car'
def load(name,dtype=np.uint32):return np.fromfile(d/(name+'.dat'),dtype)
uv=load('uv',np.float32).reshape(-1,2)
p=np.load(d/'aligned.npy')*[-.1,-.1,.1]
p[:,2]-=p[:,2].min()
source=load('vertex')
orig=load('corners').reshape(-1,3)
# Quantize in centimetres using common geometric positions. Split shading
# vertices at captured chart seams only after identifying dead triangles.
key=np.floor((p+300.)/2.18).astype(np.int64)@np.array([1000000,1000,1])
_,inv=np.unique(key,return_inverse=True)
def average(x,indices):
    n=np.bincount(indices)
    return np.stack([np.bincount(indices,y)/n for y in x.T],axis=1)
xyz=average(p,inv)
geo=inv[source]
i,j,k=geo[orig].T
orig=orig[(i!=j)&(i!=k)&(j!=k)]
del i,j,k
orig=orig[np.unique(np.sort(geo[orig],axis=1),axis=0,return_index=True)[1]]
xy=geo*4000000+load('chart')
keys,remap=np.unique(xy,return_inverse=True)
uv=average(uv,remap)
tri=remap[orig]
pos=xyz[keys//4000000]
a,b,c=pos[tri].transpose(1,0,2)
face=np.cross(b-a,c-a)
if np.sum(face*a)<0:face*=-1
else:tri=tri[:,::-1]
def unit(v):return v/np.maximum(np.linalg.norm(v,axis=1,keepdims=True),1.e-9)
def accumulate(n,ids,v):
    out=np.zeros((n,3))
    for col in ids.T:np.add.at(out,col,v)
    return out
norm=unit(accumulate(len(xyz),geo[orig],face))[keys//4000000]
u,v,w=uv[remap[orig]].transpose(1,0,2)
du,dv=v-u,w-u
sign=np.where(du[:,0]*dv[:,1]-du[:,1]*dv[:,0]<0,-1.,1.)[:,None]
tx=accumulate(len(pos),tri,unit(((b-a)*dv[:,1:2]-(c-a)*du[:,1:2])*sign))
ty=accumulate(len(pos),tri,unit(((c-a)*du[:,0:1]-(b-a)*dv[:,0:1])*sign))
t=unit(tx-norm*np.sum(tx*norm,axis=1,keepdims=True))
flip=np.where(np.sum(np.cross(norm,t)*ty,axis=1)<0,-1.,1.)
used,idx=np.unique(tri.ravel(),return_inverse=True)
data=np.column_stack((pos,norm,t,flip,uv))[used].astype('<f4')
assert np.isfinite(data).all()
with open(base/'MidtownCity/Content/Bay/CoupeDetail.bin','wb')as f:
    f.write(struct.pack('<ii',len(data),idx.size))
    f.write(data.tobytes())
    f.write(idx.astype('<i4').tobytes())
print('Detailed traffic model:',len(data),'vertices,',len(tri),'triangles')
