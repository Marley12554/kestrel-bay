"""Build a compact welded, vertex-coloured LOD from the Artec car OBJ."""
from pathlib import Path
import numpy as np,mmap,struct,sys
from PIL import Image
base=Path(__file__).resolve().parents[2]
directory=base/'MergeTools'/'car'
if 'read' in sys.argv:
    with open(directory/'FIN_CAR.obj','rb') as fp:
        src=mmap.mmap(fp.fileno(),0,access=mmap.ACCESS_READ)
        def field(tag):
            i=src.find(b'\n'+tag)+1
            j=src.find(b'\n\r',i)
            print(tag,i,j,src[j-22:j+19])
            return src[i:j].replace(tag,b' ')
        p=np.fromstring(field(b'v '),sep=' ',dtype=np.float32).reshape(-1,3)
        t=np.fromstring(field(b'vt '),sep=' ',dtype=np.float32).reshape(-1,3)
        uv=np.asarray(Image.open(directory/'textures/Model_BaseColor.png').convert('RGB'))
        rgb=uv[((1-t[:,1])*len(uv)).astype(int)%len(uv),(t[:,0]*uv.shape[1]).astype(int)%uv.shape[1]]
        # node MidtownCity/Tools/obj_faces.js builds the indexed buffers.
        faces=np.fromfile(directory/'faces.bin',np.uint32).reshape(-1,3)
        rgb=rgb[np.fromfile(directory/'uv.bin',np.uint32)]
        print(p.shape,rgb.shape,faces.shape,faces.max(),p.min(0),p.max(0))
        np.savez(directory/'weld.npz',p=p,c=rgb,f=faces)
a=np.load(directory/'weld.npz')
p=a['p'].astype(float)
p-=p.mean(0)
_,axes=np.linalg.eigh(p.T@p)
p=p@axes[:,::-1]
p-=.5*(p.max(0)+p.min(0))
print(np.ptp(p,axis=0),axes)
for i in range(2):
    for j in range(i+1,3):
        print(i,j)
        hist,_,_=np.histogram2d(p[:,j],p[:,i],bins=(15,52))
        print('\n'.join(''.join('@' if v>3500 else '#' if v>550 else '+' if v>25 else '.' if v else ' ' for v in row)for row in hist[::-1]))
np.save(directory/'aligned.npy',p)

# Reduce 5.7 million faces to a traffic LOD. Smooth normals are calculated
# after welding, with the base colour baked into each compact vertex.
p=p*np.array([-.1,-.1,.1])
p[:,2]-=p[:,2].min()
key=np.floor((p+300)/6.4).astype(np.int64)@np.array([1000000,1000,1])
_,inv=np.unique(key,return_inverse=True)
counts=np.bincount(inv)
def reduce(v):return np.stack([np.bincount(inv,x)/counts for x in v.T],axis=1)
p=reduce(p)
colors=reduce(np.power(a['c']/255.,2.2)*255)
tri=inv[a['f']].astype(np.int32)
tri=tri[(tri[:,0]!=tri[:,1])&(tri[:,1]!=tri[:,2])&(tri[:,0]!=tri[:,2])]
tri=tri[np.unique(np.sort(tri,axis=1),axis=0,return_index=True)[1]]
norm=np.zeros(p.shape)
a,b,d=p[tri].transpose(1,0,2)
n=np.cross(b-a,d-a)
if np.sum(n*a)<0:n*=-1
else:tri=tri[:,::-1]
for col in tri.T:np.add.at(norm,col,n)
norm/=np.maximum(1.e-9,np.linalg.norm(norm,axis=1)[:,None])
print('model',len(p),len(tri),colors.mean(0))
with open(base/'MidtownCity'/'Content'/'Bay'/'Coupe.bin','wb') as out:
    out.write(struct.pack('<II',len(p),tri.size))
    out.write(np.column_stack([p,norm]).astype('<f4').tobytes())
    out.write(np.clip(colors,3,255).astype(np.uint8).tobytes())
    out.write(tri.astype('<i4').tobytes())
