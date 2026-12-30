shader_type fog;
uniform sampler3D field : repeat_enable, filter_linear;
uniform float storm = 1.;
void fog(){
	vec3 p=WORLD_POSITION*.003+vec3(.004,0.,.001)*TIME;
	float cloud=texture(field,p).r*.74+texture(field,p*2.93).r*.26;
	float mass=smoothstep(.49-.09*storm,.69,cloud);
	DENSITY=mass*.085*smoothstep(.0,.27,min(UVW.y,1.-UVW.y));
	ALBEDO=vec3(.66,.72,.86);
}
