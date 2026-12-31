"""Build the dedicated vehicle master materials with the Unreal Python commandlet."""
import os, unreal as u

ed = u.MaterialEditingLibrary
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()

def master(name, translucent=False, unlit=False):
    global mat, row
    row = 0
    path = "/Game/Materials/" + name
    mat = lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name, "/Game/Materials", u.Material, u.MaterialFactoryNew())
    ed.delete_all_material_expressions(mat)
    mat.set_editor_property("two_sided", True)
    mat.set_editor_property("blend_mode", u.BlendMode.BLEND_TRANSLUCENT if translucent else u.BlendMode.BLEND_OPAQUE)
    mat.set_editor_property("shading_model", u.MaterialShadingModel.MSM_UNLIT if unlit else (u.MaterialShadingModel.MSM_DEFAULT_LIT if translucent else u.MaterialShadingModel.MSM_CLEAR_COAT))
    if translucent and not unlit:
        modes = u.TranslucencyLightingMode
        mode = next((getattr(modes, key) for key in dir(modes) if 'SURFACE' in key and 'PER_PIXEL' in key), modes.TLM_SURFACE)
        mat.set_editor_property("translucency_lighting_mode", mode)
        mat.set_editor_property("screen_space_reflections", True)

def save():
    ed.layout_material_expressions(mat)
    ed.recompile_material(mat)
    if not lib.save_loaded_asset(mat, False):
        raise RuntimeError(mat.get_name())
    u.log("Fleet material saved " + mat.get_name())

def node(kind, **kwargs):
    global row
    row += 1
    result = ed.create_material_expression(mat, kind, -1000, row*180)
    for key,val in kwargs.items():
        result.set_editor_property(key, val)
    return result

def connect(a,b,pin,out=''):
    if not ed.connect_material_expressions(a,out,b,pin):
        raise ValueError(pin)

def prop(a,pin,out=''):
    if not ed.connect_material_property(a,out,getattr(u.MaterialProperty, 'MP_'+pin)):
        raise ValueError(pin)

def scalar(name,default=0.):
    return node(u.MaterialExpressionScalarParameter, parameter_name=name, default_value=default)

def local_pos():
    space = u.MaterialPositionTransformSource
    def mode(key):
        return next(getattr(space,x) for x in dir(space) if x.split('_')[-1]==key and 'PERIODIC' not in x and 'TRANSLATED' not in x)
    n=node(u.MaterialExpressionTransformPosition, transform_source_type=mode('WORLD'),transform_type=mode('LOCAL'))
    connect(node(u.MaterialExpressionWorldPosition),n,'')
    return n

def expr(code, vec=False, **kwargs):
    pins=[]
    for k in kwargs:
        arg=u.CustomInput()
        arg.set_editor_property("input_name",k)
        pins.append(arg)
    n=node(u.MaterialExpressionCustom, inputs=pins, code=code,
           output_type=u.CustomMaterialOutputType.CMOT_FLOAT3 if vec else u.CustomMaterialOutputType.CMOT_FLOAT1)
    for k,v in kwargs.items():
        connect(v,n,k)
    return n

def atlas(name,normal):
    path='/Game/Midtown/'+name
    if not lib.does_asset_exist(path):
        task=u.AssetImportTask()
        task.set_editor_property("filename",os.path.abspath(os.path.join(u.Paths.project_dir(),'../MergeTools/',name+'.png')))
        task.set_editor_property("destination_path",'/Game/Midtown')
        task.set_editor_property("automated",True)
        task.set_editor_property("save",True)
        tools.import_asset_tasks([task])
    asset=lib.load_asset(path)
    if not asset: raise RuntimeError(name)
    asset.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_NORMALMAP if normal else u.TextureCompressionSettings.TC_DEFAULT)
    asset.set_editor_property('srgb',not normal)
    asset.set_editor_property('never_stream',False)
    lib.save_loaded_asset(asset,False)
    return asset

