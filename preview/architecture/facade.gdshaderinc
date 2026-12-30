// The architectural shader is shared by the survey and instanced buildings.
uniform sampler2D brick_color : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D brick_n : hint_normal, filter_linear_mipmap, repeat_enable;
uniform sampler2D brick_r : filter_linear_mipmap, repeat_enable;
uniform sampler2D stone_color : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D stone_n : hint_normal, filter_linear_mipmap, repeat_enable;
uniform sampler2D stone_r : filter_linear_mipmap, repeat_enable;
uniform mat4 room_inverse;
uniform bool room_visible=false;
bool in_entry(vec3 world) {
	vec3 p=(room_inverse*vec4(world,1.)).xyz;
	return room_visible && abs(p.x)<4.46 && p.y>.075 && p.y<3.57 && p.z> -10. && p.z<.4;
}
float pattern(vec2 uv){
	vec3 a=fract(vec3(uv.xyx)*vec3(.103,.097,.119));
	a+=dot(a,a.yzx+33.33);
	return fract((a.x+a.y)*a.z);
}
// Trace from a point on the window to the first wall or furnishing.
// Room coordinates run from 0 to 1, with positive Z pointing indoors.
float box_hit(vec3 o,vec3 inv,vec3 a,vec3 b){
	vec3 t0=(a-o)*inv,t1=(b-o)*inv;
	vec3 lo=min(t0,t1),hi=max(t0,t1);
	float start=max(lo.x,max(lo.y,lo.z));
	return start<=min(hi.x,min(hi.y,hi.z)) && start>0.?start:1000.;
}
vec3 furnished(vec2 uv,vec3 ray,float seed,bool shop){
	vec3 o=vec3(mix(.075,.925,uv.x),mix(.07,.91,uv.y),0.);
	vec3 inv=1./(ray+vec3(.00001));
	vec3 hit=(step(vec3(0.),ray)-o)*inv;
	float d=min(hit.x,min(hit.y,hit.z));
	vec3 p=o+d*ray;
	vec3 plaster=mix(vec3(.8,.63,.4),vec3(.48,.62,.76),seed);
	vec3 c=plaster*(.6+.4*p.y);
	if(d==hit.y){
		if(ray.y<0.){
			c=vec3(.32,.2,.14)*(.65+.35*step(.045,fract(p.x*11.)));
		}else{
			vec2 panel=abs(fract(p.xz*vec2(2.,3.))-.5);
			c=vec3(.57)+vec3(4.2,3.5,2.7)*step(panel.x,.32)*step(panel.y,.16);
		}
	}else if(d==hit.z){
		vec2 art=abs(p.xy-vec2(.45,.63));
		if(art.x<.235 && art.y<.19)c=vec3(.09,.065,.043);
		if(art.x<.216 && art.y<.17)c=mix(vec3(.13,.26,.28),vec3(.84,.42,.18),step(.62,p.y+.16*sin(p.x*9.)));
	}else{
		vec2 shelf=fract(p.zy*vec2(8.,5.));
		if(p.z>.34 && p.y<.82)c=vec3(.19,.12,.08)+plaster*.36*step(.06,shelf.y)*step(.15,shelf.x);
	}
	float table=box_hit(o,inv,vec3(.08,.26,.24),vec3(.86,.31,.5));
	float cabinet=box_hit(o,inv,vec3(.13,.0,.32),vec3(.45,.26,.48));
	float screen=box_hit(o,inv,vec3(.48,.32,.31),vec3(.8,.51,.34));
	float sofa=box_hit(o,inv,vec3(.12,.01,.46),vec3(.88,.32,.64));
	if(seed<.46 && !shop){
		if(sofa<d){d=sofa;c=vec3(.09,.22,.19);}
		if(cabinet<d){d=cabinet;c=vec3(.38,.19,.11);}
	}else{
		if(cabinet<d){d=cabinet;c=vec3(.18,.11,.08);}
		if(table<d){d=table;c=vec3(.38,.21,.11);}
		if(screen<d){d=screen;c=vec3(.044,.12,.19);}
	}
	if(shop){
		float shelf=box_hit(o,inv,vec3(.65,.0,.12),vec3(.96,.8,.18));
		if(shelf<d){
			vec2 st=(o+ray*shelf).xy;
			c=vec3(.09,.055,.03)+vec3(.74,.4,.16)*step(.15,fract(st.y*5.))*step(.17,fract(st.x*22.));
		}
	}
	float shade=seed>.69?.54:mix(.88,1.06,seed);
	if(!shop && uv.y>shade)c=vec3(.39,.33,.27)*(.6+.35*step(.35,fract(uv.y*23.)));
	return c*(.5+.5*smoothstep(0.,.15,min(uv.y,1.-uv.y)));
}

void glazing(vec2 q,vec2 cell,vec3 n,vec3 eye,vec3 tangent,float distance_m,
		bool shop,bool after_dark,out vec3 base,out vec3 light){
	float seed=pattern(cell);
	float occupied=shop?1.:smoothstep(.4,.61,pattern(cell+3.41));
	vec3 tint=mix(vec3(1.,.59,.31),vec3(.55,.79,1.),smoothstep(.58,.83,seed));
	float incidence=clamp(dot(eye,n),.015,1.);
	float transmission=smoothstep(.04,.65,incidence);
	vec3 room=vec3(.49);
	if(distance_m<100.){
		vec3 ray=vec3(-dot(eye,tangent)*1.5,-eye.y,incidence*.84);
		room=mix(furnished(q,ray,seed,shop),room,smoothstep(53.,100.,distance_m));
	}
	float level=after_dark?mix(.009,.84,occupied):mix(.052,.22,occupied);
	base=mix(vec3(.025,.055,.078),vec3(.009,.019,.036),transmission);
	light=tint*room*level*(.055+.945*transmission);
}
void masonry(vec2 uv,vec3 tint,bool brick,out vec3 albedo,out vec2 bump,out float rough){
	vec2 st=vec2(uv.x,-uv.y)*(brick?.43:.27);
	if(brick){
		albedo=texture(brick_color,st).rgb*(.71+.79*tint);
		bump=texture(brick_n,st).xy*2.-1.;
		rough=texture(brick_r,st).r;
	}else{
		albedo=texture(stone_color,st).rgb*(.44+1.55*tint);
		bump=texture(stone_n,st).xy*2.-1.;
		rough=texture(stone_r,st).r;
	}
}
