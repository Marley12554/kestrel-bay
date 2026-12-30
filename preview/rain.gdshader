shader_type spatial;
render_mode unshaded, cull_disabled, skip_vertex_transform, shadows_disabled;
varying float opacity;
void vertex(){
	vec3 velocity=vec3(2.1,-13.0,.85);
	vec3 box=vec3(26.,18.,26.);
	vec3 relative=mod(MODEL_MATRIX[3].xyz+TIME*velocity-CAMERA_POSITION_WORLD+box*.5,box)-box*.5;
	float distance_m=length(relative);
	opacity=smoothstep(.7,2.5,distance_m)*(1.-smoothstep(7.,12.,distance_m));
	vec3 pos=relative+velocity*VERTEX.y;
	opacity*=smoothstep(.05,.35,pos.y+CAMERA_POSITION_WORLD.y);
	VERTEX=mat3(VIEW_MATRIX)*pos+vec3(VERTEX.x,0.,0.);
}
void fragment(){
	ALBEDO=vec3(.66,.82,.98);
	ALPHA=.32*opacity*(1.-abs(UV.y*2.-1.));
}
