"""Rebuild the driveable models from original, credited glTF files.
Run with the same numpy/Pillow environment as nyc.py. All source coordinates
are measured in metres. All game sockets and position values are centimetres.
"""
from pathlib import Path
from collections import defaultdict
import hashlib, io, json, re, struct
import numpy as np
from PIL import Image

game=Path(__file__).resolve().parents[1]
inputs=game.parent/'MergeTools'
catalog={v['type']:v for v in json.loads(Path(__file__).with_name('fleet_sources.json').read_text(encoding='utf-8'))}
out=game/'Content'/'Bay'/'Fleet'
out.mkdir(exist_ok=True)
# Asset name, raw front/rear bumper limits, outer half-width, body roof
# (without antenna, taxi light, air conditioning pods or emergency strobes).
models={
 'Town':('executive-sedan',238,-263,94,150),
 'Taxi':('premium-work-vehicles_city-taxi',233,-248,94,145),
 'Patrol':('emergency_police-suv',249,-254,99,183),
 'Grand':('premium-vehicles_luxury-suv',244,-270,99,184),
 'Crew':('premium-vehicles_luxury-crew-cab-pickup',240,-332,95,194),
 'Cargo':('premium-work-vehicles_ambulance-van',327,-330,105,289),
 'BoxTruck':('premium-work-vehicles_box-delivery-truck',334,-325,120,331),
 'Transit':('premium-buses_electric-city-bus',601,-600,127,321),
 'Medic':('emergency_ambulance',319,-331,120,314),
 'Engine':('emergency_fire-engine',484,-479,125,319),
 'Hybrid':('realistic-cars_hot-hatchback',213,-210,90,150),
 'Luxe':('premium-vehicles_flagship-luxury-saloon',259,-287,98,156),
}
spec={}
for l in (game/'Source/KestrelBay/MotorTypes.inl').read_text().splitlines():
    if 'TEXT("' in l and l.strip().startswith('{'):
        spec[l.strip()[1:].split(',')[0]]=list(map(float,l.split('"),',1)[1].split(',')[:9]))

def unpack(path):
    raw=path.read_bytes()
    magic,ver,size,nb,kind=struct.unpack_from('<5I',raw)
    assert magic==0x46546c67 and ver==2 and size==len(raw)
    desc=json.loads(raw[20:20+nb])
    assert desc['asset']['extras']['license']=='CC BY 4.0'
    blob=memoryview(raw)[28+nb:]
    def stream(i):
        a=desc['accessors'][i]
        v=desc['bufferViews'][a['bufferView']]
        n={'VEC2':2,'VEC3':3,'VEC4':4,'SCALAR':1}[a['type']]
        fmt=np.dtype({5126:'f4',5123:'u2',5125:'u4',5121:'u1'}[a['componentType']])
        start=v.get('byteOffset',0)+a.get('byteOffset',0)
        return np.ndarray((a['count'],n),dtype=fmt,buffer=blob,offset=start,strides=(v.get('byteStride',n*fmt.itemsize),fmt.itemsize))
    def texture(item):
        v=desc['bufferViews'][desc['images'][desc['textures'][item['index']]['source']]['bufferView']]
        i=v.get('byteOffset',0)
        return blob[i:i+v['byteLength']]
    def node(i,parent):
        nd=desc['nodes'][i]
        x,y,z,w=nd.get('rotation',[0,0,0,1])
        M=np.eye(4)
        M[:3,:3]=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],
            [2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-w*x)],
            [2*(x*z-y*w),2*(y*z+w*x),1-2*(x*x+y*y)]])*nd.get('scale',[1,1,1])
        M[:3,3]=nd.get('translation',[0,0,0])
        M=parent@M
        if 'mesh' in nd:
            yield nd['name'], M, desc['meshes'][nd['mesh']]['primitives']
        for child in nd.get('children',[]): yield from node(child,M)
    C=np.array([[0,0,100,0],[-100,0,0,0],[0,100,0,0],[0,0,0,1]])
    nodes=[r for root in desc['scenes'][0]['nodes'] for r in node(root,C)]
    return desc,nodes,stream,texture,hashlib.sha256(raw).hexdigest()

