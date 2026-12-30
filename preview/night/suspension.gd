extends Node3D

# Axle centers measured after scaling and orienting the imported sedan in metres.
const RADIUS := .345
const WHEELBASE := 2.872
const CENTERS := [Vector3(-.79755,RADIUS,-1.481),Vector3(.79874,RADIUS,-1.481),
	Vector3(-.80616,RADIUS,1.39117),Vector3(.80584,RADIUS,1.39117)]
const MODES := ["Auto","Lift","Low"]
var city
var car: CharacterBody3D
var chassis := Node3D.new()
var hubs: Array[Node3D]=[]
var rotors: Array[Node3D]=[]
var shadow: MeshInstance3D
var tiles: Array[MeshInstance3D]=[]
var surfaces := {}
var mode := 0
var pressure_height := .022
var springs := Vector4.ZERO
var rates := Vector4.ZERO
var last_pose: Transform3D
var last_speed := 0.
var reset_pending := true

func setup(game, model: Node3D) -> void:
	city=game
	car=get_parent()
	chassis.name="SprungBody"
	add_child(chassis)
	model.reparent(chassis,false)
	for tile in city.get_node("Survey").find_children("*","MeshInstance3D",true,false):
		tiles.append(tile)
	for i in 4:
		var hub:=Node3D.new()
		hub.name=["FrontLeft","FrontRight","RearLeft","RearRight"][i]
		hub.position=CENTERS[i]
		add_child(hub)
		hubs.append(hub)
		var rotor:=Node3D.new()
		hub.add_child(rotor)
		rotors.append(rotor)
		var patch:=contact(Vector2(.39,.51),.85)
		hub.add_child(patch)
		patch.position.y=-RADIUS+.007
	shadow=contact(Vector2(2.5,5.14),.69)
	add_child(shadow)
	for panel:MeshInstance3D in model.find_children("*","MeshInstance3D",true,false):
		if panel.name in ["Object_13","Object_15","Object_19"]:
			separate(panel)
	update_pose(0.)

func contact(size:Vector2,opacity:float) -> MeshInstance3D:
	var patch:=MeshInstance3D.new()
	var plane:=PlaneMesh.new()
	plane.size=size
	var material:=ShaderMaterial.new()
	material.shader=preload("res://night/contact.gdshader")
	material.set_shader_parameter("opacity",opacity)
	plane.material=material
	patch.mesh=plane
	patch.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	return patch

# The GLB packs all four wheels into one surface per material, and shares
# the inner rim material with bodywork. Partition whole triangles, keeping
# vertex normals, UVs, tangents and materials from the original asset.
func separate(panel: MeshInstance3D) -> void:
	var frame:=global_transform.affine_inverse()*panel.global_transform
	var arrays:=panel.mesh.surface_get_arrays(0)
	var source:Material=panel.mesh.surface_get_material(0)
	var groups:=[PackedInt32Array(),PackedInt32Array(),PackedInt32Array(),PackedInt32Array(),PackedInt32Array()]
	var indices:PackedInt32Array=arrays[Mesh.ARRAY_INDEX]
	var vertices:PackedVector3Array=arrays[Mesh.ARRAY_VERTEX]
	var parts:=PackedByteArray()
	for v in vertices:
		var p:=frame*v
		var wheel:=int(p.x>0)+2*int(p.z>0)
		var d:Vector3=p-CENTERS[wheel]
		if panel.name=="Object_13" and (absf(d.x)>.15 or d.y*d.y+d.z*d.z>.282*.282):
			wheel=4
		parts.append(wheel)
	for i in range(0,indices.size(),3):
		var group:=parts[indices[i]]
		if parts[indices[i+1]]!=group or parts[indices[i+2]]!=group: group=4
		for j in 3: groups[group].append(indices[i+j])
	for i in 5:
		if groups[i].is_empty(): continue
		arrays[Mesh.ARRAY_INDEX]=groups[i]
		var mesh:=ArrayMesh.new()
		mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES,arrays)
		mesh.surface_set_material(0,source)
		if i==4:
			panel.mesh=mesh
		else:
			var piece:=MeshInstance3D.new()
			piece.mesh=mesh
			piece.transform=frame.translated(-CENTERS[i])
			rotors[i].add_child(piece)
	if groups[4].is_empty(): panel.hide()

