shader_type sky;
uniform sampler2D panorama : source_color, filter_linear_mipmap, repeat_enable;
uniform sampler3D cloud_field : repeat_enable,filter_linear;
uniform float storm=1.;
void sky(){
	vec3 hdr=textureLod(panorama,SKY_COORDS,0.).rgb;
	// Retain the star field and suppress the panorama's bright horizon.
	vec3 scaled=hdr*vec3(.009,.017,.041);
	COLOR=scaled/(1.+scaled*.63)+vec3(.007,.016,.038);
	if(EYEDIR.y>0.){
		vec3 p=EYEDIR*.18/max(.05,EYEDIR.y);
		float depth=texture(cloud_field,p).r*.72+texture(cloud_field,2.67*p).r*.28;
		float overcast=smoothstep(.42-.09*storm,.66,depth)*smoothstep(.0,.11,EYEDIR.y);
		COLOR=mix(COLOR,vec3(.054,.078,.15)*(1.35-depth),.8*overcast);
	}
	if(LIGHT0_ENABLED){
		float mu=clamp(dot(EYEDIR,LIGHT0_DIRECTION),0.,1.);
		COLOR+=vec3(.7,.84,1.)*(.38*pow(mu,185.)+5.*smoothstep(.99994,.99997,mu));
	}
}
