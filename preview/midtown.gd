extends Control

const ROUTE := [Vector2(84,37), Vector2(-220,39), Vector2(-224,-43), Vector2(81,-44), Vector2(88,-31)]
const GOLD := Color("#ffca67")
const ICE := Color("#92e6ef")
const PANEL := Color("#0b1621df")
var city
var bay
var wide := false
var block_origin: Transform3D
var route := ROUTE
var fx
var night := true
var wet:=true
var doors:=preload("res://architecture/doors.gd").new()
var car_view := 0
var start_key := KEY_1
var surfaces: Array
var probe: ReflectionProbe
var rain := MultiMeshInstance3D.new()
var env: Environment
var home: Transform3D
var parking: Transform3D
var start_view: Transform3D
var sensitivity_steps := 6
var map_open := false
var roads: ImageTexture
var checkpoint := -1
var remaining := 0.0
var cash := 0
var notice := ""
var notice_time := 0.0

func setup(game, materials: Array, reflection: ReflectionProbe) -> void:
	city = game
	city.block.top_speed = 130.0 * city.METRES_PER_SECOND_PER_MPH
	surfaces = materials
	probe = reflection
	env = city.get_node("Environment").environment
	block_origin = city.block.transform
	home = city.walker.transform
	parking = city.block.parked.transform
	start_view = city.camera.transform
	city.sensitivity = deg_to_rad(.07*sensitivity_steps)
	mouse_filter = MOUSE_FILTER_IGNORE
	set_anchors_and_offsets_preset(PRESET_FULL_RECT)
	var mesh := QuadMesh.new()
	mesh.size = Vector2(.016,.019)
	mesh.material = ShaderMaterial.new()
	mesh.material.shader = preload("res://rain.gdshader")
	var drops := MultiMesh.new()
	drops.transform_format = MultiMesh.TRANSFORM_3D
	drops.mesh = mesh
	drops.instance_count = 5800
	var rng := RandomNumberGenerator.new()
	rng.seed = 751
	for i in drops.instance_count:
		drops.set_instance_transform(i,Transform3D(Basis.IDENTITY,Vector3(rng.randf()*26,rng.randf()*18,rng.randf()*26)))
	rain.multimesh = drops
	rain.custom_aabb = AABB(Vector3(-2400,-25,-5250),Vector3(4800,1900,7000))
	rain.cast_shadow = GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	city.add_child(rain)
	fx = preload("res://night/effects.gd").new()
	city.add_child(fx)
	fx.setup(city,self)
	city.add_child(doors)
	doors.setup(city,self)
	weather(true)

func weather(wet: bool) -> void:
	self.wet=wet
	rain.visible = wet and not doors.inside
	for surface in surfaces:
		surface.set_shader_parameter("wetness",1.0 if wet else 0.0)
	fx.light_scene(night,wet)
	if bay: bay.water.water.set_shader_parameter("wetness",float(wet))
	probe.intensity = .96 if wet else .78
	probe.hide()
	probe.show()

func switch_map(use_bay: bool) -> void:
	if use_bay and not bay:
		bay = preload("res://night/bay.gd").new()
		city.add_child(bay)
		bay.setup(surfaces[0],fx.glow,city)
		surfaces.append_array([bay.roads,bay.facade])
	if wide==use_bay: return
	wide=use_bay
	bay.visible=wide
	var block=city.block
	block.highway=wide
	block.set_physics_process(not wide)
	block.transform=Transform3D.IDENTITY if wide else block_origin
	block.taxi.collision_layer=0 if wide else 2
	block.parked.collision_mask=4 if wide else 3
	city.walker.collision_mask=6 if wide else 3
	for n in [city.get_node("Survey"),city.get_node("Terrain"),fx.street]:
		n.visible=not wide
	for child in block.get_children():
		if child is Node3D and child!=block.parked and child!=probe:
			child.visible=not wide
	route = bay.COAST if wide else ROUTE
	weather(wet)

func recover() -> void:
	handle_key(start_key)
	message("Back on land")

func message(value: String) -> void:
	notice = value
	notice_time = 3