# Pack the original material swatches into shared, mipmapped GPU pages. Tile
# zero is neutral, so plain clearcoat and chrome never require their own draws.
tile=512
pages=[np.empty((tile*8,tile*8,3),np.uint8) for _ in range(2)]
pages[0][:]=255;pages[1][:]=[128,128,255]
tiles={}
def swatch(mat,texture):
    a=mat.get('pbrMetallicRoughness',{}).get('baseColorTexture')
    b=mat.get('normalTexture')
    if not (a or b):return 0
    data=[texture(item) if item else b'' for item in (a,b)]
    key=tuple(hashlib.sha1(x).digest() for x in data)
    if key not in tiles:
        i=tiles[key]=len(tiles)+1
        assert i<64
        for arr,raw in zip(pages,data):
            if not raw:continue
            im=Image.open(io.BytesIO(raw)).convert('RGB')
            pixels=np.asarray(im.resize((tile-8,tile-8),Image.Resampling.LANCZOS))
            y,x=divmod(i,8)
            arr[y*tile:y*tile+tile,x*tile:x*tile+tile]=np.pad(pixels,((4,4),(4,4),(0,0)),mode='wrap')
    return tiles[key]

joints={'Door_FL':1,'Door_FR':2,'Door_RL':3,'Door_RR':4,'Door_L':1,'Door_R':2,'Bonnet':5,'Boot':6,'Tailgate':6,
 'Wheel_FL':7,'Wheel_FR':8,'Wheel_RL':9,'Wheel_RR':10,'Steering_Wheel':11,'Wiper_L':12,'Wiper_R':13,
 'Rear_Door_L':6,'Rear_Door_R':18,'Roller_Door':6,'Tail_Lift':18,'Door_Left':6,'Door_Right':18,
 'Sliding_Door':4,'Engine_Hatch':6,'Door_Front_Front':2,'Door_Front_Rear':19,'Door_Middle_Front':20,'Door_Middle_Rear':21,
 'Door_Rear_Front':22,'Door_Rear_Rear':23,'Deck_Monitor':6,'Deck_Monitor_Barrel':6}
for i,name in enumerate(['1_Left','1_Right','2_Left','2_Right','Front_L','Front_R','Rear_L','Rear_R']):
    joints['Wheel_'+name]=7+i%4
def unit(n):
    return n/np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-9)

