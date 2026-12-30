shader_type spatial;
render_mode cull_disabled;
void vertex(){
	vec3 p=(MODEL_MATRIX*vec4(VERTEX,1.)).xyz;
	VERTEX.x+=.065*sin(p.x*.81+p.y*1.3+TIME*2.)+.018*sin(TIME*5.+p.z*4.);
}
void fragment(){
	if(!FRONT_FACING) NORMAL=-NORMAL;
	ALBEDO=COLOR.rgb;
	ROUGHNESS=.61;
	BACKLIGHT=vec3(.24,.47,.11);
}
