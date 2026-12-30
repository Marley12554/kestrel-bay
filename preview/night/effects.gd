extends Node3D

var city
var hud
var env: Environment
var sun: DirectionalLight3D
var day_sky: Sky
var night_sky:=Sky.new()
var street:=Node3D.new()
var glow:=StandardMaterial3D.new()
var cloud:=FogVolume.new()
var fog_shader:=ShaderMaterial.new()
var field:=NoiseTexture3D.new()
var lamps:Array[SpotLight3D]=[]
var headlights:Array[Light3D]=[]
var spray:Array[GPUParticles3D]=[]
var splashes: GPUParticles3D
var smoke:Array[FogVolume]=[]
var ages:=PackedFloat32Array()
var last_speed:=0.
var interval:=0.
var next_puff:=0
var movement
var last_light:=Vector3.INF

func setup(game, control) -> void:
	city=game
	hud=control
	env=hud.env
	sun=city.get_node("Afternoon")
	day_sky=env.sky
	var panorama:=ShaderMaterial.new()
	panorama.shader=preload("res://night/sky.gdshader")
	panorama.set_shader_parameter("panorama",preload("res://night/sky.exr"))
	night_sky.sky_material=panorama
	env.adjustment_enabled=true
	env.adjustment_contrast=1.06
	env.adjustment_saturation=1.1
	env.glow_intensity=.58
	env.glow_hdr_threshold=1.05
	env.volumetric_fog_enabled=true
	env.volumetric_fog_length=310
	env.volumetric_fog_detail_spread=2.1
	env.volumetric_fog_anisotropy=.63
	env.volumetric_fog_sky_affect=.14
	env.volumetric_fog_temporal_reprojection_amount=.77
	env.volumetric_fog_ambient_inject=.16
	sun.light_volumetric_fog_energy=1.6
	glow.vertex_color_use_as_albedo=true
	glow.emission_enabled=true
	glow.shading_mode=BaseMaterial3D.SHADING_MODE_PER_PIXEL
	glow.emission=Color("#ffdcae")
	glow.emission_energy_multiplier=4.2
	add_child(street)
	street.transform=city.block.transform
	var trees:=preload("res://night/trees.gd").new()
	street.add_child(trees)
	trees.plant(false)
	for z in [-85.,-66.,-20.,-3.,19.,53.,80.]:
		for x in [71.,91.]: lamp(Vector3(x,6,z))
	for x in [-165.,-123.,-85.,-45.,-8.,32.,58.,111.,146.]:
		lamp(Vector3(x,6,-36.8))
		lamp(Vector3(x,6,-55.3))
	for i in 10:
		var point:=downlight()
		point.light_color=Color("#ffb569")
		point.hide()
		lamps.append(point)
		add_child(point)
	if DisplayServer.get_name()=="headless":
		cloud.free()
		return
	var noise:=FastNoiseLite.new()
	noise.frequency=.073
	noise.fractal_octaves=4
	field.width=64
	field.height=64
	field.depth=64
	field.seamless=true
	field.noise=noise
	panorama.set_shader_parameter("cloud_field",field)
	fog_shader.shader=preload("res://night/cloud.gdshader")
	fog_shader.set_shader_parameter("field",field)
	cloud.material=fog_shader
	cloud.size=Vector3(1300,115,1300)
	add_child(cloud)
	for i in 12:
		var puff:=FogVolume.new()
		puff.shape=RenderingServer.FOG_VOLUME_SHAPE_ELLIPSOID
		var mat:=ShaderMaterial.new()
		mat.shader=preload("res://night/plume.gdshader")
		mat.set_shader_parameter("field",field)
		puff.material=mat
		puff.hide()
		add_child(puff)
		smoke.append(puff)
		ages.append(2.)
	var car=city.block.parked
	for s in [-1.,1.]:
		var light:=SpotLight3D.new()
		light.position=Vector3(s*.73,.71,-2.13)
		light.rotation_degrees.x=-6
		light.spot_angle=22
		light.spot_range=38
		light.light_energy=8.5
		light.light_color=Color("#d5efff")
		light.light_volumetric_fog_energy=2.8
		beam(light,18.,.012)
		light.shadow_enabled=true
		city.suspension.chassis.add_child(light)
		headlights.append(light)
		var tail:=OmniLight3D.new()
		tail.position=Vector3(s*.7,.72,2.28)
		tail.light_color=Color("#ff1827")
		tail.light_energy=.89
		tail.light_volumetric_fog_energy=.028
		tail.omni_range=3.5
		city.suspension.chassis.add_child(tail)
		headlights.append(tail)
		var wheel:=droplets(true)
		city.suspension.hubs[2 if s<0 else 3].add_child(wheel)
		wheel.position=Vector3(s*.08,-.25,.15)
		spray.append(wheel)
	splashes=droplets(false)
	add_child(splashes)
	var compositor:=Compositor.new()
	movement=preload("res://night/motion.gd").new()
	compositor.compositor_effects=[movement]
	city.camera.compositor=compositor

