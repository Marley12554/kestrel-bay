shader_type fog;
uniform float density=.012;
void fog(){
	// Centered on the spotlight axis. Its emitter sits at the +Z face.
	float depth=1.-UVW.z;
	float radius=length(UVW.xy-.5);
	float beam=1.-smoothstep(.17*depth+.015,.48*depth+.02,radius);
	float haze=.84+.16*sin(dot(WORLD_POSITION,vec3(.58,1.6,.45))+TIME*.9);
	DENSITY=density*beam*haze*smoothstep(.01,.12,depth)*(1.-smoothstep(.62,1.,depth));
	ALBEDO=vec3(.91,.94,1.);
}
