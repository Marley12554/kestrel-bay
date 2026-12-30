extends Node3D

# Coordinates are the original Kestrel Bay road graph, with the sidewalk at zero.
const DATA = preload("res://night/new_york.json")
const SEA := -2.6
const PALETTE := ["b0a38a","8f6654","7b8b90","a18c7d","737e80","967361","bbb5a4","a3a49a","716e69","9d8376"]
const COAST := [Vector2(-1046.3,65),Vector2(-895,-1375),Vector2(125,65)]
var points := PackedVector3Array()
var islands: Array[PackedVector2Array] = []
var bridges := []
var lamps := PackedVector3Array()
var batches := {}
var boxes := BoxMesh.new()
var land_mat := StandardMaterial3D.new()
var solid := StaticBody3D.new()
var walls := PackedVector3Array()
var water
var tire_surface:=TriangleMesh.new()
var tire_faces:=PackedVector3Array()
var roads: ShaderMaterial
var facade: ShaderMaterial
var trim:=preload("res://architecture/mouldings.gd").new()
var data: Dictionary
var routes: Array = []

func setup(street: ShaderMaterial, glow: Material, city) -> void:
	add_child(trim)
	data = DATA.data
	roads = street.duplicate()
	roads.set_shader_parameter("bay_road",true)
	facade = street.duplicate()
	facade.set_shader_parameter("bay_wall",true)
	land_mat.vertex_color_use_as_albedo = true
	land_mat.cull_mode = BaseMaterial3D.CULL_DISABLED
	var graph := AStar3D.new()
	for p in data.nodes:
		var v := Vector3(p[0],p[1]-2.6,p[2])
		graph.add_point(points.size(),v)
		points.append(v)
	for island in data.land:
		islands.append(polygon(island[1],0,Color("#807b72")))
	polygon(data.parks[0][1],.035,Color("#285135"))
	for parcel in data.parcels:
		building(parcel,glow)
	for edge in data.roads:
		graph.connect_points(edge[0],edge[1])
		road(points[edge[0]],points[edge[1]],edge[2],edge[4]=="bridge",glow)
	for pair in [[6,35],[35,107],[107,444]]:
		routes.append(graph.get_point_path(pair[0],pair[1]))
	var last_leg:PackedVector3Array=routes[2]
	last_leg.append_array(graph.get_point_path(444,9).slice(1))
	routes[2]=last_leg
	suspension(Vector3(-690,16.4,65),Vector3(-398,16.4,65),glow)
	suspension(points[444],points[446],glow)
	# Runway at the airstrip marker and the island's service road.
	beam(Vector3(781,.025,400),Vector3(1181,.025,400),31,.06,Color("#323538"),roads)
	for x in range(790,1180,16):
		put(Vector3(x,.08,400),Vector3(8,.025,.36),Color.WHITE)
		for side in [-15,15]: put(Vector3(x,.19,400+side),Vector3(.3,.25,.3),Color.WHITE,glow)
	road(Vector3(-412,0,645),Vector3(-412,0,813),13,false,glow)
	tire_surface.create_from_faces(tire_faces)
	tire_faces.clear()
	flush()
	var shell := ConcavePolygonShape3D.new()
	shell.backface_collision = true
	shell.set_faces(walls)
	var collider := CollisionShape3D.new()
	collider.shape = shell
	solid.add_child(collider)
	solid.collision_layer = 4
	add_child(solid)
	walls.clear()
	var park := preload("res://night/trees.gd").new()
	add_child(park)
	park.plant(true)
	water = preload("res://night/river.gd").new()
	add_child(water)
	water.setup(city)
	print("Bay | ",data.roads.size()," streets | ",data.parcels.size()," parcels | ",bridges.size()," bridge spans")

func polygon(raw: Array, h: float, color: Color) -> PackedVector2Array:
	var path := PackedVector2Array()
	for p in raw: path.append(Vector2(p[0],p[1]))
	var indices := Geometry2D.triangulate_polygon(path)
	assert(indices.size()>0)
	var surface := SurfaceTool.new()
	surface.begin(Mesh.PRIMITIVE_TRIANGLES)
	surface.set_color(color)
	surface.set_normal(Vector3.UP)
	for i in indices:
		var p := path[i]
		surface.add_vertex(Vector3(p.x,h,p.y))
		if h>0: tire_faces.append(Vector3(p.x,h,p.y))
	var ground := MeshInstance3D.new()
	ground.mesh = surface.commit()
	ground.material_override = land_mat
	ground.layers = 2
	add_child(ground)
	if h==0:
		for i in path.size():
			var a := path[i-1]
			var b := path[i]
			beam(Vector3(a.x,SEA*.5,a.y),Vector3(b.x,SEA*.5,b.y),.4,-SEA,Color("#625d56"))
	return path

