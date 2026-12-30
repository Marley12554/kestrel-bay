shader_type spatial;
varying vec3 panel;
void vertex(){panel=VERTEX;}
void fragment(){
	vec3 f=fract(floor(panel*82.)*vec3(.1031,.1030,.0973));
	f+=dot(f,f.yxz+33.33);
	float flake=fract((f.x+f.y)*f.z);
	float mask=smoothstep(.78,.997,flake)*(1.-smoothstep(1.,6.,length(VERTEX)));
	ALBEDO=mix(vec3(.022,.105,.16),vec3(.24,.52,.62),mask*.58);
	METALLIC=.84;
	ROUGHNESS=.26-mask*.16;
	CLEARCOAT=.95;
	CLEARCOAT_ROUGHNESS=.115;
	NORMAL=normalize(NORMAL+vec3(flake-.5,fract(flake*7.)-.5,0.)*mask*.29);
}