func handle_key(key: Key) -> void:
	match key:
		KEY_C:
			if city.driving: car_view=(car_view+1)%3
		KEY_J:
			var suspension=city.suspension
			suspension.mode=(suspension.mode+1)%suspension.MODES.size()
			message("Air suspension   /   "+suspension.MODES[suspension.mode])
		KEY_I: doors.visit()
		KEY_N:
			night=not night
			weather(wet)
		KEY_R: weather(not wet)
		KEY_O: env.ssao_enabled = not env.ssao_enabled
		KEY_M:
			map_open = not map_open
			if not wide and not roads:
				var mask: BitMap = load("res://meshes/road_mask.res")
				var pixels := mask.convert_to_image()
				pixels.generate_mipmaps()
				roads = ImageTexture.create_from_image(pixels)
		KEY_MINUS, KEY_KP_SUBTRACT, KEY_EQUAL, KEY_PLUS, KEY_KP_ADD:
			sensitivity_steps = clampi(sensitivity_steps + (-1 if key in [KEY_MINUS,KEY_KP_SUBTRACT] else 1),1,16)
			city.sensitivity = deg_to_rad(.07*sensitivity_steps)
			message("Mouse   %.2f° / pixel" % (.07*sensitivity_steps))
		KEY_SPACE:
			if not city.driving and not city.body.visible and city.walker.position.y <= city.ground(city.walker.position)+.151:
				city.jump_velocity = 5.4
		KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7, KEY_8, KEY_9:
			doors.leave()
			start_key=key
			car_view=0
			city.suspension.reset_pending=true
			switch_map(key in [KEY_3,KEY_4,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9])
			city.body.hide()
			city.stride.reset()
			city.walker.transform = home
			city.walker.velocity = Vector3.ZERO
			city.jump_velocity = 0
			city.camera.transform = start_view
			city.yaw = city.camera.rotation.y
			city.pitch = city.camera.rotation.x
			city.block.parked.transform = parking
			city.block.parked.velocity = Vector3.ZERO
			city.block.driver_speed = 0
			city.block.steer = 0
			city.block.driven = false
			city.driving = false
			map_open = false
			checkpoint = -1
			message("Fifth Avenue")
			if wide:
				var point:Vector3=bay.points[170 if key==KEY_5 else (112 if key==KEY_6 else 6)]
				var facing:=PI/2 if key in [KEY_3,KEY_4] else 0.
				match key:
					KEY_7:
						point=Vector3(1392,0,-3620)
						facing=PI/2
					KEY_8:
						point=Vector3(-412,0,677)
						facing=PI
					KEY_9:
						point=Vector3(607,0,290)
						facing=-PI/2
				city.block.parked.position=point+Vector3.UP*.09
				city.block.parked.rotation.y=facing
				city.walker.position=point+Vector3.UP*.15+city.block.parked.basis*Vector3(2.6,0,2.7)
				city.camera.position=city.walker.position+Vector3.UP*1.7
				city.camera.look_at(point-city.block.parked.basis.z*7+Vector3.UP*1.45)
				city.yaw=city.camera.rotation.y
				city.pitch=city.camera.rotation.x
				var names:={KEY_5:"Central Park",KEY_6:"Fifth Avenue • Bay",KEY_7:"Queens",KEY_8:"Blackwater",KEY_9:"Fort Halcyon"}
				message(names.get(key,"Brooklyn Bridge"))
			probe.position=city.block.parked.position+Vector3.UP*7
			if key in [KEY_2,KEY_4]:
				city.interact()
				checkpoint = 0
				remaining = 215
				message("Coastal Circuit    /    M  Route" if wide else "Midtown Circuit    /    Follow the gold markers")

func world(point: Vector2) -> Vector3:
	return city.block.to_global(Vector3(point.x,1.5,point.y))

func flat(p: Vector3) -> Vector2:
	return Vector2(p.x,p.z)

func _process(dt: float) -> void:
	visible = city.hud_visible
	notice_time -= dt
	if checkpoint >= 0:
		remaining -= dt
		if remaining <= 0:
			checkpoint = -1
			message("Time up    /    4   Retry" if wide else "Time up    /    2   Retry")
		elif city.driving and flat(city.block.parked.global_position).distance_to(flat(world(route[checkpoint]))) < (17 if wide else 10):
			checkpoint += 1
			if checkpoint == route.size():
				checkpoint = -1
				cash += 650
				message("Circuit complete    /    %.1f s    /    +$650" % (215-remaining))
	if visible: queue_redraw()

func label(pos: Vector2, value: String, color := Color.WHITE, font_size := 14) -> void:
	draw_string(ThemeDB.fallback_font,pos,value,HORIZONTAL_ALIGNMENT_LEFT,-1,font_size,color)