func put(p: Vector3, size: Vector3, tint: Color, mat: Material=null, rotation:=Basis.IDENTITY) -> void:
	if mat==null: mat=land_mat
	var cell := Vector2i(floori(p.x/420),floori(p.z/420))
	if not batches.has(mat): batches[mat]={}
	if not batches[mat].has(cell): batches[mat][cell]=[]
	var frame:=Transform3D(rotation.scaled_local(size),p)
	batches[mat][cell].append([frame,tint])
	if mat==roads:
		for corner in [Vector3(-.5,.5,-.5),Vector3(.5,.5,-.5),Vector3(.5,.5,.5),
				Vector3(.5,.5,.5),Vector3(-.5,.5,.5),Vector3(-.5,.5,-.5)]:
			tire_faces.append(frame*corner)

func beam(a: Vector3,b: Vector3,w: float,h: float,tint: Color,mat: Material=null) -> void:
	var length := a.distance_to(b)
	if length<.001: return
	var axes := Basis.looking_at(b-a,Vector3.UP if absf(b.y-a.y)<length*.999 else Vector3.RIGHT)
	put((a+b)*.5,Vector3(w,h,length+.03),tint,mat,axes)

func flush() -> void:
	for mat in batches:
		for group in batches[mat].values():
			var multi := MultiMesh.new()
			multi.transform_format = MultiMesh.TRANSFORM_3D
			multi.use_colors = true
			multi.mesh = boxes
			multi.instance_count = group.size()
			for i in group.size():
				multi.set_instance_transform(i,group[i][0])
				multi.set_instance_color(i,group[i][1])
			var node := MultiMeshInstance3D.new()
			node.multimesh = multi
			node.material_override = mat
			if mat==roads: node.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
			add_child(node)
	batches.clear()

func wall(a: Vector3,b: Vector3,h: float) -> void:
	var up := Vector3.UP*h
	walls.append_array(PackedVector3Array([a,b,b+up,b+up,a+up,a]))

func building(p: Dictionary,glow: Material) -> void:
	var center := Vector3(p.x,0,p.z)
	var color := Color(PALETTE[int(p.seed)%10])
	var height: float = 3.8*p.floors
	var curtain:bool=p.tier=="needle" or (p.style=="office" and p.floors>=5) or (p.floors>=19 and p.tier!="empire" and p.style!="deco" and int(p.seed)%3!=0)
	if curtain: color=Color("#315f86")
	var steps := [[1.,1.]]
	if p.tier=="empire": steps=[[.12,1.],[.25,.84],[.56,.69],[.85,.56],[1.,.42]]
	elif p.tier=="needle": steps=[[.17,1.],[.34,.925],[.5,.85],[.67,.775],[.84,.7],[1.,.625]]
	elif p.floors>=26 and not curtain: steps=[[.32,1.],[.62,.87],[.82,.72],[.94,.57],[1.,.4]]
	elif p.floors>=24: steps=[[.21,1.],[.82,.8],[1.,.69]]
	elif p.floors>=14: steps=[[.53,1.],[.83,.84],[1.,.66]]
	elif p.floors>=9 and p.style=="deco": steps=[[.76,1.],[1.,.73]]
	var last := 0.
	for tier in steps:
		var top:float=height if tier[0]==1. else roundf(p.floors*tier[0])*3.8
		var size:=Vector3(p.w*tier[1],top-last,p.d*tier[1])
		put(center+Vector3.UP*(top+last)*.5,size,color,facade)
		trim.tier(center+Vector3.UP*last,size,p.face,curtain)
		put(center+Vector3.UP*top,Vector3(size.x+.38,.32,size.z+.38),Color("#263c4a") if curtain else Color("#c0b8ac"))
		last=top
	if p.tier in ["empire","needle"]:
		for i in 5:
			put(center+Vector3.UP*(height+4*i+2),Vector3(12-2*i,4,12-2*i),Color("#a3d6ff"),glow)
		put(center+Vector3.UP*(height+40),Vector3(.9,42,.9),Color("#ebe1ce"))
		put(center+Vector3.UP*(height+61),Vector3.ONE*1.6,Color.RED,glow)
	else:
		put(center+Vector3.UP*(height+1),Vector3(p.w*.23,2,p.d*.18),Color("#545d61"))
	var half_x:Vector3 = Vector3.RIGHT*p.w*.5
	var half_z:Vector3 = Vector3.BACK*p.d*.5
	for sign_x in [-1.,1.]:
		wall(center+half_x*sign_x-half_z,center+half_x*sign_x+half_z,height)
		wall(center+half_z*sign_x-half_x,center+half_z*sign_x+half_x,height)