func beam(source:SpotLight3D,length_m:float,density:float) -> void:
	if DisplayServer.get_name()=="headless": return
	var volume:=FogVolume.new()
	var diameter:=length_m*2.*tan(deg_to_rad(source.spot_angle))
	volume.size=Vector3(diameter,diameter,length_m)
	volume.position=Vector3.FORWARD*length_m*.5
	var mist:=ShaderMaterial.new()
	mist.shader=preload("res://night/light_cone.gdshader")
	mist.set_shader_parameter("density",density)
	volume.material=mist
	source.add_child(volume)

func downlight() -> SpotLight3D:
	var light:=SpotLight3D.new()
	light.rotation_degrees.x=-88
	light.spot_angle=49
	light.spot_angle_attenuation=1.28
	light.spot_range=15.5
	light.light_energy=6.4
	light.light_volumetric_fog_energy=3.2
	beam(light,8.6,.018)
	return light

func lamp(p: Vector3) -> void:
	var lens:=MeshInstance3D.new()
	var shell:=CylinderMesh.new()
	shell.top_radius=.26
	shell.bottom_radius=.29
	shell.height=.16
	lens.mesh=shell
	lens.position=p
	lens.material_override=glow
	street.add_child(lens)
	var pole:=MeshInstance3D.new()
	var steel:=CylinderMesh.new()
	steel.top_radius=.055
	steel.bottom_radius=.11
	steel.height=6.
	pole.mesh=steel
	pole.position=p-Vector3.UP*3.
	var material:=StandardMaterial3D.new()
	material.albedo_color=Color("#434551")
	material.metallic=.64
	pole.material_override=material
	street.add_child(pole)
	var point:=downlight()
	point.light_color=Color("#ffc282") if p.x<85 else Color("#a0d9ff")
	point.distance_fade_enabled=true
	point.distance_fade_begin=95.
	point.distance_fade_length=24.
	point.position=p-Vector3.UP*.36
	street.add_child(point)

func light_scene(night: bool,wet: bool) -> void:
	env.sky=night_sky if night else day_sky
	env.ambient_light_source=Environment.AMBIENT_SOURCE_COLOR if night else Environment.AMBIENT_SOURCE_SKY
	env.ambient_light_color=Color("#91afed")
	env.ambient_light_energy=.25 if night else .84
	env.background_energy_multiplier=.56 if night else 1.
	env.fog_light_color=Color("#27365a") if night else Color("#becfdd")
	env.fog_density=.00033 if wet else .00015
	env.volumetric_fog_density=.0022 if wet else .00095
	env.volumetric_fog_albedo=Color("#b8caec") if night else Color("#dadfea")
	env.tonemap_exposure=1.04 if night else .97
	env.adjustment_brightness=1.06 if night else 1.
	sun.light_color=Color("#a6c3ff") if night else Color("#ffe1bb")
	sun.rotation_degrees=Vector3(-42,-39,0) if night else Vector3(-22,32,0)
	sun.light_angular_distance=4.5 if wet else 1.6
	sun.light_energy=(.21 if wet else .38) if night else (1.22 if wet else 2.15)
	if fog_shader.shader:
		fog_shader.set_shader_parameter("storm",float(wet))
		night_sky.sky_material.set_shader_parameter("storm",float(wet))
	for surface in hud.surfaces: surface.set_shader_parameter("night",night)
	for n in street.get_children():
		if n is SpotLight3D: n.visible=night
	for n in headlights: n.visible=night
	glow.emission_energy_multiplier=3.35 if night else .03
	last_light=Vector3.INF
	if hud.bay and hud.bay.water.reflected.is_inside_tree():
		var mirror_env:Environment=hud.bay.water.reflected.environment
		mirror_env.sky=env.sky
		mirror_env.ambient_light_source=env.ambient_light_source
		mirror_env.ambient_light_energy=env.ambient_light_energy
		mirror_env.fog_light_color=env.fog_light_color

