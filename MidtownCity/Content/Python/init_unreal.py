"""Generate the Kestrel Bay surface graph. Use -BayRebuildNoise to rebuild explicitly."""
import unreal as ue

path = "/Game/Materials/M_BayWet"
edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary

# Two oblique projections keep variation visible on streets and vertical walls.
# Smooth value noise uses integer lattice hashes, stable even across city cells.
shader = """
struct FBaySurface
{
    // Return height and its two analytical derivatives in lattice coordinates.
    float3 sampleField(float2 p)
    {
        float2 f = frac(p);
        float2 df = 6.0*f*(1.0-f);
        f = f*f*(3.0-2.0*f);
        uint2 cell = asuint(int2(floor(p)));
        uint4 h = (cell.x + uint4(0,1,0,1))*0x8da6b343u
                + (cell.y + uint4(0,0,1,1))*0xd8163841u;
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        h *= 0x846ca68bu;
        h ^= h >> 16;
        float4 v = float4(h >> 8) * (2.0 / 16777216.0) - 1.0;
        float2 rows = lerp(v.xz,v.yw,f.x);
        return float3(lerp(rows.x,rows.y,f.y),
                      df.x*lerp(v.y-v.x,v.w-v.z,f.y),df.y*(rows.y-rows.x));
    }
};
FBaySurface field;
float3 p = SurfaceCm;
float2 a = p.xy + p.z * float2(0.83,-0.64);
float2 b = float2(p.x*0.68+p.y*0.73, p.x*0.73-p.y*0.68) + p.z * float2(-0.74,0.89);
float pixel = max(length(ddx(p)),length(ddy(p)));
float weather = field.sampleField(a/370.0).x * 0.23 + field.sampleField(b/88.0).x * 0.14;
float3 aggregate = field.sampleField((a+21.7)/12.0) * (1.0-smoothstep(3.0,12.0,pixel));
float3 grit = field.sampleField((b-3.1)/1.8) * (1.0-smoothstep(0.4,1.8,pixel));
float horizontal = abs(normalize(cross(ddx(p),ddy(p)) + float3(0,0,1e-8)).z);
float textureAmount = lerp(0.46,1.0,horizontal);
float variation = (weather + textureAmount*(0.20*aggregate.x + 0.45*grit.x)) * Strength;
// The city meshes have identity transforms. Apply the chain rule for both
// projections and express the resulting slope in the mesh's tangent frame.
float3 coarseSlope = float3(aggregate.yz, dot(aggregate.yz,float2(0.83,-0.64)));
float3 fineSlope = grit.y*float3(0.68,0.73,-0.74) + grit.z*float3(0.73,-0.68,0.89);
float3 slope = (0.095*coarseSlope + 0.22*fineSlope)
             * textureAmount * Parameters.VertexColor.a * NormalStrength;
// Wet depressions share their mask across roughness, color and normal response.
float stone = Parameters.VertexColor.a;
float flat = smoothstep(0.94,0.995,horizontal);
float damp = saturate(Wetness) * stone;
float basin = field.sampleField((p.xy+83.0)/155.0).x;
float pool = flat*damp*smoothstep(0.04,0.30,basin+weather+aggregate.x*0.075);
float dry = clamp(0.74 + 0.12*aggregate.x + weather*0.40 + grit.x*0.07,0.48,0.96);
float rough = lerp(dry,0.36 + 0.10*aggregate.x + 0.07*grit.x,damp*(0.46+0.54*flat));
rough = lerp(0.16,lerp(rough,0.085,pool),stone);
// Short-lived concentric ripples, with a different phase and center in each cell.
float2 uv = p.xy/47.0;
float2 tile = floor(uv);
float3 hash = frac(float3(tile.xyx)*float3(.1031,.1030,.0973));
hash += dot(hash,hash.yzx+33.33);
float3 seed = frac((hash.xxy+hash.yzz)*hash.zyx);
float2 offset = frac(uv)-0.5-(seed.xy-0.5)*0.30;
float radius = length(offset);
float age = frac(Seconds*1.72+seed.z);
float wave = (radius-age*0.32)*68.0;
float ring = sin(wave)*exp2(-0.14*wave*wave)*(1.0-age)*smoothstep(0.0,0.09,age);
slope *= 1.0-0.94*pool;
slope.xy += offset/max(radius,0.001)*ring*(0.08*damp*flat+0.25*pool)*(1.0-smoothstep(0.6,3.0,pixel));
float2 tilt = float2(dot(slope,Parameters.TangentToWorld[0]),dot(slope,Parameters.TangentToWorld[1]));
float albedo = clamp(1.0 + variation,0.36,1.75)*(1.0-damp*(0.09+0.16*flat)-0.18*pool);
if(Parameters.VertexColor.r>.25&&flat>.8){
    float2 tile=p.xy/340.;
    float3 stoneColor=Texture2DSample(Paver,PaverSampler,tile).rgb;
    float2 slab=Texture2DSample(PaverNor,PaverNorSampler,tile).rg*2.-1.;
    float grooves=Texture2DSample(PaverRough,PaverRoughSampler,tile).r;
    tilt=tilt*.30+slab*.6*(1.-.8*pool);
    rough=lerp(rough,.25+.58*grooves,.75-.36*damp);
    albedo*=clamp(dot(stoneColor,float3(.6,1.5,.3)),.17,1.5);
}
if(Parameters.VertexColor.r<.25&&flat>.8){
    float2 road=p.xy/280.;
    float3 grain=Texture2DSample(Asphalt,AsphaltSampler,road).rgb;
    float ao=Texture2DSample(AsphaltAO,AsphaltAOSampler,road).r;
    float2 detail=Texture2DSample(AsphaltNormal,AsphaltNormalSampler,road).rg*2.-1.;
    float finish=Texture2DSample(AsphaltRough,AsphaltRoughSampler,road).r;
    tilt+=detail*(.28-.26*pool);
    rough=lerp(rough,clamp(finish,.31,.96),.74*(1.-damp));
    albedo*=clamp(.48+dot(grain,float3(1.25,2.3,.67)),.53,1.9)*lerp(.55,1.,ao);
}
// Integrate world-aligned slopes from the local dynamic wave solver.
float2 flowUV=(p.xy-Bounds.xy)*Bounds.z;
float edge=1.-smoothstep(.37,.498,max(abs(flowUV.x-.5),abs(flowUV.y-.5)));
float3 fieldSample=Texture2DSample(Ripples,RipplesSampler,saturate(flowUV)).rgb;
float influence=edge*flat*damp*(.19+.81*pool);
tilt+=(fieldSample.rg-.502)*influence*.53;
rough=saturate(rough+fieldSample.b*influence*.17);
return float4(normalize(float3(-tilt,1.0)).xy,rough,albedo);
"""

