extends RefCounted

static func stone_maps(surface: ShaderMaterial) -> void:
	for entry in [["brick","brick_wall_005"],["stone","large_sandstone_blocks"]]:
		for suffix in [["color","Diffuse"],["n","nor_gl"],["r","Rough"]]:
			var path: String="res://architecture/%s_%s.jpg" % [entry[1],suffix[1]]
			surface.set_shader_parameter(entry[0]+"_"+suffix[0],load(path))

static func apply(city: Node3D) -> void:
	var view := city.get_viewport()
	view.use_taa = true
	view.mesh_lod_threshold = 0.65
	var env: Environment = city.get_node("Environment").environment
	var sky := Sky.new()
	var atmosphere := ProceduralSkyMaterial.new()
	atmosphere.sky_top_color = Color("#3766a1")
	atmosphere.sky_horizon_color = Color("#d1e2ed")
	atmosphere.ground_horizon_color = atmosphere.sky_horizon_color
	atmosphere.ground_bottom_color = Color("#515d69")
	sky.sky_material = atmosphere
	env.sky = sky
	env.background_mode = Environment.BG_SKY
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.ambient_light_energy = 0.85
	env.tonemap_mode = Environment.TONE_MAPPER_ACES
	env.tonemap_exposure = 1.04
	env.fog_density = 0.00026
	env.fog_sky_affect = 0.12
	env.ssao_enabled = true
	env.ssao_radius = 1.25
	env.ssao_intensity = 1.8
	env.ssil_enabled = true
	env.ssil_radius = 3.5
	env.ssil_intensity = 0.65
	env.ssr_enabled = true
	env.ssr_max_steps = 72
	env.glow_enabled = true
	env.glow_intensity = 0.24
	env.glow_hdr_threshold = 1.5

	var sun: DirectionalLight3D = city.get_node("Afternoon")
	sun.light_energy = 1.7
	sun.light_angular_distance = 0.95
	sun.directional_shadow_mode = DirectionalLight3D.SHADOW_PARALLEL_4_SPLITS
	sun.directional_shadow_blend_splits = true
	sun.directional_shadow_max_distance = 850.0
	sun.directional_shadow_split_1 = 0.035
	sun.directional_shadow_split_2 = 0.12
	sun.directional_shadow_split_3 = 0.38
	sun.shadow_normal_bias = 0.7

	var street := ShaderMaterial.new()
	street.shader = preload("res://winter/avenue.gdshader")
	stone_maps(street)
	street.set_shader_parameter("daylight",true)
	street.set_shader_parameter("snow_depth",preload("res://winter/snow_depth.png"))
	street.set_shader_parameter("asphalt",preload("res://night/Diffuse.jpg"))
	street.set_shader_parameter("asphalt_normal",preload("res://night/nor_gl.jpg"))
	street.set_shader_parameter("asphalt_rough",preload("res://night/Rough.jpg"))
	street.set_shader_parameter("relief",preload("res://night/Displacement.jpg"))
	street.set_shader_parameter("occlusion",preload("res://night/AO.jpg"))
	street.set_shader_parameter("snow",preload("res://winter/assets/snow_02_Diffuse.jpg"))
	street.set_shader_parameter("snow_normal",preload("res://winter/assets/snow_02_nor_gl.jpg"))
	for tile: MeshInstance3D in city.get_node("Survey").find_children("*","MeshInstance3D",true,false):
		tile.material_override = street
	# Fill gaps between the survey polygons and building footprints.
	var sidewalk := street.duplicate() as ShaderMaterial
	sidewalk.set_shader_parameter("pavement_only",true)
	city.get_node("Terrain").material_override = sidewalk
	var carved := ShaderMaterial.new()
	carved.shader = preload("res://architecture/limestone.gdshader")
	stone_maps(carved)
	var trim=preload("res://architecture/mouldings.gd").new()
	trim.name="Architecture"
	city.get_node("Survey").add_child(trim)
	trim.survey(city.get_node("Survey"))
	var block := city.get_node("Block")
	for batch in block.get_children():
		if batch is MultiMeshInstance3D:
			batch.material_override = carved
	var car: CharacterBody3D = block.parked
	var model := preload("res://winter/assets/sedan.glb").instantiate() as Node3D
	car.get_child(1).hide()
	car.add_child(model)
	model.rotation.y = PI/2
	model.scale = Vector3.ONE * (4.72/17.52)
	model.position = -(model.basis * Vector3(-5.265,0,9.93))
	var paint := ShaderMaterial.new()
	paint.shader = preload("res://night/paint.gdshader")
	var painted := 0
	for panel: MeshInstance3D in model.find_children("*","MeshInstance3D",true,false):
		for i in panel.mesh.get_surface_count():
			var source := panel.mesh.surface_get_material(i)
			if not source: continue
			var id := source.resource_name.to_lower()
			if "geohoodsub00021" in id or "geodoorl2sub11" in id:
				panel.set_surface_override_material(i,paint)
				painted+=1
	print("Clearcoat panels | ",painted)
	city.suspension=preload("res://night/suspension.gd").new()
	car.add_child(city.suspension)
	city.suspension.setup(city,model)
	var probe := ReflectionProbe.new()
	probe.size = Vector3(65,24,90)
	probe.max_distance = 125
	probe.box_projection = true
	probe.position = car.position + Vector3.UP*7
	probe.origin_offset = Vector3.DOWN*4
	probe.intensity = .78
	block.add_child(probe)
	city.extras = preload("res://midtown.gd").new()
	city.get_node("Overlay").add_child(city.extras)
	city.extras.setup(city, [street, sidewalk, carved], probe)
	print("MIDTOWN HIGH | ",RenderingServer.get_current_rendering_method()," | TAA ",view.use_taa," | shadow atlas ",ProjectSettings.get_setting_with_override("rendering/lights_and_shadows/directional_shadow/size"))
