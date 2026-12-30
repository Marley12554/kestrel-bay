"""Generate the native UE building material from the Midtown scan set."""
import unreal as u
import os

ed=u.MaterialEditingLibrary
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
def scan(name,folder="../preview/architecture"):
    data=("_nor_gl" in name or "_rough" in name or "_ao" in name)
    path="/Game/Midtown/"+name
    if not lib.does_asset_exist(path):
        job=u.AssetImportTask()
        job.set_editor_property("filename",os.path.abspath(os.path.join(u.Paths.project_dir(),folder,name+".jpg")))
        job.set_editor_property("destination_path","/Game/Midtown")
        job.set_editor_property("automated",True)
        job.set_editor_property("save",True)
        tools.import_asset_tasks([job])
    tex=lib.load_asset(path)
    if data and tex:
        tex.set_editor_property("compression_settings",u.TextureCompressionSettings.TC_DEFAULT)
        tex.set_editor_property("srgb",False)
        lib.save_loaded_asset(tex,False)
    return tex

for surface in ["red_brick_03","concrete_pavement_02"]:
    for layer in ["diff","rough","nor_gl"]:
        if not scan(surface+"_"+layer,"Tools/Scans"): raise RuntimeError(surface+" missing")
scan("marble_tiles_Diffuse")
scan("large_sandstone_blocks_nor_gl")
for layer,orig in [("Asphalt","Diffuse"),("Asphalt_nor_gl","nor_gl"),("Asphalt_rough","Rough"),("Asphalt_ao","AO")]:
    import shutil
    dst=os.path.join(u.Paths.project_dir(),"../MergeTools",layer+".jpg")
    if not lib.does_asset_exist("/Game/Midtown/"+layer):
        os.makedirs(os.path.dirname(dst),exist_ok=True)
        shutil.copyfile(os.path.join(u.Paths.project_dir(),"../preview/night",orig+".jpg"),dst)
    scan(layer,"../MergeTools")
brick=scan("brick_wall_005_Diffuse")
stone=scan("large_sandstone_blocks_Diffuse")
if not brick or not stone: raise RuntimeError("Facade scans missing")
path="/Game/Materials/M_Midtown"
mat=lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset("M_Midtown","/Game/Materials",u.Material,u.MaterialFactoryNew())
ed.delete_all_material_expressions(mat)
mat.set_editor_property("two_sided",True)
mat.set_editor_property("shading_model",u.MaterialShadingModel.MSM_CLEAR_COAT)
def node(klass,x,y,**opts):
    n=ed.create_material_expression(mat,klass,x,y)
    for k,v in opts.items():n.set_editor_property(k,v)
    return n
def connect(a,b,pin):
    if not ed.connect_material_expressions(a,"",b,pin):raise RuntimeError(pin)
def output(n,prop):
    if not ed.connect_material_property(n,"",prop):raise RuntimeError(str(prop))
