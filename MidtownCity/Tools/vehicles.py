"""Generate the scan and automotive glass materials. Run with the Unreal Python commandlet."""
import os, unreal as u
tools=u.AssetToolsHelpers.get_asset_tools()
lib=u.EditorAssetLibrary
ed=u.MaterialEditingLibrary
def loadmap(name,compression,colour):
    path='/Game/Midtown/'+name
    if not lib.does_asset_exist(path):
        job=u.AssetImportTask()
        job.set_editor_property('filename',os.path.abspath(os.path.join(u.Paths.project_dir(),'../MergeTools/',name+'.png')))
        job.set_editor_property('destination_path','/Game/Midtown')
        job.set_editor_property('automated',True)
        job.set_editor_property('save',True)
        tools.import_asset_tasks([job])
    t=lib.load_asset(path)
    if not t:raise RuntimeError('Missing '+name)
    t.set_editor_property('compression_settings',compression)
    t.set_editor_property('srgb',colour)
    t.set_editor_property('max_texture_size',4096)
    lib.save_loaded_asset(t,False)
    return t

def material(name):
    path='/Game/Materials/'+name
    out=lib.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset(name,'/Game/Materials',u.Material,u.MaterialFactoryNew())
    ed.delete_all_material_expressions(out)
    return out
def save():
    ed.recompile_material(mat)
    if not lib.save_loaded_asset(mat,False):raise RuntimeError('Could not save material')
    u.log("Vehicle material saved "+mat.get_name())
def node(kind,x,y,**opts):
    result=ed.create_material_expression(mat,kind,x,y)
    for k,v in opts.items():result.set_editor_property(k,v)
    return result
def wire(a,b,pin):
    if not ed.connect_material_expressions(a,'',b,pin):raise RuntimeError(pin)
def output(n,prop):
    if not ed.connect_material_property(n,'',getattr(u.MaterialProperty,'MP_'+prop)):raise RuntimeError(prop)
def value(f,y):return node(u.MaterialExpressionConstant,-260,y,r=f)
def custom(code,feeds,y,vec=False):
    pins=[]
    for name in feeds:
        p=u.CustomInput();p.set_editor_property('input_name',name);pins.append(p)
    f=node(u.MaterialExpressionCustom,-475,y,code=code,inputs=pins,output_type=u.CustomMaterialOutputType.CMOT_FLOAT3 if vec else u.CustomMaterialOutputType.CMOT_FLOAT1)
    for name,v in feeds.items():wire(v,f,name)
    return f
def optional(obj,key,val):
    try:obj.set_editor_property(key,val)
    except Exception as err:u.log('Vehicle option '+key+' '+str(err))

sam=u.MaterialSamplerType
mat=material('M_PanoramaGlass')
mat.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('two_sided',True)
modes=u.TranslucencyLightingMode
mode=next((getattr(modes,k) for k in dir(modes) if 'SURFACE' in k and 'PER_PIXEL' in k),None)
if mode is None:mode=next(getattr(modes,k) for k in dir(modes) if k.endswith('SURFACE'))
mat.set_editor_property('translucency_lighting_mode',mode)
optional(mat,'screen_space_reflections',True)
output(node(u.MaterialExpressionConstant3Vector,-500,-520,constant=u.LinearColor(.009,.023,.031,1)),'BASE_COLOR')
output(value(.066,-320),'ROUGHNESS')
output(value(.57,-160),'SPECULAR')
output(custom('float c=saturate(abs(dot(Parameters.CameraVector,Parameters.TangentToWorld[2].xyz))); return .49+.42*pow(1.-c,2.6);',{'Amount':value(.5,1050)},600),'OPACITY')
sky=node(u.MaterialExpressionTextureObject,-1100,150,texture=lib.load_asset('/Game/Midtown/MidtownDay'),sampler_type=sam.SAMPLERTYPE_LINEAR_COLOR)
night=node(u.MaterialExpressionScalarParameter,-1100,480,parameter_name="Night",default_value=1.)
output(custom("""
float3 n = normalize(Parameters.TangentToWorld[2].xyz);
float3 r = reflect(-Parameters.CameraVector,n);
float f = pow(1.-saturate(abs(dot(Parameters.CameraVector,n))),3.);
float3 env = TextureCubeSampleLevel(SkyMap,SkyMapSampler,r,.65).rgb;
float3 tint = lerp(float3(.55,.78,1.),float3(.16,.27,.46),Night);
return tint*(.44+.72*f)*env/(1.+env);
""",{'SkyMap':sky,'Night':night},160,True),'EMISSIVE_COLOR')
save()