func _draw() -> void:
	var car := flat(city.block.parked.global_position)
	var player := car if city.driving else flat(city.camera.global_position)
	var mode := "FREECAM" if city.body.visible else ("DRIVE" if city.driving else "WALK")
	var status := "E   Enter car" if city.can_enter_car else "Shift   Sprint"
	if doors.inside: status="I   Exit to street"
	elif doors.walk_in: status="I   Enter building"
	elif city.body.visible: status = "Q / E    Altitude"
	elif city.driving:
		status = "%02d mph   J  %s" % [roundi(absf(city.block.driver_speed)/city.METRES_PER_SECOND_PER_MPH),city.suspension.MODES[city.suspension.mode]]
	draw_rect(Rect2(18,18,245,67),PANEL)
	draw_rect(Rect2(18,18,3,67),ICE)
	label(Vector2(34,43),("KESTREL BAY" if wide else "MIDTOWN")+"    /    "+mode,ICE)
	label(Vector2(34,70),status)
	label(Vector2(187,70),"$%d" % cash,GOLD)
	var info := "R  "+("Rain" if rain.visible else "Clear")+"     O  AO "+("on" if env.ssao_enabled else "off")+"     ±  Look     F  Fly     M  Map     1  Reset     2  Race     H  Hide"
	if doors.inside:
		info="WASD  Walk      Mouse  Look      I  Exit to street      N  Time      H  Hide"
	elif city.driving:
		info+="     C  View"
	elif not city.body.visible:
		info+="     I  Interior"
	draw_rect(Rect2(18,size.y-49,796,32),PANEL)
	if not doors.inside: info+="     N  Time     3  Full city"
	label(Vector2(31,size.y-28),info,Color.WHITE,13)
	if map_open or (wide and not city.driving and not city.body.visible and not doors.inside):
		draw_rect(Rect2(18,size.y-84,740,32),PANEL)
		label(Vector2(31,size.y-63),"1   Fifth Avenue      2   Midtown Circuit      3   Brooklyn      4   Coastal Circuit      5   Central Park      6   Bay Midtown",ICE,13)
	if notice_time>0 and not map_open:
		draw_rect(Rect2(18,91,350,32),PANEL)
		label(Vector2(32,112),notice,GOLD)
	if checkpoint >= 0:
		draw_rect(Rect2(size.x-232,18,214,44),PANEL)
		label(Vector2(size.x-217,46),"GATE  %d / %d      %03d s" % [checkpoint+1,route.size(),ceili(remaining)],GOLD,16)
		var goal := world(route[checkpoint])
		var target: Vector2 = city.camera.unproject_position(goal)
		if city.camera.is_position_behind(goal):
			target = Vector2(0 if city.camera.to_local(goal).x<0 else size.x,size.y*.5)
		target = target.clamp(Vector2(48,90),size-Vector2(48,110))
		draw_arc(target,15,0,TAU,36,GOLD,4,true)
		draw_rect(Rect2(target+Vector2(-34,22),Vector2(68,25)),PANEL)
		label(target+Vector2(-24,40),"%d m" % player.distance_to(flat(goal)),GOLD)
	if map_open:
		var scale_m := minf(size.x*.85/2700.,(size.y-238)/3000.)
		var center := size*.5
		if wide:
			var ratio:float=(size.y-245)/5550.
			var origin:=center+Vector2(110,1750)*ratio
			draw_rect(Rect2(center-Vector2(210,(size.y-210)*.5),Vector2(420,size.y-210)),PANEL)
			bay.map_draw(self,origin,ratio,checkpoint)
			draw_circle(origin+car*ratio,7,GOLD)
			draw_circle(origin+player*ratio,4,ICE)
			label(center+Vector2(-195,-100),"6  Manhattan",ICE,13)
			label(center+Vector2(105,-65),"7  Queens",ICE,13)
			label(center+Vector2(105,90),"3  Brooklyn",ICE,13)
			label(center+Vector2(-148,193),"8  Blackwater",ICE,13)
			label(center+Vector2(102,169),"9  Fort Halcyon",ICE,13)
			return
		var bounds := Rect2(center-Vector2(1350,1500)*scale_m,Vector2(2700,3000)*scale_m)
		draw_rect(bounds.grow_individual(8,8,8,37),PANEL)
		draw_texture_rect(roads,bounds,false,Color("#66889c"))
		if checkpoint>=0:
			var previous := center+car*scale_m
			for i in range(checkpoint,ROUTE.size()):
				var next := center+flat(world(ROUTE[i]))*scale_m
				draw_line(previous,next,GOLD,2,true)
				previous = next
			draw_circle(center+flat(world(ROUTE[checkpoint]))*scale_m,4,GOLD)
		draw_circle(center+car*scale_m,7,GOLD)
		draw_circle(center+player*scale_m,4,ICE)
		label(Vector2(bounds.position.x,bounds.end.y+26),"●  You",ICE)
		label(Vector2(bounds.position.x+84,bounds.end.y+26),"●  Sedan",GOLD)