colors=atlas("FleetColor",False)
normals=atlas("FleetNormal",True)
master("M_Fleet")
uv=node(u.MaterialExpressionTextureCoordinate,coordinate_index=0)
slot=node(u.MaterialExpressionTextureCoordinate,coordinate_index=1)
def page(asset,normal):
    image=node(u.MaterialExpressionTextureObject,texture=asset,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else u.MaterialSamplerType.SAMPLERTYPE_COLOR)
    return expr("""
float id=clamp(floor(Tile.x+.5),0.,63.);
float2 xy=(float2(fmod(id,8.),floor(id/8.))*512.+4.+frac(MapUV)*504.)/4096.;
return Texture2DSampleGrad(Page,PageSampler,xy,ddx(MapUV)*.123,ddy(MapUV)*.123).rgb;
""",True,Tile=slot,MapUV=uv,Page=image)
albedo=page(colors,False)
detailnormal=page(normals,True)
tint=node(u.MaterialExpressionVertexColor)
pos=local_pos()
wet=scalar("Wet",1.)
dirt=scalar("Grime")
night=scalar("Night",1.)
# The vertex alpha stores a discrete substrate or lamp circuit. Values never
# interpolate across a material boundary. Each car has an independent instance.
tag='float k=floor(Parameters.VertexColor.a*255.+.5);\n'
tex=expr("""
float3 q=abs(Parameters.TangentToWorld[2].xyz);
float2 uv=q.z>.69?P.xy:(q.x>q.y?P.yz:P.xz);
float d=length(fwidth(uv));
float2 g=uv*1.3;
float2 id=floor(g);
float2 off=frac(sin(float2(dot(id,float2(73.1,25.2)),dot(id,float2(14.,82.))))*2873.4)-.5;
float2 delta=frac(g)-.5-off*.65;
float raindrop=saturate(1.-dot(delta,delta)*55.)*Wetness*(1.-smoothstep(.12,1.2,d));
float grain=frac(sin(dot(floor(uv*10.),float2(78.1,10.4)))*4153.);
float flakes=(1.-smoothstep(.05,.68,d))*grain;
float dust=saturate((33.-P.z)/78.)*Dirt*(.8+.2*sin(uv.x*.86+sin(uv.y*.25)*6.));
return float3(flakes,raindrop,dust);
""",True,P=pos,Wetness=wet,Dirt=dirt)
prop(expr(tag+"""
float3 base=V;
if(k==32){
    float fres=1.-saturate(abs(dot(Parameters.CameraVector,Parameters.TangentToWorld[2].xyz)));
    base+=float3(.008,.016,.024)*fres*fres+.2*step(.96,Detail.r);
    base=lerp(base,float3(.18,.123,.082),Detail.b);
}
if(k==64||k==70||k==80)base*=.94+.115*Detail.r;
if(k==48)base*=.93+.07*Detail.r;
return base*Surface;
""", True,V=tint,Detail=tex,Surface=albedo),"BASE_COLOR")
prop(expr(tag+"""
if(k==32)return clamp(.205-.078*Detail.x-.055*Detail.y+.42*Detail.z,.075,.78);
if(k==48)return .155+.085*Detail.x;
if(Tile.y>.002)return saturate(Tile.y+.065*Detail.x);
if(k==64)return .45+.14*Detail.x;
if(k==70)return .74;
if(k==80)return .91;
if(k==92)return .32;
return k<28||k>101&&k<142?.19:.54;
""",Detail=tex,Tile=slot),"ROUGHNESS")
for target,code in {
    "METALLIC":"k==48?.94:(k==32?.38:(k==92?.56:0.))",
    "CUSTOM_DATA0":"k==32?1.:(k==64?.14:0.)",
    "CUSTOM_DATA1":"k==32?.083:.25",
    "AMBIENT_OCCLUSION":"k==80?.66:(k==70?.81:1.)"
}.items():
    prop(expr(tag+"return "+code+"+V.r*0.;",V=tint),target)
