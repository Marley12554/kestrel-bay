from pathlib import Path
import struct, numpy as np
def groups():
    path=Path(__file__).resolve().parents[1]/"Content"/"Bay"/"Midtown.bin"
    with path.open("rb") as f:
        _,n,lights=struct.unpack('<3I',f.read(12))
        f.seek(12*lights+12+12*1024,1)
        crowd,=struct.unpack('<I',f.read(4))
        f.seek(36*crowd,1)
        body=0
        for i in range(n):
            tag,nv,ni,copies,colors=struct.unpack('<5I',f.read(20))
            if tag!=4:
                f.seek(24*nv+4*ni+colors+52*copies,1)
                continue
            pos=np.fromfile(f,'<f4',3*nv).reshape(-1,3)
            f.seek(12*nv,1)
            tri=np.fromfile(f,'<i4',ni).reshape(-1,3)
            f.seek(colors,1)
            for k in range(copies):
                x=np.fromfile(f,'<f4',12).reshape(4,3)
                rgb=list(f.read(4))
                uvw=(pos@x[:3]+x[3])*100
                pts=uvw[:,[2,0,1]].copy();pts[:,0]*=-1
                yield body,pts,tri,rgb
                body+=1
if __name__=='__main__':
    for j,p,t,c in groups():
        if p[:,2].max()>98:print(j,len(p),str(c[:3]),np.round(p.min(0),1),np.round(p.max(0),1))