def make(family,entry):
    src,nose,tail,half,roof=entry
    desc,nodes,read,texture,digest=unpack(inputs/(src+'.glb'))
    if family in catalog and digest!=catalog[family]['sha256']:
        raise ValueError(f"{src}.glb differs from the credited source. Review pivots and update fleet_sources.json before rebaking.")
    length,width,height,base,overhang,radius,track,rest,mass=spec[family]
    anchors={joints[k]:M[:3,3] for k,M,prims in nodes if k in joints and k!='Deck_Monitor_Barrel'}
    front,rear=anchors[7][0],anchors[9][0]
    f=length*.5-overhang;r=f-base
    # Preserve circular arch crowns at both wheel centres. Affine transforms
    # only on the centre span and overhangs avoid stretching a round tire.
    ax=np.array([tail,rear-43.,rear,rear+43.,front-43.,front,front+43.,nose])
    sx=radius/anchors[7][2]
    ay=np.array([-length/2,r-43*sx,r,r+43*sx,f-43*sx,f,f+43*sx,length/2])
    assert np.all(np.diff(ay)>0)
    def warp(p):
        x,y,z=p.T
        span=np.searchsorted(ax,x).clip(1,7)
        slope=(ay[span]-ay[span-1])/(ax[span]-ax[span-1])
        scaleY=width/(2*half)
        scaleZ=(height-radius)/(roof-anchors[7][2])
        xyz=np.column_stack([ay[span]+(x-ax[span])*slope,y*scaleY,radius+(z-anchors[7][2])*scaleZ])
        return xyz,np.column_stack([slope,np.full(len(x),scaleY),np.full(len(x),scaleZ)])
    groups=defaultdict(list)
    pins=np.zeros((32,3))
    for k,a in anchors.items():pins[k]=warp(a.reshape(1,-1))[0][0]
    for i in range(4):pins[i+7]=[f if i<2 else r, track*(.5 if i%2 else -.5),radius]
    # The older sources have continuously meshed skins. Split at the belt
    # crease, A/B/C posts and shoulder lines in their unscaled coordinates.
    # Entries are A post base, B post, C post base, sill, belt, roof edge.
    seams={'Town':(94,-21,-151,29,99,140),'Patrol':(94,-18,-148,35,110,174),
           'Medic':(298,196,196,71,149,221),'Engine':(419,273,273,84,179,272),'Hybrid':(87,-20,-147,26,95,141)}
    if family in seams:
        a,b,c,low,belt,top=seams[family]
        for i in range(1,5):
            pins[i]=warp(np.array([[a if i<3 else b,(-1 if i%2 else 1)*(half-6),belt-16]]))[0][0]
    if 5 not in anchors:
        u={'Cargo':249,'BoxTruck':319,'Transit':591,'Medic':305,'Engine':422,'Town':94,'Hybrid':86,'Patrol':94}[family]
        pins[5]=warp(np.array([[u,0, {'Cargo':130,'BoxTruck':142,'Transit':109,'Medic':140,'Engine':173,'Town':92,'Hybrid':91,'Patrol':105}[family]]]))[0][0]
    if 6 not in anchors:
        pins[6]=warp(np.array([[-191 if family=='Town' else tail+38,0,99 if family=='Town' else roof-8]]))[0][0]
    wipers=[[],[]];handles=[[],[],[],[]];screens=[];lamps=[[],[],[],[]];mirrors=[[],[]];windscreen=[]
    for node,matrix,prims in nodes:
        if node in ('Stretcher','Cabin_Glow','Headlight_Glow','Brake_Glow','Indicator_L','Indicator_R') or node.startswith('Sign_Arrow'): continue
        part=joints.get(node,0)
        for pm in prims:
            mat=desc['materials'][pm['material']]
            name=mat['name'].removesuffix('_Car')
            if family=='Cargo' and (name.startswith(('Em_','Oxygen','Stretcher','Mattress','Sheet_','Cabinet_','Band_','Bottle_')) or name in ('Grab','Light')):continue
            if family=='Transit' and name in ('Glow_Sign','Halo_Amber','Halo_Red','Halo_White'):continue
            pa=pm['attributes']
            raw=read(pa['POSITION'])@matrix[:3,:3].T+matrix[:3,3]
            idx=read(pm['indices']).astype('i4').reshape(-1,3)
            normals=read(pa['NORMAL'])@np.linalg.inv(matrix[:3,:3])
            uv=read(pa['TEXCOORD_0']).copy() if 'TEXCOORD_0' in pa else np.zeros((len(raw),2))
            if 7<=part<=10:
                scale=radius/anchors[part][2]
                xyz=(raw-anchors[part])*scale+pins[part]
                n=unit(normals)
            else:
                xyz,scale=warp(raw)
                n=unit(normals/scale)
            center=raw[idx].mean(axis=1);x,y,z=center.T
            # The working rear-view assembly replaces the donor's fixed case.
            if name=='Mirror_Case' and not part:
                keep=np.abs(y)>half*.48
                idx=idx[keep];x,y,z=center[keep].T
                if not len(idx):continue
            if name in ('Glass','Bus_Glass') and not part:
                panes=xyz[idx]
                mid=panes.mean(axis=1)
                frontpane=(mid[:,0]>pins[11,0]-18.)&(mid[:,2]>pins[11,2])&(panes[:,:,1].min(axis=1)<=0.)&(panes[:,:,1].max(axis=1)>=0.)
                if frontpane.any():windscreen.append(panes[frontpane])
            side=(y>0).astype('i4');ab=np.abs(y)
            dst=np.full(len(idx),part,np.int32)
            if name in ('Screens','Screen_Glass') and not part:
                screen=xyz[np.abs(xyz[:,1])<19.]
                if len(screen):screens.append(screen)
            if name=='Wiper' and not part:
                dst[:]=12+side
            if name=='Pedal':
                dst[:]=14+(xyz[idx].mean(axis=1)[:,1]>pins[11,1]+1.).astype('i4')
            if not part and name in ('Mirror','Mirror_Case'):
                dst[ab>half*.61]=1+side[ab>half*.61]
            if family in seams and not part:
                a,b,c,low,belt,top=seams[family]
                saloon=family in ('Town','Patrol','Hybrid')
                if name in ('Wiper','Pedal','Mirror','Mirror_Case'):pass
                elif name not in ('Seat','Seat_Cream','Engine','Tyre','Pad','Caliper_Black','Dash','Rim','Under','Chassis','Spring','Axle','Damper','Exhaust','Carpet','Headliner','Headliner_Dark','Screens','Speaker','Belt','Belt_Red','Screen_Edge','Screen_Glass','Disc','Tread_Car','Tread_Sport','Brake','Steel','Seat_Insert') and not name.startswith(('Seat_','Lamp_','LED','Em_')):
                    ramp=np.clip((z-belt)/(top-belt),0.,1.)
                    edge=half*(.79-.18*ramp if saloon else .77)
                    edge-=9. if family=='Medic' else 0.
                    well=(np.minimum(abs(x-front),abs(x-rear))**2+(z-anchors[7][2])**2)<(anchors[7][2]+4)**2
                    door=(z>low)&(z<=top)&(ab>edge)&~well
                    frontdoor=door&(x>b)&(x<a-ramp*(57 if saloon else 6))
                    dst[frontdoor]=1+side[frontdoor]
                    if saloon:
                        backdoor=door&(x>c+ramp*19)&(x<=b)
                        dst[backdoor]=3+side[backdoor]
                    if name.startswith(('Paint','Gap','Chrome','Plastic','Seal','Glass','Arch','Trim','Grille','Frit')):
                        if saloon:
                            dst[(x>a)&(z>belt-12-(x-a)*.15)&(ab<half*.70)]=5
                            if family=='Town':dst[(x<-190)&(z>90)&(ab<half*.7)]=6
                            else:dst[(x<tail+18+ramp*32)&(ab<half*.79)&(z>52)]=6
                        else:
                            dst[(x>nose-(61 if family=='Engine' else 18))&(z>72)&(z<belt-5)&(ab<half*.57)]=5
            if not part and family in ('BoxTruck','Transit','Cargo') and name.startswith(('Paint','Plastic','Bus_White','Grille','Chrome','Mesh','Lamp_Black','Trim','Plate','Alu','Steel')):
                if family=='Cargo':dst[(x>244)&(ab<71)&(z>113-(x-244)*.28)]=5
                else:dst[(x>nose-14)&(z>47)&(z<(108 if family=='Transit' else 142))&(ab<half*.57)]=5
            if not part and name.startswith(('Paint','Under','Chrome','Plastic','Plate','Rubber','Bolt','Step','Chequer','Steel','Alu','Arch','Trim','Bus_White')):
                edge=(z<anchors[7][2]+13)&(z>11)&(dst==0)
                dst[edge&(x>nose-18)]=16
                dst[edge&(x<tail+19)]=17
            glass=('Glass' in name and 'Screen' not in name) or name=='Bus_Glass'
            pbr=mat.get('pbrMetallicRoughness',{})
            color=np.array(pbr.get('baseColorFactor',[1,1,1,1])[:3])
            rough=pbr.get('roughnessFactor',.5)
            tileId=swatch(mat,texture) if 'TEXCOORD_0' in pa and not glass else 0
            rgb=np.clip(np.power(color,.76)*255,1,255).astype('u1')
            tag=48 if pbr.get('metallicFactor',0)>.62 else 92 if rough<.39 else 64 if rough<.68 else 80
            if name.startswith(('Tyre','Rubber','Sidewall','Tread_')):tag=70
            if name.startswith(('Paint_','Box_','Bus_White')):tag=32
            if family in ('Town','Grand','Crew','Cargo','Luxe','Hybrid') and name.startswith(('Paint_','Handle_Cup')) and name not in ('Paint_Silver_Pearl','Paint_Black'):
                tag=33
            if family=='Transit' and name=='Bus_Lime':rgb=[9,71,184];tag=32
            if family=='Transit' and name=='Bus_Orange':rgb=[240,134,5];tag=32
            if family=='Transit' and name=='Bus_Yellow':rgb=[14,112,199];tag=32
            if name in ('Taxi_Glow','Glow_Amber','Light','Sign_Face'):tag=105
            if name=='Em_Red':tag=119;rgb=[241,3,1]
            if name=='Em_Blue':tag=120;rgb=[3,27,249]
            if name in ('LED_Red','Lamp_Red','Lens_Red','Glow_Stop'):tag=19;rgb=[241,4,2]
            if name in ('Projector','LED','Glow_Head'):tag=10;rgb=[170,207,247]
            if name in ('Lamp_Amber',):tag=113;rgb=[247,80,2]
            if name=='Cabin_Lamp':tag=127
            tags=np.full(len(idx),tag,np.int32)
            if tag in (19,10,113):
                tags+=side
                if tag==10:tags[x<0]=118
            # The separated lamp circuits, glass, leaves and wheels can each
            # be damaged or actuated without rebuilding the complete body.
            for code in np.unique(dst*256+tags):
                key=int(code//256); mark=int(code%256)
                faces=idx[dst*256+tags==code]
                if abs(np.linalg.det(matrix[:3,:3]))<1.e-6:continue
                if np.linalg.det(matrix[:3,:3])>0:faces=faces[:,::-1]
                used,remap=np.unique(faces,return_inverse=True)
                q=xyz[used]
                if key in (12,13):wipers[key-12].append(q)
                if 1<=key<=4 and name=='Handle_Cup':handles[key-1].append(q)
                if name=='Mirror' and key in (1,2):mirrors[key-1].append(q)
                if mark in (10,11,19,20):lamps[mark-(10 if mark<19 else 17)].append(q)
                if key in (14,15):pins[key]=q.mean(axis=0)
                if name=='Screens':mark=80;rgb=[3,4,6];tileId=0
                kind=key+int(glass)*32
                # Distant versions preserve separate windows, lamps and tire
                # silhouettes. Creases are split before normal quantization.
                groups[kind].append((q,n[used],uv[used],rgb,mark,tileId,rough,remap.reshape(-1,3)))
    for i,parts in enumerate(wipers):
        if parts and 12+i not in anchors:
            q=np.vstack(parts)
            pins[12+i]=q[np.argmin(q[:,2]-.05*q[:,1])]
    for i,parts in enumerate(handles):
        pins[24+i]=np.vstack(parts).mean(axis=0) if parts else pins[i+1]+[-76.,0,16.]
    for i,parts in enumerate(mirrors):
        if parts:pins[28+i]=np.vstack(parts).mean(axis=0)
    if screens:
        q=np.vstack(screens)
        pins[30]=[q[:,0].min()-1.4,0.,(q[:,2].max()+q[:,2].min())*.5]
    # A point at the centre of the cushion, aligned to the actual column.
    pins[31]=pins[11]-[{'Crew':39,'BoxTruck':40,'Transit':46,'Medic':40,'Engine':40}.get(family,39),0,{'Transit':42,'BoxTruck':29,'Medic':29,'Engine':32,'Crew':28}.get(family,33)]
    if family in ('BoxTruck','Medic','Engine','Cargo'):pins[31,2]+=8.
    # Socket zero sits on the inner windshield. Slice actual triangles at
    # the centreline, then follow the glass rake to the mirror mounting pad.
    tris=np.concatenate(windscreen)
    a=tris.reshape(-1,3);b=np.roll(tris,-1,axis=1).reshape(-1,3)
    cross=(a[:,1]*b[:,1]<=0.)&(np.abs(b[:,1]-a[:,1])>1.e-5)
    a=a[cross];b=b[cross]
    section=a-(b-a)*(a[:,1:2]/(b[:,1:2]-a[:,1:2]))
    section=section[np.argsort(section[:,2])]
    z=min(section[-1,2]-8.,pins[31,2]+90.)
    pins[0]=[np.interp(z,section[:,2],section[:,0])-.7,0.,z]
    assert pins[0,0]>pins[31,0] and pins[0,2]>pins[31,2]+57.,(family,pins[0])
    # Keep each face on the source's smoothing island. A folded UV needs its
    # own tangent. Ignore degenerate imported triangles and isolated vertices.
    dtype=np.dtype([('p','<i2',(3,)),('n','i1',(3,)),('color','u1',(4,)),('tex','u1'),('uv','<f2',(2,)),('t','i1',(4,)),('rough','u1'),('pad','u1')])
    assert dtype.itemsize==24
    sections=[]
    distant=defaultdict(list)
    def bake(groupID,items,far=False):
        chunks=[];tri=[];offset=0
        for pos,norm,texcoord,color,tag,textureID,roughness,index in items:
            if len(index)==0: continue
            if far:
                cell=3.25 if length<620 else 4.2
                if tag in (19,20,10,11,113,114,119,120,118,105):cell=1.8
                _,first,inv=np.unique(np.rint(pos/cell).astype('i2'),axis=0,return_index=True,return_inverse=True)
                pos,norm,texcoord=pos[first],norm[first],texcoord[first]
                index=inv.ravel()[index]
            e1=pos[index[:,1]]-pos[index[:,0]];e2=pos[index[:,2]]-pos[index[:,0]]
            area=np.cross(e1,e2)
            keep=(area**2).sum(axis=1)>1.e-9
            if not keep.any():continue
            index=index[keep];e1=e1[keep];e2=e2[keep]
            u1=texcoord[index[:,1]]-texcoord[index[:,0]];u2=texcoord[index[:,2]]-texcoord[index[:,0]]
            det=u1[:,0]*u2[:,1]-u2[:,0]*u1[:,1]
            sign=np.where(det>0,1.,-1.)
            tangent=unit((e1*u2[:,1,None]-e2*u1[:,1,None])*sign[:,None])
            tan=np.zeros_like(pos);hand=np.zeros(len(pos))
            for col in range(3):
                np.add.at(tan,index[:,col],tangent)
                np.add.at(hand,index[:,col],sign)
            tan-=norm*(norm*tan).sum(axis=1)[:,None]
            null=np.linalg.norm(tan,axis=1)<.001
            tan[null]=np.cross(norm[null],np.where(abs(norm[null,2,None])<.9,np.array([0,0,1]),np.array([1,0,0])))
            used,faces=np.unique(index,return_inverse=True)
            rec=np.zeros(len(used),dtype=dtype)
            assert np.max(abs(pos))<819
            rec['p']=np.rint(pos[used]*40);rec['n']=np.rint(norm[used]*127)
            rec['color'][:,:3]=color;rec['color'][:,3]=tag
            rec['uv']=texcoord[used];rec['tex']=textureID
            rec['t'][:,:3]=np.rint(unit(tan[used])*127);rec['t'][:,3]=np.sign(hand[used])
            rec['rough']=np.clip(roughness*255,0,255)
            assert np.isfinite(rec['uv']).all()
            chunks.append(rec);tri.append(faces.ravel()+offset);offset+=len(rec)
        if chunks:
            sections.append((groupID,np.concatenate(chunks),np.concatenate(tri).astype('<u4')))
    for k,items in groups.items():
        bake(k,items)
        for item in items:
            if k in (11,12,13,14,15) or (len(item[0])<66 and item[4] not in (10,11,19,20,105,113,114)):continue
            distant[64+(k//32)*32].append(item)
    for k,items in distant.items():bake(k,items,True)
    if family=='Transit' and 1 not in groups:assert 2 in groups
    else:assert 1 in groups and 2 in groups
    for key in [7,8,9,10,11]:assert key in groups
    # Add light locations after the 32 animation sockets.
    lights=[]
    for i,parts in enumerate(lamps):
        p=np.vstack(parts) if parts else np.empty((0,3))
        p=p[(abs(p[:,0])>length*.35)&(abs(p[:,1])>width*.15)]
        if len(p):at=np.median(p,axis=0)
        else:at=np.array([0,width*(.34 if i%2 else -.34),height*(.39 if i<2 else .47)])
        at[0]=(length*.5+6)*(1 if i<2 else -1)
        lights.append(at)
    with (out/(family+'.bin')).open('wb') as fp:
        fp.write(struct.pack('<4sII',b'MTR3',len(sections),36))
        fp.write(np.vstack([pins,lights]).astype('<f4').tobytes())
        for k,vs,indices in sections:
            fp.write(struct.pack('<III',k,len(vs),len(indices)));fp.write(vs.tobytes());fp.write(indices.tobytes())
    count=sum(len(t)//3 for k,v,t in sections if k<64)
    lod=sum(len(t)//3 for k,v,t in sections if k>=64)
    print(family,count,lod,'seat',np.rint(pins[31]).astype(int),'screen',np.rint(pins[30]).astype(int),'missing',sorted(set(range(1,16))-set(groups)),flush=True)
    return dict(type=family,file=src+'.glb',hash=digest,credit=desc['asset']['copyright'],triangles=count,distant=lod,points=pins.round(3).tolist())

if __name__=='__main__':
    details=[make(k,v) for k,v in models.items()]
    for i,name in enumerate(('FleetColor','FleetNormal')):
        Image.fromarray(pages[i]).save(inputs/(name+'.png'))
    (inputs/'FleetInventory.json').write_text(json.dumps(details,indent=1))
    print(len(tiles),'embedded UV swatches')