prop(expr(tag+"""
float2 bump=(float2(D.x,D.x*.613)-.35)*.048;
if(k==32)bump=bump*.36+D.y*float2(.09,-.16);
else if(k!=64&&k!=70&&k!=80)bump=0.;
float2 embossed=Tile.x>.5?(Surface.xy*2.-1.):0.;
return normalize(float3(bump+embossed,1.));
""",True,D=tex,Surface=detailnormal,Tile=slot),"NORMAL")
prop(expr(tag+"""
float strength=.015+.045*Dark;
if(k==0)strength=1.45;
if(k==10||k==11)strength=Beam*(k==10?HL:HR)*11.;
if(k==19||k==20)strength=(Beam*.75+Stop*5.)*(k==19?TL:TR);
if(k==105)strength=.58+.72*Dark;
if(k==113)strength=LeftLamp*4.;
if(k==114)strength=RightLamp*4.;
if(k==118)strength=Back*4.;
if(k==119)strength=RedBeacon*7.;
if(k==120)strength=BlueBeacon*7.;
if(k==121)strength=Stop*4.;
if(k==127)strength=Cabin*2.;
return V*strength;
""",True,V=tint,Dark=night,Beam=scalar('Headlights'),Stop=scalar('Braking'),HL=scalar("HL",1.),HR=scalar("HR",1.),
TL=scalar('TL',1.),TR=scalar('TR',1.),LeftLamp=scalar("Left"),RightLamp=scalar("Right"),Back=scalar('Reverse'),
RedBeacon=scalar('Red'),BlueBeacon=scalar('Blue'),Cabin=scalar('Cabin')),"EMISSIVE_COLOR")
save()

master('M_FleetGlass',True)
glass=local_pos()
inside=scalar("CabinView")
sky=node(u.MaterialExpressionTextureObject,texture=lib.load_asset('/Game/Midtown/MidtownDay'),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
prop(node(u.MaterialExpressionConstant3Vector,constant=u.LinearColor(.012,.042,.062,1)),'BASE_COLOR')
prop(node(u.MaterialExpressionConstant,r=.065),'ROUGHNESS')
drops=expr("""
float2 t=(P.xz+P.yz*.645)*.88;
float2 id=floor(t);
float2 rnd=frac(sin(float2(dot(id,float2(29.,91.)),dot(id,float2(73.,45.))))*986.);
float2 dr=frac(t)-.19-rnd*.62;
return saturate(1.-dot(dr,dr)*68.)*W*(1.-smoothstep(.25,1.,length(fwidth(t))));
""",P=glass,W=scalar('Wet',1.))
prop(expr("""
float3 n=normalize(Parameters.TangentToWorld[2].xyz);
float f=1.-saturate(abs(dot(Parameters.CameraVector,n)));
float outer=.29+.46*f*f+.068*Dark;
return saturate(lerp(outer,.078+.18*f*f,Driver)+D*lerp(.34,.16,Driver));
""",D=drops,Driver=inside,Dark=scalar("Night",1.)),'OPACITY')
prop(expr("""
float3 n=normalize(Parameters.TangentToWorld[2].xyz);
float3 r=reflect(-Parameters.CameraVector,n);
float fres=pow(1.-saturate(abs(dot(Parameters.CameraVector,n))),3.);
float3 env=TextureCubeSampleLevel(Sky,SkySampler,r,.5).rgb;
return (.36+.84*fres)*env/(1.+env)*lerp(float3(.66,.86,1.),float3(.08,.16,.24),Dark)*(1.-Driver*.83)+D*.15;
""",True,Sky=sky,Driver=inside,Dark=scalar("Night",1.),D=drops),'EMISSIVE_COLOR')
save()
master("M_FleetMist",True,True)
v=node(u.MaterialExpressionVertexColor)
prop(v,'EMISSIVE_COLOR')
prop(v,'OPACITY','A')
save()
master("M_FleetMirror",False,True)
sample=node(u.MaterialExpressionTextureSampleParameter2D,parameter_name="RoadBehind",texture=lib.load_asset("/Game/Midtown/Asphalt"))
prop(sample,'EMISSIVE_COLOR')
save()
