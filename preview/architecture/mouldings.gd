extends Node3D

# Cache wall spans, then instance nearby facade details by city block.
# The shader projects its window grid along the same horizontal tangent.
const CELL:=96.
var lots:={}
var visible_cells:={}
var cube:=BoxMesh.new()
var camera:Camera3D
var previous:=Vector2i(9876,0)
var pending: Array[Vector2i]=[]
var trim:=ShaderMaterial.new()
var bay:=false
var crowns:={}
var tower_count:=0
var glazed_count:=0

func _ready() -> void:
	camera=get_viewport().get_camera_3d()
	trim.shader=preload("res://architecture/trim.gdshader")
	cube.material=trim

func key(p:Vector3) -> Vector2i:
	return Vector2i(floori(p.x/CELL),floori(p.z/CELL))

func wall(a:Vector3,b:Vector3,n:Vector3,h:float,door:=false,glazed:=false) -> void:
	var id:=key((a+b)*.5)
	if not lots.has(id): lots[id]=[]
	lots[id].append([a,b,n,h,door,glazed])
	if glazed: glazed_count+=1

func survey(source:Node3D) -> void:
	for tile in source.find_children("*","MeshInstance3D",true,false):
		var frame:Transform3D=tile.global_transform
		for layer in tile.mesh.get_surface_count():
			var arrays:Array=tile.mesh.surface_get_arrays(layer)
			var ids:PackedInt32Array=arrays[Mesh.ARRAY_INDEX]
			var colors:PackedColorArray=arrays[Mesh.ARRAY_COLOR]
			var vertices:PackedVector3Array=arrays[Mesh.ARRAY_VERTEX]
			var normals:PackedVector3Array=arrays[Mesh.ARRAY_NORMAL]
			for i in range(0,ids.size(),3):
				var n:=frame.basis*normals[ids[i]]
				var tint:=colors[ids[i]]
				var glazed:=tint.b>tint.r+.04
				if n.y>.999 and vertices[ids[i]].y>47.:
					roof(tile,frame*vertices[ids[i]],frame*vertices[ids[i+1]],frame*vertices[ids[i+2]],tint,glazed)
				if absf(n.y)>.025: continue
				var a:=frame*vertices[ids[i]]
				var b:=frame*vertices[ids[i+1]]
				var c:=frame*vertices[ids[i+2]]
				if a.y>c.y+.08:
					var tmp:=a
					a=c
					c=tmp
				if b.y>c.y+.08:
					var tmp:=b
					b=c
					c=tmp
				if absf(a.y-b.y)>.08 or c.y-a.y<3. or a.distance_squared_to(b)<16.: continue
				wall(a,b,n.slide(Vector3.UP).normalized(),c.y-a.y,false,glazed)
	crowns.clear()
	print("Midtown | ",tower_count," stepped roofs | ",glazed_count," glazed spans")

# Only add a crown when two triangles share a diagonal and form a flat,
# broad rectangular roof. Preserve existing high landmark silhouettes.
func roof(tile:MeshInstance3D,a:Vector3,b:Vector3,c:Vector3,tint:Color,glazed:bool) -> void:
	if a.y<48. or a.y>185. or absf(a.y-b.y)+absf(a.y-c.y)>.06: return
	for triple in [[a,b,c],[b,c,a],[c,a,b]]:
		var u:Vector3=triple[1]-triple[0]
		var v:Vector3=triple[2]-triple[0]
		if minf(u.length(),v.length())<12. or absf(u.normalized().dot(v.normalized()))>.05: continue
		var center:Vector3=(triple[1]+triple[2])*.5
		if not crowns.has(center):
			crowns[center]=triple[0]
			continue
		if (crowns[center]+triple[0]-center*2.).length()>.54: continue
		var axis:=u.normalized()
		var depth:=axis.cross(Vector3.UP)
		var base:=center-Vector3.UP*.03
		var height:=7.1 if center.y<90. else 14.2
		for scale_factor:float in [.79,.56]:
			var size:=Vector3(u.length()*scale_factor,height,v.length()*scale_factor)
			var piece:=MeshInstance3D.new()
			var shape:=BoxMesh.new()
			shape.size=size
			var mesh:=ArrayMesh.new()
			var arrays:=shape.get_mesh_arrays()
			var colors:=PackedColorArray()
			colors.resize(arrays[Mesh.ARRAY_VERTEX].size())
			colors.fill(tint)
			arrays[Mesh.ARRAY_COLOR]=colors
			mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES,arrays)
			piece.mesh=mesh
			piece.material_override=tile.material_override
			piece.transform=Transform3D(Basis(axis,Vector3.UP,depth),base+Vector3.UP*height*.5)
			add_child(piece)
			for side:float in [-1.,1.]:
				var p:=base+axis*side*size.x*.5
				var offset:=depth*size.z*.5
				wall(p-offset,p+offset,axis*side,height,false,glazed)
				p=base+depth*side*size.z*.5
				offset=axis*size.x*.5
				wall(p-offset,p+offset,depth*side,height,false,glazed)
			base.y+=height
			height*=.5
		tower_count+=1
		break

func tier(center:Vector3,size:Vector3,face:int,glazed:bool) -> void:
	bay=true
	for n:Vector3 in [Vector3.RIGHT,Vector3.LEFT,Vector3.BACK,Vector3.FORWARD]:
		var mid:=center+n*size*.5
		var axis:=Vector3.UP.cross(n)*size*.5
		wall(mid-axis,mid+axis,n,size.y,center.y<.1 and n.z==face,glazed)