func droplets(tire: bool) -> GPUParticles3D:
	var emitter:=GPUParticles3D.new()
	emitter.amount=265 if tire else 560
	emitter.local_coords=false
	emitter.lifetime=.38 if tire else .19
	emitter.visibility_aabb=AABB(Vector3(-11,-2,-11),Vector3(22,7,22))
	emitter.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	var material:=ParticleProcessMaterial.new()
	material.emission_shape=ParticleProcessMaterial.EMISSION_SHAPE_BOX
	material.emission_box_extents=Vector3(.11,.01,.18) if tire else Vector3(7.5,.01,7.5)
	material.direction=Vector3(0,.57,1.) if tire else Vector3.UP
	material.spread=32. if tire else 47.
	material.initial_velocity_min=2. if tire else .68
	material.initial_velocity_max=5. if tire else 1.36
	material.gravity=Vector3.DOWN*12
	emitter.process_material=material
	var drop:=SphereMesh.new()
	drop.radius=.022 if tire else .012
	drop.height=drop.radius*2.4
	drop.radial_segments=5
	drop.rings=3
	var mist:=StandardMaterial3D.new()
	mist.albedo_color=Color(.65,.82,1.,.56)
	mist.transparency=BaseMaterial3D.TRANSPARENCY_ALPHA
	mist.emission_enabled=true
	mist.emission=Color(.12,.18,.21)
	drop.material=mist
	emitter.draw_pass_1=drop
	emitter.emitting=false
	return emitter

func _process(dt: float) -> void:
	if not movement: return
	movement.exposure=[0.,.28,.55][city.motion_setting]
	var eye: Vector3=city.camera.global_position
	cloud.position=Vector3(eye.x,212.,eye.z)
	var car=city.block.parked
	var speed:float=absf(city.block.driver_speed)
	var focus:Vector3=car.position if city.driving else city.block.to_local(eye)
	if hud.probe.position.distance_to(focus)>21.:
		hud.probe.position=focus+Vector3.UP*6
	if eye.distance_to(last_light)>5:
		last_light=eye
		var candidates: Array[Vector3]=[]
		if hud.wide and hud.night:
			for p in hud.bay.lamps:
				if eye.distance_squared_to(p)<16000: candidates.append(p)
			candidates.sort_custom(func(a,b):return eye.distance_squared_to(a)<eye.distance_squared_to(b))
		for i in lamps.size():
			lamps[i].visible=i<candidates.size()
			if lamps[i].visible: lamps[i].position=candidates[i]-Vector3.UP*.32
	var wet:bool=hud.rain.visible
	for wheel in spray:
		wheel.emitting=wet and speed>2.
		wheel.amount_ratio=clampf(speed/13.,.1,1.)
	splashes.position=Vector3(eye.x,city.ground(eye)+.09,eye.z)
	splashes.emitting=wet and eye.y-splashes.position.y<15.
	interval-=dt
	if city.driving and (speed-last_speed)/maxf(dt,.001)>2.45 and speed>.5 and interval<=0:
		interval=.15
		for side in [-1.,1.]:
			var puff:=smoke[next_puff]
			puff.position=car.global_transform*Vector3(side*.92,.36,1.82)
			ages[next_puff]=0
			next_puff=(next_puff+1)%smoke.size()
	last_speed=speed
	for i in smoke.size():
		ages[i]+=dt
		var puff:=smoke[i]
		puff.visible=ages[i]<.9
		if not puff.visible: continue
		var t:=ages[i]/.9
		puff.position+=Vector3(.32,1.12,.12)*dt
		puff.size=Vector3(1.,.78,1.25)*(1.01+2.45*t)
		puff.material.set_shader_parameter("weight",2.35*(1.-t)*(1.-t))