func road(a: Vector3,b: Vector3,width: float,bridge: bool,glow: Material) -> void:
	var dir := (b-a).normalized()
	var side := dir.cross(Vector3.UP).normalized()
	var length := a.distance_to(b)
	var pad := .15 if bridge else width*.45
	var depth := .68 if bridge else .052
	var offset := Vector3.UP*(.06-depth*.5)
	beam(a-dir*pad+offset,b+dir*pad+offset,width,depth,Color("#303740"),roads)
	if bridge: bridges.append([Vector2(a.x,a.z),Vector2(b.x,b.z),width*.5,a.y,b.y])
	for s: float in [-1.,1.]:
		if length>15:
			var stripe := side*s*.16+Vector3.UP*.079
			beam(a+dir*7+stripe,b-dir*7+stripe,.115,.018,Color("#ffd581"))
			stripe=side*s*(width*.5-.42)+Vector3.UP*.084
			beam(a+dir*7+stripe,b-dir*7+stripe,.16,.015,Color("#f0efe8"))
		if bridge:
			var rail := side*s*width*.5
			# Leave the width of a junction open at each approach.
			var entry:=a+rail+dir*(10. if a.y<.01 else 0.)
			var exit:=b+rail-dir*(10. if b.y<.01 else 0.)
			beam(entry+Vector3.UP*.58,exit+Vector3.UP*.58,.26,1.16,Color("#74838a"))
			wall(entry,exit,2.1)
	if not bridge and length>32:
		for j in range(1,int(width),2):
			put(a+dir*10+side*(j-width*.5)+Vector3.UP*.105,Vector3(.84,.018,3.15),Color("#e5e0d4"),land_mat,Basis.looking_at(dir))
	var count := maxi(1,roundi(length/42.))
	for i in count:
		var pole := a.lerp(b,(i+.5)/count)+side*(width*.5+.24)*(-1 if i%2 else 1)
		put(pole+Vector3.UP*3.7,Vector3(.15,7.4,.15),Color("#47515d"))
		lamps.append(pole+Vector3.UP*7.4)
		put(lamps[-1],Vector3(.84,.42,.84),Color("#ffbc6a"),glow)

func suspension(a: Vector3,b: Vector3,glow: Material) -> void:
	var side := (b-a).normalized().cross(Vector3.UP).normalized()
	for end: Vector3 in [a,b]:
		for s: float in [-1.,1.]:
			var foot := end+side*s*10.6
			put(Vector3(foot.x,foot.y*.5+23,foot.z),Vector3(5,foot.y+54,8),Color("#938a7e"))
			put(foot+Vector3.UP*50,Vector3(4,.8,6),Color("#ff6437"),glow)
		for y in [22,43,48]:
			beam(end-side*11+Vector3.UP*y,end+side*11+Vector3.UP*y,4,2.6,Color("#b0aa9a"))
	for s: float in [-1.,1.]:
		var last := a+side*s*9+Vector3.UP*48
		for i in range(1,49):
			var t := i/48.
			var bottom := a.lerp(b,t)+side*s*9
			var top := bottom+Vector3.UP*(8+160*pow(t-.5,2))
			beam(last,top,.42,.42,Color("#e8c48d"))
			beam(bottom,top,.12,.12,Color("#a8b4b9"))
			put(top,Vector3.ONE*.68,Color("#ffd49a"),glow)
			last=top

# Interpolate the deck profile so driving and walking follow the same slopes.
func floor_at(p: Vector3) -> float:
	var xy:=Vector2(p.x,p.z)
	var best:=INF
	var y:=0.
	for span in bridges:
		var q:=Geometry2D.get_closest_point_to_segment(xy,span[0],span[1])
		var d:=q.distance_to(xy)
		if d<best and d<=span[2]+.5:
			best=d
			y=lerpf(span[3],span[4],q.distance_to(span[0])/span[0].distance_to(span[1]))
	if best<INF: return y
	for island in islands:
		if Geometry2D.is_point_in_polygon(xy,island): return 0.
	return SEA

func map_draw(hud: Control,center: Vector2,ratio: float,gate: int) -> void:
	for island in islands:
		var verts:=PackedVector2Array()
		for p in island: verts.append(center+p*ratio)
		hud.draw_colored_polygon(verts,Color("#263c48"))
	for r in data.roads:
		var a:=points[r[0]]
		var b:=points[r[1]]
		hud.draw_line(center+Vector2(a.x,a.z)*ratio,center+Vector2(b.x,b.z)*ratio,Color("#819ca9"),1.2,true)
	for leg in range(maxi(0,gate),routes.size() if gate>=0 else 0):
		var line:=PackedVector2Array()
		for v in routes[leg]: line.append(center+Vector2(v.x,v.z)*ratio)
		hud.draw_polyline(line,Color("#ffca67"),2.3,true)
	if gate>=0: hud.draw_circle(center+COAST[gate]*ratio,5,Color("#ffca67"))