func surface_y(position_world: Vector3) -> float:
	var from:=position_world+Vector3.UP*.48
	var to:=position_world-Vector3.UP*.55
	if city.extras and city.extras.wide:
		var bay=city.extras.bay
		var hit:Dictionary=bay.tire_surface.intersect_segment(from,to)
		return hit.position.y if hit else 0.
	var level:=-.02
	for tile in tiles:
		var a:=tile.to_local(from)
		var b:=tile.to_local(to)
		if not tile.get_aabb().grow(.001).intersects_segment(a,b): continue
		if not surfaces.has(tile): surfaces[tile]=tile.mesh.generate_triangle_mesh()
		var hit:Dictionary=surfaces[tile].intersect_segment(a,b)
		if hit: level=maxf(level,tile.to_global(hit.position).y)
	return level

func _physics_process(dt:float) -> void:
	update_pose(dt)

func update_pose(dt:float) -> void:
	var pose:=car.global_transform
	var change:=pose.origin-last_pose.origin
	var reset:=reset_pending or change.length()>3.
	var speed:float=city.block.driver_speed
	var steer:float=city.block.steer if city.driving else 0.
	var curvature:=tan(steer)/2.65
	var travel:=0. if reset else change.dot(-pose.basis.z)
	var acceleration:=0. if reset else clampf((speed-last_speed)/maxf(dt,.001),-13.,9.)
	var lateral:=clampf(speed*speed*curvature,-10.,10.)
	var levels:=Vector4.ZERO
	for i in 4:
		var p:Vector3=CENTERS[i]
		levels[i]=surface_y(pose*Vector3(p.x,0,p.z))-pose.origin.y
	var front:=(levels.x+levels.y)*.5
	var rear:=(levels.z+levels.w)*.5
	var pitch:=atan2(front-rear,WHEELBASE)
	var bank:=atan2((levels.y+levels.w-levels.x-levels.z)*.5,1.605)
	var road_frame:=Basis.from_euler(Vector3(pitch,0,bank))
	shadow.basis=road_frame
	shadow.position.y=(front+rear)*.5+.009
	# Slow air-height adjustment, fast damped response to load transfer.
	var target:=.022-.031*smoothstep(12.,36.,absf(speed))
	if mode==1: target=.085
	if mode==2: target=-.012
	pressure_height=target if reset else move_toward(pressure_height,target,dt*.085)
	for i in 4:
		var p:Vector3=CENTERS[i]
		var side_speed:=1.-p.x*curvature
		var yaw:float=-atan2(tan(steer),side_speed) if i<2 else 0.
		hubs[i].basis=road_frame*Basis(Vector3.UP,yaw)
		hubs[i].position.y=levels[i]+RADIUS*road_frame.y.y
		rotors[i].rotate_x(-travel*side_speed/(RADIUS*cos(yaw)))
		var load_shift:float=clampf(-p.z*acceleration*.0019-p.x*lateral*.003,-.036,.036)
		var desired:float=levels[i]+pressure_height+load_shift
		if reset:
			springs[i]=desired
			rates[i]=0.
		else:
			rates[i]+=((desired-springs[i])*214.-rates[i]*22.)*dt
			springs[i]+=rates[i]*dt
	var lift:=(springs.x+springs.y+springs.z+springs.w)*.25
	var tilt:=atan2((springs.x+springs.y-springs.z-springs.w)*.5,WHEELBASE)
	var lean:=atan2((springs.y+springs.w-springs.x-springs.z)*.5,1.605)
	chassis.rotation=Vector3(tilt,0,lean)
	chassis.position=Vector3.UP*(RADIUS+lift)-chassis.basis.y*RADIUS
	last_pose=pose
	last_speed=speed
	reset_pending=false
