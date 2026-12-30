"""Bake NYC Open Data geometries in the Fifth Avenue coordinate system (metres)."""
from pathlib import Path
import csv, sys, math, struct, io, collections, itertools, zlib
import numpy as np
import pyproj, shapely, mapbox_earcut
from shapely.geometry import box
root=Path(__file__).resolve().parents[2]
raw=root/'MergeTools'
game=root/'MidtownCity'/'Content'/'Bay'
csv.field_size_limit(10000000)
scale=np.hypot(.488,.873)
c,s=.873/scale,.488/scale
prj=pyproj.Transformer.from_crs(4326,32118,always_xy=True)
def transform(xy):
    x,y=prj.transform(xy[:,0],xy[:,1])
    x-=301419-208.099
    y-=65177-573.891
    return np.column_stack((x*s+y*c,x*c-y*s))
def records(file):
    with open(raw/file,encoding="utf-8-sig",newline="") as fp:
        yield from csv.DictReader(fp)
def project(wkt):
    return shapely.transform(shapely.from_wkt(wkt),transform)
if __name__=="__main__" and 'test' in sys.argv:
    for row in records('shore.csv'):print(row['boroname'],project(row['the_geom']).bounds)
    count=collections.Counter()
    for row in records('roads2.csv'):
        count[row["rw_type"],row['trafdir']]+=1
        if row['full_street_name'] in ('5 AVENUE','5 AVE','FIFTH AVENUE','W 34 STREET','WEST 34 STREET') and row['boroughcode']=='1':
            shape=project(row['the_geom'])
            if shape.distance(shapely.Point(45,81))<25:print(row['full_street_name'],shape,row['trafdir'],row['streetwidth'])
    print(count)
# One byte per map pixel. Coordinates north/east along the Manhattan grid.
def streets():
    from PIL import Image,ImageDraw
    mapimage=Image.new('L',(2560,3840))
    ink=ImageDraw.Draw(mapimage)
    def pix(p):
        return ((p[:,1]+11264)/16,(24576-p[:,0])/16)
    land=[]
    for row in records("shore.csv"):
        for poly in shapely.simplify(project(row["the_geom"]),3.2).geoms:
            if poly.area<250:continue
            p=np.asarray(poly.exterior.coords)[:-1,:].copy()
            ink.polygon(list(zip(*pix(p))),int(row['borocode']))
            ids=mapbox_earcut.triangulate_float64(p,np.array([len(p)],np.uint32))
            land.append((p,ids))
    print('islands',len(land))
    nodes={}; edges=[]; names={}; points=[]
    cells=collections.defaultdict(list)
    def add(x,y):
        key=(round(x*2),round(y*2))
        if key not in nodes:
            nodes[key]=len(points)
            points.append((x*100,y*100))
        return nodes[key]
    for r in records("roads2.csv"):
        direction=r['trafdir']
        if direction not in ('FT','TF','TW'):continue
        kind=int(r['rw_type'] or 0)
        name=(r['full_street_name'] or 'LOCAL ROAD').strip()
        num=names.setdefault(name,len(names))
        width=float(r['streetwidth'] or '32')*.3048
        width=min(26,max(6,width if width>2 else 10))
        for trail in project(r['the_geom']).geoms:
            path=np.asarray(trail.simplify(.9).coords)
            # Subdivide long edges to keep the nearest road and the stream
            # cell local, even on long elevated spans.
            last=None
            for a,b in zip(path,path[1:]):
                length=math.hypot(*(a-b))
                if length<.3:continue
                count=max(1,math.ceil(length/80.))
                if last is None:last=add(*a)
                for j in range(1,count+1):
                    node=add(*(a+(b-a)*(j/count)))
                    if node!=last:
                        i,k=(node,last) if direction=='TF' else (last,node)
                        edges.append((i,k,num,width*50,int(direction=='TW'),kind))
                        last=node
            ink.line(list(zip(*pix(path))),7 if kind in (2,3,4) or width>16 else 6,1)
    print('roads',len(nodes),len(edges),len(names))
    with open(game/'Network.bin','wb') as f:
        def put(fmt,*values): f.write(struct.pack('<'+fmt,*values))
        put('4I',len(land),len(names),len(points),len(edges))
        for p,ids in land:
            put('II',len(p),len(ids))
            f.write((p*100).astype('<f4').tobytes());f.write(ids.tobytes())
        for name in names:
            b=name.encode('utf-8')
            put('I',len(b));f.write(b)
        f.write(np.asarray(points,'<f4').tobytes())
        for edge in edges:put('iiifBB',*edge)
        f.write(mapimage.tobytes())
    print('map complete')
if __name__=='__main__' and 'streets' in sys.argv: streets()
def buildings():
    import time
    blocks=collections.defaultdict(bytearray)
    total=0
    ids=set()
    boro=collections.Counter()
    for k in range(25):
        file='bld%d.csv'%k
        if not (raw/file).exists():raise FileNotFoundError(file)
        rows=iter(records(file))
        while True:
            part=list(itertools.islice(rows,12000))
            if not part:break
            keep=[]
            for row in part:
                obj=int(row['objectid'])
                if obj in ids: continue
                ids.add(obj)
                if row['the_geom'] and float(row['shape_area'] or 0)>9:keep.append(row)
            if not keep:continue
            poly,inds=shapely.get_parts(shapely.simplify(project([r["the_geom"] for r in keep]),.65,preserve_topology=False),return_index=True)
            coords,ix=shapely.get_coordinates(shapely.get_exterior_ring(poly),return_index=True)
            cent=shapely.get_coordinates(shapely.centroid(poly))
            starts=np.r_[0,np.cumsum(np.bincount(ix))]
            for i,(x,y) in enumerate(cent):
                if abs(s*x+c*y-208.099)<1050 and abs(c*x-s*y-573.891)<1200:continue
                r=keep[inds[i]]
                cell=(int(x//220),int(y//220))
                q=coords[starts[i]:starts[i+1]-1]
                if len(q)<3 or len(q)>4096:continue
                # Quantize relative to the centre of this city tile.
                xy=np.rint((q-(np.array(cell)*220+110))*10)
                tri=mapbox_earcut.triangulate_float64(xy,np.array([len(xy)],np.uint32))
                if not len(tri): continue
                h=float(r['height_roof'] or 0)*.3048
                if h<2.2:h=10. if float(r['shape_area'])>60 else 3.
                color=int(r['objectid'])%8
                data=blocks[cell]
                data.extend(struct.pack('<HHHB',len(q),len(tri),min(6200,int(h*10)),color))
                data.extend(np.clip(xy,-32767,32767).astype('<i2').tobytes())
                data.extend(tri.astype('<u2').tobytes())
                boro[r['bin'][:1]]+=1
                total+=1
        print(k,len(ids),total,flush=True)
    with open(game/'Blocks.bin','wb') as out:
        out.write(struct.pack('<ii',len(blocks),total))
        offset=8+len(blocks)*16
        for (x,y),data in blocks.items():
            out.write(struct.pack('<iiii',x,y,offset,len(data)))
            offset+=len(data)
        for data in blocks.values():out.write(data)
    print('building counts',boro,len(blocks),total)
if __name__=='__main__' and 'blocks' in sys.argv:buildings()
