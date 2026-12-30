shader_type spatial;
uniform mat4 room_inverse;
uniform bool room_visible;
varying vec3 world;
varying vec3 tint;
void vertex(){
	world=(MODEL_MATRIX*vec4(VERTEX,1.)).xyz;
	tint=COLOR.rgb;
}
void fragment(){
	vec3 p=(room_inverse*vec4(world,1.)).xyz;
	if(room_visible && abs(p.x)<4.5 && p.y<3.58 && p.z> -10. && p.z<.4) discard;
	ALBEDO=tint;
	ROUGHNESS=.36;
	METALLIC=.48;
}
