shader_type spatial;
#include "res://architecture/facade.gdshaderinc"
uniform bool night;
uniform float wetness;
varying vec3 world;
varying vec3 tint;
varying vec3 dir;
varying vec2 window_size;
void vertex(){
	world=(MODEL_MATRIX*vec4(VERTEX,1.)).xyz;
	dir=normalize(MODEL_NORMAL_MATRIX*NORMAL);
	tint=COLOR.rgb;
	window_size=vec2(length(MODEL_MATRIX[0].xyz),length(MODEL_MATRIX[1].xyz));
}
void fragment(){
	if(in_entry(world)) discard;
	vec3 n=normalize(dir);
	vec3 t=abs(n.y)<.9?normalize(cross(vec3(0.,1.,0.),n)):vec3(1.,0.,0.);
	vec2 uv=vec2(dot(world,t),abs(n.y)<.9?world.y:world.z);
	bool pane=tint.b>tint.r*1.6 && window_size.x>1. && window_size.y>1. && abs(n.y)<.1;
	if(pane){
		vec3 glass,room;
		vec3 eye=normalize(mat3(INV_VIEW_MATRIX)*VIEW);
		vec2 q=vec2(UV.x,1.-UV.y);
		vec2 cell=floor(vec2(dot(MODEL_MATRIX[3].xyz,t),MODEL_MATRIX[3].y))+vec2(1.84,8.1);
		glazing(q,cell,n,eye,t,length(VERTEX),world.y<4.,night,glass,room);
		ALBEDO=glass;
		EMISSION=room*.56;
		METALLIC=.23;
		ROUGHNESS=.067;
		CLEARCOAT=1.;
		CLEARCOAT_ROUGHNESS=.07;
		SPECULAR=.87;
	}else if(min(tint.r,min(tint.g,tint.b))>.32){
		vec3 stone;vec2 bump;float rough;
		masonry(uv,tint,false,stone,bump,rough);
		vec2 seam=abs(fract(uv/vec2(1.62,.76))-.5);
		ALBEDO=stone*(1.-.5*smoothstep(.48,.5,max(seam.x,seam.y)));
		ROUGHNESS=rough;
		NORMAL=normalize(mat3(VIEW_MATRIX)*(n+.45*(t*bump.x+vec3(0.,bump.y,0.))));
	}else{
		ALBEDO=tint;
		METALLIC=.61;
		ROUGHNESS=.38-.12*wetness;
	}
}
