extends CompositorEffect

# Read the Forward+ velocity buffer (camera + moving geometry). The first pass
# gathers along each pixel's own vector. Copy back without sampling our writes.
const CODE := """
#version 450
layout(local_size_x=8,local_size_y=8) in;
layout(set=0,binding=0) uniform sampler2D frame;
layout(set=0,binding=1) uniform sampler2D motion;
layout(set=0,binding=2,rgba16f) uniform restrict writeonly image2D output_frame;
layout(push_constant,std430) uniform Params { float exposure; float pad1; float pad2; float pad3; };
void main(){
	ivec2 pixel=ivec2(gl_GlobalInvocationID.xy);
	ivec2 res=imageSize(output_frame);
	if(any(greaterThanEqual(pixel,res))) return;
	vec2 uv=(vec2(pixel)+.5)/vec2(res);
	vec4 c=texelFetch(frame,pixel,0);
	if(exposure>0.){
		vec2 v=textureLod(motion,uv,0.).xy*vec2(res);
		float speed=length(v);
		if(speed>1. && speed<.28*float(res.x)){
			vec2 delta=v*min(exposure,16./speed)/vec2(res);
			float weight=1.;
			for(int i=-4;i<=4;i++){
				if(i==0) continue;
				vec2 tap=uv+delta*(float(i)*.125);
				vec2 other=textureLod(motion,tap,0.).xy*vec2(res);
				float w=1.-smoothstep(2.,max(3.,speed),length(v-other));
				c+=textureLod(frame,tap,0.)*w;
				weight+=w;
			}
			c/=weight;
		}
	}
	imageStore(output_frame,pixel,c);
}
"""
var rd: RenderingDevice
var shader:=RID()
var pipe:=RID()
var linear:=RID()
var exposure:=.55

func _init() -> void:
	effect_callback_type=EFFECT_CALLBACK_TYPE_POST_TRANSPARENT
	needs_motion_vectors=true
	RenderingServer.call_on_render_thread(compile)

func compile() -> void:
	rd=RenderingServer.get_rendering_device()
	if not rd: return
	var source:=RDShaderSource.new()
	source.source_compute=CODE
	var bytes:=rd.shader_compile_spirv_from_source(source)
	if bytes.compile_error_compute:
		push_error(bytes.compile_error_compute)
		return
	shader=rd.shader_create_from_spirv(bytes)
	pipe=rd.compute_pipeline_create(shader)
	var state:=RDSamplerState.new()
	state.mag_filter=RenderingDevice.SAMPLER_FILTER_LINEAR
	state.min_filter=RenderingDevice.SAMPLER_FILTER_LINEAR
	linear=rd.sampler_create(state)

func _notification(what: int) -> void:
	if what==NOTIFICATION_PREDELETE and rd:
		if shader.is_valid(): rd.free_rid(shader)
		if linear.is_valid(): rd.free_rid(linear)

func _render_callback(_type: int, data: RenderData) -> void:
	if not pipe.is_valid() or exposure<=0: return
	var buffers:=data.get_render_scene_buffers() as RenderSceneBuffersRD
	if not buffers: return
	var size:=buffers.get_internal_size()
	if size.x==0 or size.y==0: return
	if not buffers.has_texture(&"motion",&"scratch"):
		buffers.create_texture(&"motion",&"scratch",RenderingDevice.DATA_FORMAT_R16G16B16A16_SFLOAT,RenderingDevice.TEXTURE_USAGE_SAMPLING_BIT|RenderingDevice.TEXTURE_USAGE_STORAGE_BIT,RenderingDevice.TEXTURE_SAMPLES_1,size,1,1,false,false)
	var scratch:=buffers.get_texture(&"motion",&"scratch")
	var color:=buffers.get_color_layer(0)
	var motion:=buffers.get_velocity_layer(0)
	if not motion.is_valid(): return
	dispatch(color,motion,scratch,size,exposure)
	dispatch(scratch,motion,color,size,0.)

func dispatch(input: RID,motion: RID,output: RID,size: Vector2i,scale: float) -> void:
	var bindings:Array[RDUniform]=[]
	for i in 3:
		var slot:=RDUniform.new()
		slot.binding=i
		slot.uniform_type=RenderingDevice.UNIFORM_TYPE_IMAGE if i==2 else RenderingDevice.UNIFORM_TYPE_SAMPLER_WITH_TEXTURE
		if i!=2: slot.add_id(linear)
		slot.add_id([input,motion,output][i])
		bindings.append(slot)
	var group:=UniformSetCacheRD.get_cache(shader,0,bindings)
	var list:=rd.compute_list_begin()
	rd.compute_list_bind_compute_pipeline(list,pipe)
	rd.compute_list_bind_uniform_set(list,group,0)
	rd.compute_list_set_push_constant(list,PackedFloat32Array([scale,0.,0.,0.]).to_byte_array(),16)
	rd.compute_list_dispatch(list,ceili(size.x/8.),ceili(size.y/8.),1)
	rd.compute_list_end()
