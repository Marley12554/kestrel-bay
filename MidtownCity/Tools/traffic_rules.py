"""Join the archived NYC street centerlines and current MTA stops to Network.bin.
The order of traffic attributes must agree with the half-metre intersection weld
and 80 m splits in nyc.py. Refuse mismatches before replacing a working atlas.
"""
from pathlib import Path
import math, struct
from collections import defaultdict,Counter
import numpy as np
import shapely
from nyc import records,project,transform

folder=Path(__file__).resolve().parents[1]/'Content'/'Bay'
pts={}
links=[]
info=bytearray()
def node(p):
    return pts.setdefault((round(p[0]*2),round(p[1]*2)),len(pts))

def number(val,default):
    try:return max(0,min(255,int(float(val))))
    except ValueError:return default

for r in records("roads2.csv"):
    direction=r['trafdir']
    if direction not in ('FT','TF','TW'):continue
    attrs=bytes((number(r['posted_speed'],25),number(r['number_travel_lanes'],0),
                 number(r['number_park_lanes'],0),number(r['boroughcode'],0)))
    for trail in project(r['the_geom']).geoms:
        path=np.asarray(trail.simplify(.9).coords)
        last=None
        for a,b in zip(path,path[1:]):
            length=math.hypot(*(a-b))
            if length<.3:continue
            count=max(1,math.ceil(length/80.))
            if last is None:last=node(a)
            for j in range(1,count+1):
                end=node(a+(b-a)*(j/count))
                if end==last:continue
                links.append((end,last) if direction=='TF' else (last,end))
                info.extend(attrs)
                last=end

with (folder/'Network.bin').open('rb') as fp:
    islands,words,n,m=struct.unpack('<4i',fp.read(16))
    assert n==len(pts) and m==len(links),(n,len(pts),m,len(links))
    for _ in range(islands):
        a,b=struct.unpack('<ii',fp.read(8))
        fp.seek(a*8+b*4,1)
    for _ in range(words):fp.seek(struct.unpack('<I',fp.read(4))[0],1)
    pos=np.fromfile(fp,'<f4',n*2).reshape(n,2)
    edges=np.fromfile(fp,np.dtype([('line','<i4',(2,)),('name','<i4'),('radius','<f4'),('two','u1'),('kind','u1')]),m)
    assert np.array_equal(edges['line'],links),'Rebake streets and rules from the same snapshot'
lines=pos[edges['line']]
tree=shapely.STRtree(shapely.linestrings(lines))
source={}
for r in records('transit-base.csv'):
    if r['in_effect'].lower()!='true' or r['revenue_stop']!='1':continue
    source[(r['route_short_name'],r['stop_id'])]=r
active=list(source.values())
xy=transform(np.asarray([[float(r['longitude']),float(r['latitude'])] for r in active]))*100.
nearest=tree.query(shapely.points(xy),predicate='dwithin',distance=2600.)
choices=defaultdict(list)
for p,l in nearest.T:choices[int(p)].append(int(l))
direction={'N':(.873,-.488),'S':(-.873,.488),'E':(.488,.873),'W':(-.488,-.873)}
stops=set()
for i,point in enumerate(xy):
    record=active[i]
    options=[]
    heading=direction.get(record['direction'],(0.,0.))
    for link in choices[i]:
        a,b=lines[link]
        dx,dy=b-a
        length=math.hypot(dx,dy)
        if length<900.:continue
        dot=(dx*heading[0]+dy*heading[1])/length
        side=(dx*(point[1]-a[1])-dy*(point[0]-a[0]))/length
        along=max(0.,min(length,((point[0]-a[0])*dx+(point[1]-a[1])*dy)/length))
        error=math.hypot(*(a+(b-a)*(along/length)-point))
        sign=-1 if edges[link]['two'] and side<0 else 1
        loss=error+max(0.,-dot*sign)*480.+(400. if side*sign<-100. else 0.)
        options.append((loss,(link+1)*sign,along if sign>0 else length-along))
    if options:
        _,link,d=min(options)
        stops.add((link,round(d),record['route_short_name'][:11]))
with (folder/'Traffic.bin').open('wb') as fp:
    fp.write(struct.pack('<4sii',b'TRF1',m,len(stops)))
    fp.write(info)
    for link,dist,name in sorted(stops):
        fp.write(struct.pack('<if12s',link,dist,name.encode('ascii','ignore')))
print('Road attributes',m,'route-stop pairs',len(stops),'routes',len(Counter(x[2] for x in stops)))