mat=material('M_ScanCoupe')
mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_CLEAR_COAT)
mat.set_editor_property('two_sided',True)
tc=u.TextureCompressionSettings
def sample(name,y,kind,colour,sampler):
    return node(u.MaterialExpressionTextureSample,-1240,y,texture=loadmap('Coupe_'+name,kind,colour),sampler_type=sampler)
base=sample("Albedo",-640,tc.TC_DEFAULT,True,sam.SAMPLERTYPE_COLOR)
orm=sample("ORM",-245,tc.TC_MASKS,False,sam.SAMPLERTYPE_MASKS)
normal=sample("Normal",470,tc.TC_NORMALMAP,False,sam.SAMPLERTYPE_NORMAL)
tint=node(u.MaterialExpressionVectorParameter,-915,-890,parameter_name="Paint",default_value=u.LinearColor(1.,1.,1.,1.))
coat=custom("""float high=max(A.r,max(A.g,A.b));
float paint=smoothstep(.063,.30,high)*(1.-smoothstep(.11,.32,high-min(A.r,min(A.g,A.b))));
return paint*(1.-.45*smoothstep(.52,.95,M.g));""",{'A':base,'M':orm},-880)
# The scanner used a diffuse cover on the front glass. Mask the curved
# windshield in car-local centimetres so the white cover does not read as paint.
pos=node(u.MaterialExpressionWorldPosition,-2000,930)
def space(name):
    enum=u.MaterialPositionTransformSource
    return next(getattr(enum,k) for k in dir(enum) if k.split("_")[-1]==name and "PERIODIC" not in k and "TRANSLATED" not in k)
local=node(u.MaterialExpressionTransformPosition,-1680,910,transform_source_type=space("WORLD"),transform_type=space("LOCAL"))
wire(pos,local,'')
wind=custom("""
float y=abs(P.y);
float leading=101.-.0032*y*y;
float side=54.+.224*P.x;
return smoothstep(15.,18.,P.x)*(1.-smoothstep(leading-1.5,leading,P.x))*
       (1.-smoothstep(side-1.4,side,y))*smoothstep(118.,123.,P.z+.415*P.x+.0012*y*y);
""",{'P':local},1210)
output(custom('return lerp(A*lerp(float3(1.,1.,1.),Tint,K),float3(.008,.023,.038),Pane);',{'A':base,'Tint':tint,'K':coat,'Pane':wind},-560,True),'BASE_COLOR')
output(custom('return lerp(clamp(lerp(M.g,.155,.55*K),.075,.97),.058,Pane);',{'M':orm,'K':coat,'Pane':wind},-110),'ROUGHNESS')
output(custom('return saturate(M.b+.27*K);',{'M':orm,'K':coat},70),'METALLIC')
output(custom('return M.r;',{'M':orm},290),'AMBIENT_OCCLUSION')
output(coat,'CUSTOM_DATA0')
output(value(.095,700),'CUSTOM_DATA1')
output(normal,'NORMAL')
output(custom('return lerp(A*Tint,float3(.008,.027,.049),Pane)*lerp(float3(.086,.096,.125),float3(.058,.077,.11),Night);',{'A':base,'Pane':wind,'Tint':tint,'Night':node(u.MaterialExpressionScalarParameter,-900,90,parameter_name='Night',default_value=1.)},920,True),'EMISSIVE_COLOR')
save()