color=node(u.MaterialExpressionVertexColor,-1200,0)
world=node(u.MaterialExpressionWorldPosition,-1200,180)
night=node(u.MaterialExpressionScalarParameter,-1200,360,parameter_name="Night",default_value=1.)
a=node(u.MaterialExpressionTextureObject,-1200,510,texture=brick)
b=node(u.MaterialExpressionTextureObject,-1200,790,texture=stone)
headlights=node(u.MaterialExpressionScalarParameter,-1200,1030,parameter_name="Headlights",default_value=1.)
brakes=node(u.MaterialExpressionScalarParameter,-1200,1150,parameter_name="Braking",default_value=0.)
brick2=node(u.MaterialExpressionTextureObject,-1200,1350,texture=scan("red_brick_03_diff","Tools/Scans"))
marble=node(u.MaterialExpressionTextureObject,-1200,1580,texture=scan("marble_tiles_Diffuse"))
brickrough=node(u.MaterialExpressionTextureObject,-1200,1780,texture=scan("red_brick_03_rough","Tools/Scans"),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
inputs=[]
for name in ("Tint","PositionCm","Night","BrickTex","StoneTex","Beams","Brake","BrickTwo","Marble","BrickRough"):
    v=u.CustomInput()
    v.set_editor_property("input_name",name)
    inputs.append(v)
# Vertex alpha identifies facade, inset glass, light, paint and solid surfaces.
code="""
float kind=Parameters.VertexColor.a;
float3 p=PositionCm*.01;
float3 n=normalize(Parameters.TangentToWorld[2].xyz);
float3 base=Tint;
float shine=0;
float rough=.63;
if(kind<.022){base=Tint;shine=2.25;}
else if(kind<.06){base=lerp(float3(.047,.083,.092),Tint,Beams);shine=Beams*14.;rough=.09;}
else if(kind<.09){base=Tint;shine=Beams*1.7+Brake*4.;rough=.12;}
else if(kind<.18){
    // Metallic flake glints are filtered at a distance by the pixel footprint.
    float grain=frac(sin(dot(floor(p*650.),float3(77.7,34.9,151.13)))*1547.08);
    float subpixel=1.-smoothstep(.001,.009,length(fwidth(p)));
    base*=1.+.35*subpixel*step(.84,grain);
    rough=.22-.064*subpixel*grain;
}
else if(kind>.9&&kind<.97){rough=.29;}
else if(kind<.32){
    float3 eye=Parameters.CameraVector;
    float u=(abs(n.x)>.6?p.y:p.x)+.56*(abs(n.x)>.6?eye.y:eye.x);
    float2 cell=floor(float2(u/3.04+.5,p.z/3.3));
    float seed=frac(sin(dot(cell,float2(12.15,67.2)))*1605.7);
    float g=(p.z<4.4||seed>.34)?1.:.08;
    float shade=.63+.37*smoothstep(.15,.4,frac(p.z/3.3+.14+eye.z*.2));
    float3 bulb=lerp(float3(.97,.55,.28),float3(.51,.74,.95),step(.81,seed));
    rough=.11;
    base=lerp(float3(.027,.069,.104),bulb,g*Night*shade);
    shine=.49*g*Night;
}
else if(kind>.68&&kind<.76){
    base=Texture2DSample(Marble,MarbleSampler,p.xy*.37).rgb;
    rough=.18;
}
else if(kind>.77&&kind<.90){
    float2 wall=float2(abs(n.x)>.6?p.y:p.x,p.z);
    base=Tint*(.39+Texture2DSample(StoneTex,StoneTexSampler,wall*float2(.5,-.53)).rgb);
}
else if(kind<.65 && abs(n.z)<.6){
    float2 tangent=normalize(float2(n.y,-n.x));
    float2 wall=float2(dot(p.xy,tangent),p.z);
    bool tower=Tint.b>Tint.r+.04;
    bool brick=Tint.r>Tint.b+.024;
    float2 uv=(wall-float2(0,.52))/float2(2.66,3.55);
    float2 cell=floor(uv);
    float2 q=frac(uv);
    float2 edge=min(q,1.-q);
    float2 span=tower?float2(.014,.077):float2(.155,.131);
    float seed=frac(sin(dot(cell+floor(dot(p,n)),float2(14.37,84.12)))*17431.2);
    float3 wallTex=brick?Texture2DSample(BrickTex,BrickTexSampler,wall*float2(.43,-.43)).rgb:
                         Texture2DSample(StoneTex,StoneTexSampler,wall*float2(.27,-.27)).rgb;
    if(brick){
        float2 tile=wall*float2(.43,-.43);
        float3 worn=Texture2DSample(BrickTwo,BrickTwoSampler,tile).rgb;
        wallTex=lerp(wallTex,worn,step(.4,frac(abs(dot(p,n))*.179)));
        rough=.25+.58*Texture2DSample(BrickRough,BrickRoughSampler,tile).r;
    }
    base=tower?float3(.05,.106,.129):wallTex*(.5+Tint);
    if(all(edge>span)){
        float bars=(abs(q.x-.5)>.012 && (tower||abs(q.y-.66)>.012))?1.:.085;
        float3 room=lerp(float3(1.,.56,.26),float3(.44,.69,1.),step(.71,seed));
        float3 eye=Parameters.CameraVector;
        float2 ray=float2(dot(eye.xy,tangent),eye.z)/max(.18,abs(dot(eye,n)));
        float2 rear=q-.36*ray;
        float back=all(rear>.025)&&all(rear<.975)?1.:.42;
        float furniture=(rear.y<.36 && rear.x>.18 && rear.x<.73)?.12:1.;
        float blinds=q.y>.74&&seed>.67?.17:.85;
        float glow=Night*step(.55,seed)*bars*back*furniture*blinds;
        base=lerp(float3(.035,.09,.135)*bars,room,glow);
        rough=.085;
        shine=glow*.92;
    }
}
return float4(base,shine>0.?1.+shine:rough);
"""
custom=node(u.MaterialExpressionCustom,-810,0,inputs=inputs,code=code,output_type=u.CustomMaterialOutputType.CMOT_FLOAT4)
for src,pin in zip([color,world,night,a,b,headlights,brakes,brick2,marble,brickrough],["Tint","PositionCm","Night","BrickTex","StoneTex","Beams","Brake","BrickTwo","Marble","BrickRough"]):connect(src,custom,pin)
rgb=node(u.MaterialExpressionComponentMask,-490,-210,r=True,g=True,b=True,a=False)
alpha=node(u.MaterialExpressionComponentMask,-490,-40,r=False,g=False,b=False,a=True)
connect(custom,rgb,"");connect(custom,alpha,"")
sub=node(u.MaterialExpressionSubtract,-300,180,const_b=1.)
connect(alpha,sub,"A")
positive=node(u.MaterialExpressionMax,-115,200,const_b=0.)
connect(sub,positive,"A")
emit=node(u.MaterialExpressionMultiply,80,40)
connect(positive,emit,"A");connect(rgb,emit,"B")
# Keep a little skylight on the shaded side of the street at both times of day.
sunfill=node(u.MaterialExpressionConstant3Vector,-390,510,constant=u.LinearColor(.094,.113,.16,1.))
moonfill=node(u.MaterialExpressionConstant3Vector,-390,660,constant=u.LinearColor(.057,.082,.14,1.))
fill=node(u.MaterialExpressionLinearInterpolate,-140,510)
connect(sunfill,fill,"A");connect(moonfill,fill,"B");connect(night,fill,"Alpha")
bounce=node(u.MaterialExpressionMultiply,225,395)
connect(fill,bounce,"A");connect(rgb,bounce,"B")
total=node(u.MaterialExpressionAdd,460,140)
connect(emit,total,"A");connect(bounce,total,"B")
output(rgb,u.MaterialProperty.MP_BASE_COLOR)
inp=u.CustomInput()
inp.set_editor_property("input_name","Finish")
gloss=node(u.MaterialExpressionCustom,90,-260,inputs=[inp],code="return Finish>1.?.11:Finish;",output_type=u.CustomMaterialOutputType.CMOT_FLOAT1)
connect(alpha,gloss,"Finish")
output(gloss,u.MaterialProperty.MP_ROUGHNESS)
# Sky and skyline reflection on recessed panes that fall outside the SSR trace.
sky=lib.load_asset("/Game/Midtown/MidtownDay")
if not sky: raise RuntimeError("Import the day cubemap before generating facade materials")
city=node(u.MaterialExpressionTextureObject,0,1030,texture=sky,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
glassinputs=[]
for name in ("DayCity","Night","Rough"):
    v=u.CustomInput()
    v.set_editor_property("input_name",name)
    glassinputs.append(v)
cityshader="""
float k=Parameters.VertexColor.a;
if(Night>.5 || k<.18 || k>.65 || Rough>.155)return float3(0,0,0);
float3 n=normalize(Parameters.TangentToWorld[2].xyz);
float3 view=Parameters.CameraVector;
float3 ray=reflect(-view,n);
float3 city=TextureCubeSampleLevel(DayCity,DayCitySampler,ray,1.0).rgb;
float fresnel=.31+.42*pow(1.-saturate(abs(dot(view,n))),3.);
return (city/(1.+city))*float3(.57,.83,1.)*fresnel;
"""
glass=node(u.MaterialExpressionCustom,315,875,inputs=glassinputs,code=cityshader,output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
connect(city,glass,"DayCity");connect(night,glass,"Night");connect(gloss,glass,"Rough")
lit=node(u.MaterialExpressionAdd,702,238)
connect(total,lit,"A");connect(glass,lit,"B")
output(lit,u.MaterialProperty.MP_EMISSIVE_COLOR)
def finish_channel(formula,y,prop):
    v=u.CustomInput()
    v.set_editor_property("input_name","VertexTint")
    f=node(u.MaterialExpressionCustom,-60,y,inputs=[v],code="float k=Parameters.VertexColor.a;"+formula,output_type=u.CustomMaterialOutputType.CMOT_FLOAT1)
    connect(color,f,"VertexTint")
    output(f,prop)
finish_channel("return k>.90 && k<.97?.84:k>.09 && k<.18?.57:0.;",-610,u.MaterialProperty.MP_METALLIC)
finish_channel("return k>.09 && k<.18?.93:k>.90 && k<.97?.27:0.;",-810,u.MaterialProperty.MP_CUSTOM_DATA0)
output(node(u.MaterialExpressionConstant,20,-1000,r=.105),u.MaterialProperty.MP_CUSTOM_DATA1)
# World-aligned scanned relief on masonry, with flat window glazing.
normalpins=[]
for name in ["PositionCm","BrickNormal","StoneNormal","SurfaceFinish"]:
    pin=u.CustomInput()
    pin.set_editor_property("input_name",name)
    normalpins.append(pin)
normalshader="""
float k=Parameters.VertexColor.a;
if(!((k>.46&&k<.56)||(k>.77&&k<.9))||SurfaceFinish<.22)return float3(0,0,1);
float3 n=Parameters.TangentToWorld[2].xyz;
if(abs(n.z)>.6)return float3(0,0,1);
float3 p=PositionCm*.01;
float2 wall=float2(dot(p.xy,normalize(float2(n.y,-n.x))),-p.z);
float2 a=Texture2DSample(BrickNormal,BrickNormalSampler,wall*.43).rg;
float2 b=Texture2DSample(StoneNormal,StoneNormalSampler,wall*(k>.77?.5:.27)).rg;
float2 slope=(Parameters.VertexColor.r>Parameters.VertexColor.b+.024&&k<.6?a:b)*2.-1.;
return normalize(float3(-slope.x,slope.y,1.4));
"""
norm=node(u.MaterialExpressionCustom,-690,2150,inputs=normalpins,code=normalshader,output_type=u.CustomMaterialOutputType.CMOT_FLOAT3)
connect(world,norm,"PositionCm")
connect(gloss,norm,"SurfaceFinish")
for texture,pin,y in [("red_brick_03_nor_gl","BrickNormal",2140),("large_sandstone_blocks_nor_gl","StoneNormal",2410)]:
    t=node(u.MaterialExpressionTextureObject,-1200,y,texture=lib.load_asset("/Game/Midtown/"+texture),sampler_type=u.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    connect(t,norm,pin)
output(norm,u.MaterialProperty.MP_NORMAL)
ed.recompile_material(mat)
if not lib.save_loaded_asset(mat,False): raise RuntimeError("Material save failed")
u.log("Midtown facade material saved")
import runpy
runpy.run_path(os.path.join(u.Paths.project_content_dir(),"Python","init_unreal.py"))["build"](True)