func _process(_dt:float) -> void:
	if not is_visible_in_tree() or not camera: return
	var current:=key(camera.global_position)
	if current!=previous:
		previous=current
		pending.clear()
		for id:Vector2i in visible_cells.keys():
			if (id-current).length()>3.8:
				visible_cells[id].queue_free()
				visible_cells.erase(id)
		for x in range(-3,4):
			for y in range(-3,4):
				var id:=current+Vector2i(x,y)
				if lots.has(id) and not visible_cells.has(id) and (id-current).length()<3.6:
					pending.append(id)
		pending.sort_custom(func(a,b):return a.distance_squared_to(current)>b.distance_squared_to(current))
	var start:=Time.get_ticks_usec()
	while not pending.is_empty() and Time.get_ticks_usec()-start<2200:
		var id:Vector2i=pending.pop_back()
		visible_cells[id]=build(lots[id])

func part(data:Array,frame:Transform3D,pos:Vector3,size:Vector3,color:Color) -> void:
	data.append([frame*Transform3D(Basis.from_scale(size),pos),color])

func build(spans:Array) -> MultiMeshInstance3D:
	var parts:=[]
	var bronze:=Color(.135,.098,.076)
	var edge:=Color(.31,.29,.254)
	var metal:=Color(.074,.096,.108)
	for span in spans:
		var a:Vector3=span[0]
		var b:Vector3=span[1]
		var n:Vector3=span[2]
		var h:float=span[3]
		var door:bool=span[4]
		var glass:bool=span[5]
		var axis:=Vector3.UP.cross(n)
		var mid:=(a+b)*.5
		var frame:=Transform3D(Basis(axis,Vector3.UP,n),mid)
		var w:=a.distance_to(b)
		var tint:=edge.lerp(metal,.5+.49*sin(floorf(mid.dot(n)+.5)*8.3))
		if glass:
			var spacing:=1.33
			var start:=mid.dot(axis)
			var col:=ceilf((start-w*.5+.03)/spacing)*spacing-start
			while col<w*.5:
				var bottom:=3.66 if door and absf(col)<4.6 else 0.
				if h>bottom:
					part(parts,frame,Vector3(col,(h+bottom)*.5,.041),Vector3(.057,h-bottom,.11),metal)
				col+=spacing
			var interval:=3.8 if bay else 3.55
			var origin:=0. if bay else .52
			var y:=ceilf((mid.y-origin)/interval)*interval+origin-mid.y
			while y<h:
				if not door or y>3.56:
					part(parts,frame,Vector3(0,y,.035),Vector3(w,.095,.103),metal)
					part(parts,frame,Vector3(0,y+.28,.032),Vector3(w,.039,.075),edge)
				y+=interval
			part(parts,frame,Vector3(0,h-.1,.045),Vector3(w,.2,.18),metal)
			if door: part(parts,frame,Vector3(0,3.65,.88),Vector3(9.4,.18,1.96),metal)
			continue
		part(parts,frame,Vector3(0,h-.17,.13),Vector3(w+.16,.25,.36),tint)
		part(parts,frame,Vector3(0,h-.04,.2),Vector3(w+.24,.09,.56),edge)
		for side:float in [-1.,1.]:
			part(parts,frame,Vector3(side*(w*.5-.12),h*.5,.055),Vector3(.24,h,.21),tint)
		var along:=mid.dot(axis)
		var x:=ceilf((along-w*.5+.35)/2.66)*2.66-along
		while x<w*.5-.25:
			var bottom:=3.65 if door and absf(x)<4.65 else .08
			if h>bottom:
				part(parts,frame,Vector3(x,(h+bottom)*.5,.067),Vector3(.145,h-bottom,.18),tint)
			x+=2.66
		var pitch:=3.8 if bay else 3.55
		var offset:=.47 if bay else .96
		var sill:=ceilf((mid.y-offset)/pitch)*pitch+offset-mid.y
		while sill<h-.41:
			if not door or sill>3.6:
				part(parts,frame,Vector3(0,sill,.067),Vector3(w,.11,.225),tint)
				if sill<12.:
					part(parts,frame,Vector3(0,sill+2.67,.055),Vector3(w,.16,.19),edge)
			sill+=pitch
		if door:
			part(parts,frame,Vector3(0,3.65,.91),Vector3(9.5,.24,2.13),metal)
			part(parts,frame,Vector3(0,3.6,1.982),Vector3(9.54,.07,.042),bronze)
			for side:float in [-1.,1.]:
				part(parts,frame,Vector3(side*4.56,1.8,.16),Vector3(.26,3.6,.39),bronze)
				part(parts,frame,Vector3(side*.78,1.57,.07),Vector3(.075,3.1,.1),metal)
	var multi:=MultiMesh.new()
	multi.transform_format=MultiMesh.TRANSFORM_3D
	multi.use_colors=true
	multi.mesh=cube
	multi.instance_count=parts.size()
	for i in parts.size():
		multi.set_instance_transform(i,parts[i][0])
		multi.set_instance_color(i,parts[i][1])
	var node:=MultiMeshInstance3D.new()
	node.multimesh=multi
	node.visibility_range_end=280
	add_child(node)
	return node
