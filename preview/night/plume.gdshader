shader_type fog;
uniform sampler3D field : repeat_enable, filter_linear;
uniform float weight;
void fog(){
	float curl=texture(field,WORLD_POSITION*.72-vec3(.08,.15,.05)*TIME).r;
	DENSITY=weight*smoothstep(.14,.78,curl)*smoothstep(0.,.38,-SDF);
	ALBEDO=vec3(.78,.81,.85);
	EMISSION=vec3(.11,.13,.16)*DENSITY;
}