def build(force=False):
    exists = assets.does_asset_exist(path)
    if exists and not force and "-BayRebuildNoise" not in ue.SystemLibrary.get_command_line():
        return
    if exists:
        mat = assets.load_asset(path)
        edit.delete_all_material_expressions(mat)
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
            "M_BayWet", "/Game/Materials", ue.Material, ue.MaterialFactoryNew())

    def node(kind,x,y,**properties):
        expr = edit.create_material_expression(mat,kind,x,y)
        for key,value in properties.items():
            expr.set_editor_property(key,value)
        return expr

    def wire(source,destination,pin=""):
        if not edit.connect_material_expressions(source,"",destination,pin):
            raise RuntimeError("Failed to connect material pin "+pin)

    def position_space(name):
        enum = ue.MaterialPositionTransformSource
        return next(getattr(enum,k) for k in dir(enum) if k.split("_")[-1]==name and "PERIODIC" not in k and "TRANSLATED" not in k)

    color = node(ue.MaterialExpressionVertexColor,-520,-250)
    world = node(ue.MaterialExpressionWorldPosition,-1330,100)
    local = node(ue.MaterialExpressionTransformPosition,-1080,100,
                 transform_source_type=position_space("WORLD"),transform_type=position_space("LOCAL"))
    wire(world,local)
    amount = node(ue.MaterialExpressionScalarParameter,-1080,370,
                  parameter_name="Surface Noise Strength",default_value=1.0)
    relief = node(ue.MaterialExpressionScalarParameter,-1080,560,
                  parameter_name="Normal Strength",default_value=1.0)
    wet = node(ue.MaterialExpressionScalarParameter,-1080,750,
               parameter_name="Wetness",default_value=1.0)
    time = node(ue.MaterialExpressionTime,-1080,950)
    def pavement(layer,y):
        tex=assets.load_asset("/Game/Midtown/concrete_pavement_02_"+layer)
        return node(ue.MaterialExpressionTextureObject,-1460,y,texture=tex,sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_COLOR if layer=="diff" else ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    pins=[]
    for name in ("SurfaceCm","Strength","NormalStrength","Wetness","Seconds","Paver","PaverNor","PaverRough","Asphalt","AsphaltNormal","AsphaltRough","AsphaltAO","Ripples","Bounds"):
        pin=ue.CustomInput()
        pin.set_editor_property("input_name",name)
        pins.append(pin)
    noise = node(ue.MaterialExpressionCustom,-720,130,inputs=pins,
                 output_type=ue.CustomMaterialOutputType.CMOT_FLOAT4,
                 description="Bay | weathering and pavement grain",code=shader)
    wire(local,noise,"SurfaceCm")
    wire(amount,noise,"Strength")
    wire(relief,noise,"NormalStrength")
    wire(wet,noise,"Wetness")
    wire(time,noise,"Seconds")
    for i,(layer,pin) in enumerate([("diff","Paver"),("nor_gl","PaverNor"),("rough","PaverRough")]):
        wire(pavement(layer,1000+i*245),noise,pin)
    for i,(layer,pin) in enumerate([("Asphalt","Asphalt"),("Asphalt_nor_gl","AsphaltNormal"),("Asphalt_rough","AsphaltRough"),("Asphalt_ao","AsphaltAO")]):
        tex=assets.load_asset("/Game/Midtown/"+layer)
        sample=node(ue.MaterialExpressionTextureObject,-1900,1000+i*245,texture=tex,sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_COLOR if i==0 else ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
        wire(sample,noise,pin)
    ripple=node(ue.MaterialExpressionTextureObjectParameter,-1160,2000,parameter_name="WaveMap",texture=assets.load_asset("/Game/Midtown/Asphalt_rough"),sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    domain=node(ue.MaterialExpressionVectorParameter,-1160,2250,parameter_name="WaveBounds",default_value=ue.LinearColor(-100000,-100000,1/1920,1))
    wire(ripple,noise,"Ripples")
    wire(domain,noise,"Bounds")
    xy = node(ue.MaterialExpressionComponentMask,-500,360,r=True,g=True,b=False,a=False)
    normal = node(ue.MaterialExpressionDeriveNormalZ,-270,360)
    rough = node(ue.MaterialExpressionComponentMask,-280,150,r=False,g=False,b=True,a=False)
    brightness = node(ue.MaterialExpressionComponentMask,-520,20,r=False,g=False,b=False,a=True)
    wire(noise,xy)
    wire(xy,normal)
    wire(noise,rough)
    if not edit.connect_material_property(rough,"",ue.MaterialProperty.MP_ROUGHNESS):
        raise RuntimeError("Failed to connect roughness")
    wire(noise,brightness)
    mat.set_editor_property("tangent_space_normal",True)
    if not edit.connect_material_property(normal,"",ue.MaterialProperty.MP_NORMAL):
        raise RuntimeError("Failed to connect normal map")
    tint = node(ue.MaterialExpressionMultiply,-260,-110)
    wire(color,tint,"A")
    wire(brightness,tint,"B")
    if not edit.connect_material_property(tint,"",ue.MaterialProperty.MP_BASE_COLOR):
        raise RuntimeError("Failed to connect surface color")
    # Project each pavement pixel into a lower-resolution reflected view.
    # Mip blur follows the same roughness used by the screen-space pass.
    mirror_shader = """
float3 d = SurfaceCm - MirrorEye.xyz;
float depth = dot(d,MirrorAim.xyz);
float2 uv = .5 + float2(dot(d,MirrorRight.xyz),-dot(d,MirrorUp.xyz))/max(.1,depth);
uv += Finish.xy * .042;
float2 rim = min(uv,1.-uv);
float fade = smoothstep(.0,.065,min(rim.x,rim.y))*step(.1,depth);
float wet = Wetness*PlanarWeight*(1.-smoothstep(.10,.46,Finish.z));
float3 light = Texture2DSampleLevel(RoadMirror,RoadMirrorSampler,saturate(uv),clamp(Finish.z*7.,.5,4.)).rgb;
float fresnel = pow(1.-saturate(abs(d.z)/max(1.,length(d))),4.);
return min(light,float3(6.,6.,6.))*fade*wet*(.12+.35*fresnel);
"""
    feeds = {"SurfaceCm":local,"Finish":noise,"Wetness":wet}
    feeds["RoadMirror"] = node(ue.MaterialExpressionTextureObjectParameter,-920,2520,
        parameter_name="RoadMirror",texture=assets.load_asset("/Game/Midtown/Asphalt_rough"),
        sampler_type=ue.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    for i,key in enumerate(("MirrorEye","MirrorAim","MirrorRight","MirrorUp")):
        feeds[key] = node(ue.MaterialExpressionVectorParameter,-620,1190+230*i,
                         parameter_name=key,default_value=ue.LinearColor(0,0,0,1))
    feeds["PlanarWeight"] = node(ue.MaterialExpressionScalarParameter,-640,2140,
                                 parameter_name="PlanarWeight",default_value=0.0)
    mirror_pins = []
    for key in feeds:
        pin=ue.CustomInput()
        pin.set_editor_property("input_name",key)
        mirror_pins.append(pin)
    mirror=node(ue.MaterialExpressionCustom,-310,850,inputs=mirror_pins,
                output_type=ue.CustomMaterialOutputType.CMOT_FLOAT3,
                description="Wet pavement | planar reflection",code=mirror_shader)
    for key,source in feeds.items():
        wire(source,mirror,key)
    if not edit.connect_material_property(mirror,"",ue.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Failed to connect reflected light")
    edit.recompile_material(mat)
    mat.set_editor_property("two_sided",True)
    if not assets.save_loaded_asset(mat,False):
        raise RuntimeError("Failed to save M_BayWet")
    ue.log("Bay noise graph saved")

def build_rain():
    rain_path="/Game/Materials/M_BayRain"
    if assets.does_asset_exist(rain_path):
        return
    mat=ue.AssetToolsHelpers.get_asset_tools().create_asset(
        "M_BayRain","/Game/Materials",ue.Material,ue.MaterialFactoryNew())
    mat.set_editor_property("blend_mode",ue.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property("shading_model",ue.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided",True)
    color=edit.create_material_expression(mat,ue.MaterialExpressionVertexColor,-320,0)
    if not edit.connect_material_property(color,"",ue.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Rain color")
    if not edit.connect_material_property(color,"A",ue.MaterialProperty.MP_OPACITY):
        raise RuntimeError("Rain alpha")
    if not assets.save_loaded_asset(mat,False):
        raise RuntimeError("Rain material save failed")

if "BayRebuildNoise" in ue.SystemLibrary.get_command_line():
    build()
    build_rain()
