extends Node3D

var city
var hud
var inside:=false
var entrance:=Transform3D.IDENTITY
var active:Node3D
var rooms:={}
var last_check:=Vector3.INF
var origin:Transform3D
var look:Vector2
var restore_mask:int
var kind:=0
var destinations:=[]
var current_map:=false
var walk_in:=false

func setup(game,overlay) -> void:
	city=game
	hud=overlay
	list_doors()
	select_nearest(city.walker.position)

func list_doors() -> void:
	destinations.clear()
	current_map=hud.wide
	if current_map:
		for p in hud.bay.data.parcels:
			var door:=Vector3(p.x,0,p.z+p.d*p.face*.5)
			var style:=1 if p.style in ["stores","coffee"] else 2
			if p.tier=="empire": style=0
			destinations.append([Transform3D(Basis(Vector3.UP,0. if p.face==1 else PI),door),style])
	else:
		destinations.append([city.block.transform*Transform3D(Basis(Vector3.UP,PI/2),Vector3(66.18,0,0)),0])
		destinations.append([city.block.transform*Transform3D(Basis(Vector3.UP,PI),Vector3(-64,0,-30.68)),1])
	last_check=Vector3.INF

func select_nearest(point:Vector3) -> void:
	if hud.wide!=current_map: list_doors()
	last_check=point
	var best:=INF
	var selected:Transform3D
	for item in destinations:
		var dist:=point.distance_squared_to(item[0].origin)
		if dist<best:
			best=dist
			selected=item[0]
			kind=item[1]
	if active and selected==entrance: return
	entrance=selected
	if active:
		active.hide()
		active.solids.collision_layer=0
	if not rooms.has(kind):
		var suite:=preload("res://architecture/suite.gd").new()
		add_child(suite)
		suite.build(kind)
		rooms[kind]=suite
	active=rooms[kind]
	active.transform=entrance
	active.solids.collision_layer=8
	active.show()
	var surfaces=hud.surfaces.duplicate()
	surfaces.append(city.get_node("Survey/Architecture").trim)
	if hud.bay: surfaces.append(hud.bay.trim.trim)
	for m in surfaces:
		m.set_shader_parameter("room_visible",true)
		m.set_shader_parameter("room_inverse",Projection(entrance.affine_inverse()))

func _process(_dt:float) -> void:
	if inside: return
	var eye:Vector3=city.camera.position
	if current_map!=hud.wide or eye.distance_squared_to(last_check)>100.: select_nearest(eye)
	walk_in=not city.driving and not city.body.visible and eye.distance_to(entrance.origin)<5.

func visit() -> void:
	if inside:
		leave()
		return
	if city.body.visible or city.driving: return
	select_nearest(city.walker.position)
	origin=city.walker.transform
	look=Vector2(city.pitch,city.yaw)
	restore_mask=city.walker.collision_mask
	city.walker.collision_mask=8
	inside=true
	hud.map_open=false
	city.walker.position=entrance*Vector3(0,.15,-1.18)
	aim(-.045,entrance.basis.get_euler().y)
	hud.message(["Fifth Avenue lobby","Copper Kettle","Harbor House"][kind])
	hud.rain.hide()

func leave() -> void:
	if not inside: return
	inside=false
	city.walker.collision_mask=restore_mask
	city.walker.transform=origin
	aim(look.x,look.y)
	hud.rain.visible=hud.wet
	hud.notice_time=0.
	last_check=Vector3.INF

func aim(pitch:float,yaw:float) -> void:
	city.stride.reset()
	city.walker.velocity=Vector3.ZERO
	city.jump_velocity=0.
	city.yaw=yaw
	city.pitch=pitch
	city.camera.rotation=Vector3(pitch,yaw,0.)
	city.camera.position=city.walker.position+Vector3.UP*city.MIN_HEIGHT
