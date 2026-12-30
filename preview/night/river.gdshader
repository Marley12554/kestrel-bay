shader_type spatial;
uniform sampler2D reflection_map : source_color, filter_linear, repeat_disable;
uniform float wetness = 1.;
varying vec3 site;
float hash(vec2 v){return fract(sin(dot(mod(v,123.),vec2(12.8,78.2)))*4276.21);}
vec2 impact(vec2 p,float t){
	float seed=hash(floor(p));
	float age=fract(t+seed);
	vec2 d=fract(p)-.36-.28*vec2(seed,fract(seed*43.));
	float front=length(d)-age*.34;
	return d/max(length(d),.002)*sin(112.*front)*exp(-420.*front*front-3.*age);
}
void vertex(){
	site=(MODEL_MATRIX*vec4(VERTEX,1.)).xyz;
	VERTEX.y+=.12*sin(dot(site.xz,vec2(.055,.021))+TIME*.7);
}
void fragment(){
	vec2 p=site.xz;
	float t=TIME;
	vec2 wave=vec2(.034*cos(p.x*1.7+p.y*.44+t),.042*sin(p.y*2.1-p.x*.6+t*1.6));
	wave+=.015*vec2(cos(8.*p.y+t*3.+sin(p.x*4.)),sin(11.*p.x+2.*t+p.y));
	float near_water=1.-smoothstep(15.,65.,length(VERTEX));
	if(near_water>0.)wave+=wetness*.2*near_water*(impact(p,t*1.23)+impact(p*1.7+.3,t*1.87));
	NORMAL=normalize(mat3(VIEW_MATRIX)*vec3(wave.x,1.,wave.y));
	float fresnel=.14+.86*pow(1.-clamp(dot(VIEW,NORMAL),0.,1.),4.);
	vec2 uv=vec2(SCREEN_UV.x,1.-SCREEN_UV.y)+wave*mix(.32,.089,smoothstep(30.,360.,length(VERTEX)));
	vec3 reflection=texture(reflection_map,clamp(uv,.001,.999)).rgb;
	ALBEDO=vec3(.008,.043,.062);
	EMISSION=reflection*fresnel*.93;
	ROUGHNESS=.18;
	SPECULAR=.23;
}
