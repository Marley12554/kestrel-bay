extends Node3D

func plant(park: bool) -> void:
	var rng:=RandomNumberGenerator.new()
	rng.seed=385
	var crown:=SurfaceTool.new()
	crown.begin(Mesh.PRIMITIVE_TRIANGLES)
	var wood:=CylinderMesh.new()
	wood.top_radius=.06
	wood.bottom_radius=.23
	wood.height=5.
	var bark:=StandardMaterial3D.new()
	bark.albedo_color=Color("#473532")
	wood.material=bark
	var trunks: Array[Transform3D]=[]
	var tops: Array[Transform3D]=[]
	var stones: Array[Transform3D]=[]
	var branches: Array[Transform3D]=[]
	for cluster in 27:
		var angle:=cluster*2.4
		var pivot:=Vector3(cos(angle),0,sin(angle))*(1.8-.045*cluster)+Vector3.UP*(4.25+cluster*.148+rng.randf_range(-.4,.4))
		var limb:=pivot-Vector3.UP*2.6
		var rot:=Basis.looking_at(limb)*Basis(Vector3.RIGHT,-PI/2)
		branches.append(Transform3D(rot.scaled_local(Vector3(.22,limb.length()/5,.22)),pivot-limb*.5))
		for i in 145:
			var norm:=Vector3(rng.randfn(),rng.randfn(),rng.randfn()).normalized()
			var p:=pivot+norm*rng.randf_range(.28,1.21)
			var axis:=norm.cross(Vector3.UP).normalized()*rng.randf_range(.08,.18)
			var side:=norm.cross(axis)*.47
			crown.set_color(Color("#122c28").lerp(Color("#64863a"),rng.randf()*.71).srgb_to_linear())
			crown.set_normal(norm)
			for v in [axis,side,-axis,axis,-axis,-side]: crown.add_vertex(p+v)
	var leaves:=crown.commit()
	var mat:=ShaderMaterial.new()
	mat.shader=preload("res://night/leaves.gdshader")
	leaves.surface_set_material(0,mat)
	var sites:Array[Vector3]=[]
	if park:
		for i in 154:
			var z:=rng.randf_range(-3500,-2720)
			sites.append(Vector3(-1212-(z+2705)*.085+rng.randf_range(3,245),0,z))
		for i in 16: sites.append(Vector3(-1197+i*14,0,-2709))
		for i in 22:
			stones.append(Transform3D(Basis(Vector3.UP,i*2.5).scaled(Vector3.ONE*rng.randf_range(1.,2.7)),Vector3(-1203+i*11,0,-2712-rng.randf()*7)))
		for i in 13:
			stones.append(Transform3D(Basis(Vector3.UP,i).scaled(Vector3.ONE*3),Vector3(-168+i*.44,-1.1,76+i*2)))
	else:
		for z in [-18.,4.,20.,-72.,-90.]:
			sites.append(Vector3(91.6,.1,z))
			sites.append(Vector3(70.4,.1,z+4))
		for x in [-170.,-140.,-110.,-80.,-50.,-20.,10.,40.]: sites.append(Vector3(x,0,-36))
	var limbs:Array[Transform3D]=[]
	for pos in sites:
		var frame:=Transform3D(Basis(Vector3.UP,rng.randf()*TAU).scaled(Vector3.ONE*rng.randf_range(.76,1.13)),pos)
		trunks.append(frame.translated_local(Vector3.UP*2.5))
		tops.append(frame)
		for branch in branches: limbs.append(frame*branch)
	instances(wood,trunks,900)
	instances(wood,limbs,185)
	instances(leaves,tops,850)
	if park:
		var rock=preload("res://night/boulder_01/boulder_01_1k.gltf").instantiate()
		var model:MeshInstance3D=rock.find_children("*","MeshInstance3D",true,false)[0]
		for t in stones:
			var stone:=MeshInstance3D.new()
			stone.mesh=model.mesh
			stone.transform=t
			stone.visibility_range_end=170
			add_child(stone)
		rock.free()

func instances(source: Mesh, transforms: Array[Transform3D], distance: float) -> void:
	var batches:={}
	for t in transforms:
		var id:=Vector2i(floori(t.origin.x/110),floori(t.origin.z/120))
		if not batches.has(id): batches[id]=[]
		batches[id].append(t)
	for batch in batches.values():
		var multi:=MultiMesh.new()
		multi.transform_format=MultiMesh.TRANSFORM_3D
		multi.mesh=source
		multi.instance_count=batch.size()
		for i in batch.size(): multi.set_instance_transform(i,batch[i])
		var node:=MultiMeshInstance3D.new()
		node.multimesh=multi
		node.visibility_range_end=distance
		add_child(node)
