shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never, shadows_disabled;
uniform float opacity = .72;
void fragment(){
	vec2 edge=abs(UV*2.-1.);
	ALBEDO=vec3(.001,.002,.004);
	ALPHA=opacity*(1.-smoothstep(.25,1.,length(edge*edge)));
}
