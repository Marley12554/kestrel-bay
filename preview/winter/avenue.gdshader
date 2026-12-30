shader_type spatial;
render_mode cull_disabled;
uniform sampler2D snow_depth : filter_linear, repeat_enable;
uniform sampler2D asphalt : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D asphalt_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D asphalt_rough : filter_linear_mipmap, repeat_enable;
uniform sampler2D snow : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D snow_normal : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform float sprint_softness = 0.0;
uniform bool daylight = false;
uniform bool bay_road = false;
uniform bool bay_wall = false;
uniform bool night = false;
uniform sampler2D relief : filter_linear_mipmap, repeat_enable;
uniform sampler2D occlusion : filter_linear_mipmap, repeat_enable;
uniform float wetness = 0.0;
uniform bool pavement_only = false;
#include "res://architecture/facade.gdshaderinc"
varying vec3 building_pos;
varying vec3 street;
varying vec3 direction;
float hash(vec2 p) { return fract(sin(mod(dot(p,vec2(57.13,97.37)),6.28318))*4375.13); }
float noise(vec2 p) {
	vec2 i=floor(p), f=fract(p); f=f*f*(3.0-2.0*f);
	return mix(mix(hash(i),hash(i+vec2(1,0)),f.x),mix(hash(i+vec2(0,1)),hash(i+1.0),f.x),f.y);
}
vec2 ripple(vec2 p) {
	vec2 cell=floor(p);
	float seed=hash(cell);
	vec2 d=fract(p)-.35-.3*vec2(seed,hash(cell+7.1));
	float age=fract(TIME*1.65+seed);
	float ring=length(d)-age*.33;
	return d/max(length(d),.001)*sin(ring*90.)*exp(-550.*ring*ring)*(1.-age)*.12;
}
void vertex() {
	building_pos=(MODEL_MATRIX*vec4(VERTEX,1)).xyz;
	vec3 p=building_pos-vec3(-208.099,0,573.891);
	street=vec3(dot(p.xz,vec2(.873,.488)),p.y,dot(p.xz,vec2(-.488,.873)));
	if(bay_wall) street=p+vec3(-208.099,0,573.891);
	direction=normalize(MODEL_NORMAL_MATRIX*NORMAL);
}
void fragment() {
	vec3 p=street; vec3 base=COLOR.rgb;
	if(bay_road || (abs(direction.y)>.68 && p.y<1.0 && !bay_wall)){
		vec2 uv=p.xz*(daylight?.32:.54);
		vec3 wx=vec3(.873,0,.488),wz=vec3(-.488,0,.873);
		if(daylight){
			vec3 eye=mat3(INV_VIEW_MATRIX)*VIEW;
			vec2 ray=vec2(dot(eye,wx),dot(eye,wz))/max(.18,eye.y);
			float fade=1.-smoothstep(6.,18.,length(VERTEX));
			if(fade>0.){
				// March the height field, interpolating the last two samples.
				vec2 delta=ray*(.0048*fade/12.);
				float depth=0., h=1.-textureLod(relief,uv,0.).r;
				float prev=h;
				for(int i=0;i<12;i++){
					if(depth>=h) break;
					prev=h-depth;
					uv-=delta;
					depth+=1./12.;
					h=1.-textureLod(relief,uv,0.).r;
				}
				uv+=delta*clamp((depth-h)/max(.0001,prev+depth-h),0.,1.);
			}
			AO=texture(occlusion,uv).r;
		}
		float bias=sprint_softness*smoothstep(.38,1.,length(SCREEN_UV*2.-1.));
		float drift=texture(snow_depth,p.xz/64.0).r;
		bool road=bay_road || (!pavement_only && p.y<.09 && base.r<.3);
		float lateral=abs(p.x-81.)<9.0?p.x:p.z+45.8;
		float wheel=abs(mod(lateral+.12*sin(p.z*.07+p.x*.09),3.85)-1.925);
		float tracks=1.-smoothstep(.14,.53,abs(wheel-.78));
		float cover=road?smoothstep(.57,.83,drift-tracks*.27):smoothstep(.17,.47,drift);
		if(daylight) cover=0.;
		vec3 grit=texture(asphalt,uv,bias).rgb;
		vec3 powder=texture(snow,uv*.65,bias).rgb;
		float water=(1.-smoothstep(.21,.65,drift))*.74+tracks*.23;
		if(daylight) water=wetness*(.32+.68*smoothstep(.42,.72,noise(p.xz*.39)*.76+drift*.24-tracks*.09));
		vec3 substrate=road?grit*(daylight?1.35:.26):mix(grit*.67,vec3(.21,.20,.19),.44);
		vec2 seam=abs(fract(p.xz/1.63)-.5);
		if(!road) substrate*=1.-.6*smoothstep(.486,.5,max(seam.x,seam.y));
		ALBEDO=mix(substrate*(1.-.40*water),powder*vec3(.91,.94,.99),cover);
		ROUGHNESS=mix(mix(texture(asphalt_rough,uv,bias).r*.67+.10,.13,water),.84,cover);
		vec3 bump=mix(texture(asphalt_normal,uv,bias).rgb,texture(snow_normal,uv*.65,bias).rgb,cover)*2.-1.;
		if(daylight && wetness>0.){
			float puddle=smoothstep(.48,.99,water);
			ROUGHNESS=mix(ROUGHNESS,.075,puddle);
			bump.xy*=1.-.92*puddle;
			float close_range=1.-smoothstep(8.,26.,length(VERTEX));
			if(close_range>0.) bump.xy+=ripple(p.xz*1.7)*water*close_range;
		}
		NORMAL=normalize((VIEW_MATRIX*vec4(normalize(vec3(0,1,0)+(wx*bump.x+wz*bump.y)*.45),0)).xyz);
	} else if(daylight && abs(direction.y)<.70) {
		if(in_entry(building_pos)) discard;
		vec3 n=normalize(direction);
		vec3 axis=normalize(cross(vec3(0.,1.,0.),n));
		vec2 wall=vec2(dot(building_pos,axis),building_pos.y);
		float wall_id=floor(dot(building_pos,n)+.5);
		float style=pattern(vec2(wall_id,3.65));
		bool brick=style<.35;
		bool tower=bay_wall?base.b>base.r+.14:base.b>base.r+.04;
		vec2 coord=(wall-vec2(0.,bay_wall?0.:.52))/vec2(2.66,bay_wall?3.8:3.55);
		vec2 cell=floor(coord),q=fract(coord);
		vec2 rim=tower?vec2(.012,.084):(brick?vec2(.206,.142):vec2(.148,.137));
		vec2 edge=min(q,1.-q)-rim;
		vec2 aa=clamp(fwidth(coord),.0001,.17);
		vec2 coverage=smoothstep(-aa,aa,edge);
		float pane=coverage.x*coverage.y;
		vec3 finish; vec2 bump; float rough;
		masonry(wall,base,brick,finish,bump,rough);
		if(tower)finish=mix(vec3(.032,.054,.07),finish,.19);
		float frame=min(edge.x,edge.y);
		finish*=.32+.68*smoothstep(-.032,-.017,frame);
		finish*=1.-.86*smoothstep(-.034,-.012,frame);
		vec3 glass,inside;
		vec3 eye=normalize(mat3(INV_VIEW_MATRIX)*VIEW);
		glazing(clamp((q-rim)/(1.-2.*rim),0.,1.),cell+vec2(wall_id,0.),n,eye,axis,length(VERTEX),false,night,glass,inside);
		float bar=smoothstep(.01,.019+aa.x,abs(q.x-.5))*smoothstep(.01,.02+aa.y,abs(q.y-.68));
		float detail=1.-smoothstep(80.,280.,length(VERTEX));
		inside*=mix(1.,.04+.96*bar,detail);
		if(night)inside+=vec3(.055,.049,.04)*(1.-detail);
		ALBEDO=mix(finish,glass,pane);
		EMISSION=inside*pane;
		ROUGHNESS=mix(clamp(rough,.49,.94),.075,pane);
		METALLIC=.29*pane;
		SPECULAR=.76;
		CLEARCOAT=.88*pane;
		CLEARCOAT_ROUGHNESS=.085;
		if(tower){
			// Continuous tinted glass, opaque spandrel panels and pressure caps.
			float vision=smoothstep(.074,.088,min(q.y,1.-q.y));
			float mullion=smoothstep(.006,.016,min(fract(q.x*2.),1.-fract(q.x*2.)));
			float rail=smoothstep(.005,.012,min(q.y,1.-q.y));
			float glass_mask=mix(1.,mullion*rail,detail);
			vec3 panel_tint=mix(vec3(.032,.093,.124),vec3(.049,.112,.144),pattern(cell));
			ALBEDO=mix(vec3(.14,.17,.18),panel_tint*(.48+.52*vision),glass_mask);
			EMISSION=inside*vision*glass_mask*.64;
			ROUGHNESS=mix(.32,.064,glass_mask);
			METALLIC=.56;
			CLEARCOAT=glass_mask;
			SPECULAR=.96;
			pane=1.;
		}
		vec2 relief_n=mix(bump*.53,.012*sin(q*6.+cell),pane);
		NORMAL=normalize(mat3(VIEW_MATRIX)*(n+axis*relief_n.x+vec3(0.,relief_n.y,0.)));
	} else if(abs(direction.y)<.70) {
		float along=abs(dot(direction.xz,vec2(.873,.488)))>.7?p.z:p.x;
		vec2 bay=vec2(along/2.66,(p.y-.52)/3.55), cell=floor(bay), q=fract(bay);
		vec2 aa=clamp(fwidth(bay),.001,.22);
		float fade=1.-smoothstep(.08,.28,max(aa.x,aa.y));
		vec2 edge=abs(q-.5); vec2 opening=1.-smoothstep(vec2(.315,.313)-aa,vec2(.315,.313)+aa,edge);
		float pane=opening.x*opening.y*fade;
		float rail=smoothstep(.012,.037,abs(q.x-.5))*smoothstep(.012,.033,abs(q.y-.58));
		float lit=smoothstep(.56,.75,hash(cell+floor(p.xz*.009)));
		float blinds=step(.73,hash(cell+1.71))*step(.57,q.y);
		vec3 room=mix(vec3(.62,.36,.16),vec3(.45,.53,.57),hash(cell+.8));
		float joints=smoothstep(.014,.045,abs(fract(p.y/.83)-.5));
		ALBEDO=mix(base*(.63+.13*noise(vec2(along,p.y)*1.65))*(.74+.26*joints),vec3(.055,.081,.092),pane);
		EMISSION=room*pane*rail*lit*(.29+.55*q.y)*(1.-.75*blinds);
		if(daylight) EMISSION*=night?2.2:.18;
		if(night){
			float block=hash(floor(MODEL_MATRIX[3].xz*.077));
			float floor_light=hash(vec2(cell.y,block*90.));
			float office=smoothstep(.52,.76,hash(floor(bay/vec2(2.,1.))+block)+.18*floor_light);
			float strip=1.-smoothstep(.18,.43,abs(q.y-.5));
			float windows=strip*(1.-smoothstep(.29,.49,abs(q.x-.5)));
			vec3 tungsten=mix(vec3(1.,.54,.24),vec3(.42,.71,1.),smoothstep(.32,.74,block));
			float floor_glow=.23+.77*smoothstep(.33,.79,floor_light);
			EMISSION+=tungsten*(1.-fade)*(.011+.85*office*windows*floor_glow);
			ALBEDO*=.72;
		}
		ROUGHNESS=mix(.8,.23,pane);
	} else { ALBEDO=mix(base,vec3(.64,.71,.81),.7); ROUGHNESS=.83; }
}
