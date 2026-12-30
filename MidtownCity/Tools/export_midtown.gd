extends SceneTree

# Bake the actual Midtown scene, including the procedural fifth avenue block.
# All mesh coordinates remain in Godot metres until import. Per-instance
# transforms are retained so the renderer can batch parts by district.
var file:FileAccess
var count:=0
var city
var grid:Transform3D
const DEST:="res://../MidtownCity/Content/Bay/Midtown.bin"

func _initialize() -> void:
	run.call_deferred()

func vec(v:Vector3) -> void:
	file.store_float(v.x)
	file.store_float(v.y)
	file.store_float(v.z)

func save_mesh(mesh:Mesh,part:int,frames:Array,tints:Array=[],override:Material=null) -> void:
	if not mesh or frames.is_empty(): return
	for i in mesh.get_surface_count():
		var src:=mesh.surface_get_arrays(i)
		var vertices:PackedVector3Array=src[Mesh.ARRAY_VERTEX]
		if vertices.is_empty(): continue
		var indices:PackedInt32Array=src[Mesh.ARRAY_INDEX] if src[Mesh.ARRAY_INDEX]!=null else PackedInt32Array()
		if indices.is_empty():
			for j in vertices.size(): indices.append(j)
		var mat:=mesh.surface_get_material(i) if not override else override
		var color:=Color(.28,.3,.34)
		var tag:=part
		if mat is StandardMaterial3D:
			color=mat.albedo_color.srgb_to_linear()
			if mat.emission_enabled and part in [2,9]: tag=3
			if tag==3: color=Color(1.,.73,.38)
			if part==4:
				var id:=mat.resource_name.to_lower()
				if id=="ln1mtl" or id=="ln12mtl" or id=="geodoorr2sub31mtl":
					color=Color(.72,.88,1.)
				elif "window" in id: color=Color(.025,.058,.083)
				elif "cockpit" in id or "rimblur" in id: color=Color(.024,.03,.037)
				elif "door" in id: color=Color(.031,.076,.112)
				else: color=Color(.048,.058,.068)
		if part==4 and mat is ShaderMaterial: color=Color(.019,.115,.19)
		if part>=5 and part<=8: color=Color(.012,.014,.018) if mat and "Tire" in mat.resource_name else Color(.12,.14,.17)
		var source_colors=src[Mesh.ARRAY_COLOR] if not tints.size() else null
		var colors:=PackedByteArray()
		if source_colors:
			for c in source_colors:
				colors.append(c.r8)
				colors.append(c.g8)
				colors.append(c.b8)
				colors.append(255)
		file.store_32(tag)
		file.store_32(vertices.size())
		file.store_32(indices.size())
		file.store_32(frames.size())
		file.store_32(colors.size())
		file.store_buffer(vertices.to_byte_array())
		file.store_buffer(src[Mesh.ARRAY_NORMAL].to_byte_array())
		file.store_buffer(indices.to_byte_array())
		file.store_buffer(colors)
		for k in frames.size():
			var tr:Transform3D=frames[k]
			vec(tr.basis.x)
			vec(tr.basis.y)
			vec(tr.basis.z)
			vec(tr.origin)
			var tint:Color=tints[0 if tints.size()==1 else k] if tints.size() else color
			file.store_8(tint.r8)
			file.store_8(tint.g8)
			file.store_8(tint.b8)
			file.store_8(255)
		count+=1

func single(n:MeshInstance3D,part:int,base:Transform3D) -> void:
	if not n.mesh or not n.is_visible_in_tree(): return
	save_mesh(n.mesh,part,[base*n.global_transform],[],n.get_active_material(0))

func group(n:MultiMeshInstance3D,part:int) -> void:
	var frames:=[]
	var colors:=[]
	var mm:=n.multimesh
	if not mm: return
	for j in mm.instance_count:
		frames.append(grid*n.global_transform*mm.get_instance_transform(j))
		if mm.use_colors: colors.append(mm.get_instance_color(j))
	save_mesh(mm.mesh,part,frames,colors,n.material_override)

var street_words:={}
var extra_lenses:=[]
var white_plates:=[]
var arrowheads:=[]
var scan_faces:=[]

func street_text(words:String,tr:Transform3D,size:float) -> void:
	var k=[words,size]
	if not street_words.has(k): street_words[k]=[]
	street_words[k].append(tr)

func blade(at:Vector3,yaw:float,words:String,width:float) -> void:
	var b=city.block
	var plate=Transform3D(Basis(Vector3.UP,yaw),at)
	b.context=plate
	b.part(Vector3.ZERO,Vector3(width,.51,.188),Color("#094637"))
	for k in [-1.,1.]:
		b.part(Vector3(0,.233*k,0),Vector3(width,.022,.193),Color("#c7e5d1"))
		b.part(Vector3((width*.5-.014)*k,0,0),Vector3(.021,.49,.193),Color("#c7e5d1"))
		street_text(words,plate*Transform3D(Basis(Vector3.UP,0 if k>0 else PI),Vector3(0,0,.107*k)),.348)
	b.context=Transform3D.IDENTITY

func intersection(east:float,north:float,num:int,avenue:String) -> void:
	var b=city.block
	var middle=Vector3(east,0,-north)
	var original=avenue=="5 Av" and num==34
	var width=10.85 if avenue!="Madison Av" else 8.25
	var depth=10.65 if num==34 else 6.85

	var iron=Color("#505d62")
	for k in [-1.,1.]:
		var corner=middle+Vector3(width*k,0,depth*k)
		var label=("W " if east+k*width<81 else "E ")+str(num)+" St"
		if not original:
			b.part(corner+Vector3.UP*2.84,Vector3(.145,5.68,.145),iron)
			b.part(corner+Vector3.UP*.32,Vector3(.34,.64,.34),iron)
			b.part(corner+Vector3(-2.12*k,5.53,0),Vector3(4.35,.13,.12),iron)
			b.part(corner+Vector3(0,5.53,-1.87*k),Vector3(.12,.13,3.84),iron)
			b.signal_head(corner+Vector3(-4.15*k,5,0),PI if k>0 else 0.,true)
			b.signal_head(corner+Vector3(0,5,-3.67*k),-PI/2 if k>0 else PI/2,false)
			b.signal_head(corner+Vector3(-.31*k,2.35,0),-PI/2 if k>0 else PI/2,false,true)
			b.signal_head(corner+Vector3(0,2.35,-.31*k),PI if k>0 else 0.,true,true)
			blade(corner+Vector3.UP*3.52,0.,label,2.45)
			blade(corner+Vector3.UP*4.07,PI/2,avenue,3.35 if avenue=="Madison Av" else 2.19)
			for j in 13:
				b.stripe(middle+Vector3((j-6)*width*.128,.061,k*(depth-.47)),Vector3(width*.064,.022,2.48))
			for j in 9:
				b.stripe(middle+Vector3((width-.45)*k,.061,(j-4)*depth*.174),Vector3(2.48,.022,depth*.086))
		else:
			# Overhead blades are visible from the driver's lane.
			blade(corner+Vector3(-2.44*k,4.65,0),0.,label,2.65)
			b.part(corner+Vector3(-2.44*k,5.,0),Vector3(.07,.36,.07),iron)
		# Axis +X of each plate points north. Fifth is southbound.
		var arrow_sign=Transform3D(Basis(Vector3.UP,PI/2),corner+Vector3.UP*(4.62 if original else 2.92))
		var direction=-1. if avenue=="5 Av" else 1.
		b.context=arrow_sign
		b.part(Vector3.ZERO,Vector3(1.74,.435,.165),Color("#16181b"))
		for face in [1.,-1.]:
			var ink=Vector3(-.084*direction,0,.113*face)
			white_plates.append(arrow_sign*Transform3D(Basis.IDENTITY.scaled(Vector3(1.29,.228,.019)),Vector3(-.115*direction,0,.094*face)))
			arrowheads.append(arrow_sign*Transform3D(Basis(Vector3.BACK,-direction*PI/2).scaled_local(Vector3(.357,.29,.02)),Vector3(.66*direction,0,.094*face)))
			street_text("ONE WAY",arrow_sign*Transform3D(Basis(Vector3.UP,0. if face>0. else PI),ink),.198)
		b.context=Transform3D.IDENTITY
		# Reflective speed signs face approaching avenue traffic.
		if num%2==0:
			var p=middle+Vector3(width*k,0,21.4*k)
			b.context=Transform3D(Basis(Vector3.UP,0 if k>0 else PI),p)
			b.part(Vector3.UP*1.75,Vector3(.078,3.5,.078),iron)
			b.part(Vector3.UP*2.89,Vector3(.82,1.07,.12),Color("#25282a"))
			white_plates.append(b.context*Transform3D(Basis.IDENTITY.scaled(Vector3(.767,1.015,.136)),Vector3.UP*2.89))
			for row in [["SPEED",3.236,.136],["LIMIT",3.074,.136],["25",2.687,.37]]:
				for face in [-1.,1.]:
					street_text(row[0],b.context*Transform3D(Basis(Vector3.UP,0. if face>0 else PI),Vector3(0,row[1],face*.081)),row[2])
			b.context=Transform3D.IDENTITY

func add_streets(lamps:PackedVector3Array) -> void:
	var b=city.block
	for av in [[81.,"5 Av"],[-230.,"6 Av"],[235.5,"Madison Av"]]:
		var x:float=av[0]
		for junction in [[-118.,32],[-39.,33],[45.8,34],[130.,35],[208.8,36],[288.,37],[366.,38]]:
			intersection(x,junction[0],junction[1],av[1])
		for block in [-118.,-39.,45.8,130.,208.8,288.]:
			for offset in [22.,59.]:
				var north:float=block+offset
				for k in [-1.,1.]:
					if x==81 and north>=-85 and north<97: continue
					var post=Vector3(x+k*(8.12 if x>200 else 10.67),0,-north)
					var pos=post+Vector3(-1.47*k,6.61,0)
					var metal=Color("#415361")
					b.part(post+Vector3.UP*3.38,Vector3(.125,6.76,.125),metal)
					b.part(post+Vector3.UP*.36,Vector3(.28,.72,.28),metal)
					b.part(post+Vector3(-.77*k,6.8,0),Vector3(1.74,.102,.13),metal)
					b.part(pos+Vector3.UP*.11,Vector3(.77,.18,.36),metal)
					extra_lenses.append(Transform3D(Basis.IDENTITY.scaled(Vector3(.68,.06,.29)),pos))
					lamps.append(pos)
	b.flush_static()

func save_signs() -> void:
	for item in street_words:
		var m:=TextMesh.new()
		m.text=item[0]
		m.font_size=60
		m.pixel_size=item[1]/60.
		m.curve_step=3.
		m.depth=.008
		var ink=Color(.003,.004,.005) if item[0] in ["ONE WAY","SPEED","LIMIT","25"] else Color(.62,.81,.74)
		save_mesh(m,3,street_words[item],[ink])
	save_mesh(BoxMesh.new(),3,white_plates,[Color(.336,.353,.362)])
	save_mesh(PrismMesh.new(),3,arrowheads,[Color(.336,.353,.362)])
	save_mesh(BoxMesh.new(),3,extra_lenses,[Color(1.,.78,.47)])
	print("street text groups ",street_words.size(),", lamp additions ",extra_lenses.size())

func new_person(a:Vector3,b:Vector3,g:int) -> void:
	var block=city.block
	var i=block.walkers.size()
	block.add_walker(a,b,i,g)
	var w=block.walkers.back()
	w.pace=1.18+fmod(i*.193, .59)
	w.delay=fmod(i*.83,3.3)

func population() -> void:
	# More walkers on Fifth and along the 34th Street storefronts. Each
	# crossing stream follows its own walk indication at the light.
	for i in 20:
		var shift=fmod(float(i)*.891,2.66)
		var x=(67.4 if i%2==0 else 93.)+shift
		var z=-32.3 if i<12 else 53.9
		new_person(Vector3(x,0,z),Vector3(x+.29,0,z+62.5),2)
	for i in 18:
		var z=(-31.86 if i%2==0 else -58.4)-fmod(i*.81,2.35)
		new_person(Vector3(-80,0,z),Vector3(66.8,0,z-.16),2)
	for i in 12:
		var x=92.72+float(i/2)*.54
		var z=-36.15+float(i/2)*.41
		if i%2:
			new_person(Vector3(68-.29*i,0,z),Vector3(94.3+i*.094,0,z),1)
		else:
			new_person(Vector3(x,0,-59.6),Vector3(x,0,-33.8+i*.048),0)
	for x in [-230.,235.5,81.]:
		for i in 8:
			var east=x+(-1 if i%2 else 1)*((10. if x>200 else 12.)+i*.125)
			var north=137. if i<4 else 216.
			new_person(Vector3(east,0,-north),Vector3(east,0,-north-62.),2)
		for i in 6:
			var z=-(130.+(1 if i%2 else -1)*6.1)
			new_person(Vector3(x-12.-i*.27,0,z),Vector3(x+12.,0,z),1)
	print("walkers ",city.block.walkers.size())

# Adapt the CC BY Infinite scan to the coat and collar. Retain the
# original normals and sample the diffuse map at the captured vertices.
func prepare_scan() -> void:
	var dir=ProjectSettings.globalize_path("res://../MidtownCity/Tools/Scans/")
	var image=Image.load_from_file(dir+"Face.jpg")
	assert(image and not image.is_empty())
	var doc=GLTFDocument.new()
	var state=GLTFState.new()
	assert(doc.append_from_file(dir+"LeePerrySmith.glb",state)==OK)
	var scene=doc.generate_scene(state)
	var source=scene.find_children("*","MeshInstance3D",true,false)[0].mesh
	var arrays=source.surface_get_arrays(0)
	var v:PackedVector3Array=arrays[Mesh.ARRAY_VERTEX]
	var uv:PackedVector2Array=arrays[Mesh.ARRAY_TEX_UV]
	var idx:PackedInt32Array=arrays[Mesh.ARRAY_INDEX]
	var clipped=PackedInt32Array()
	for k in range(0,idx.size(),3):
		if minf(v[idx[k]].y,minf(v[idx[k+1]].y,v[idx[k+2]].y))< -1.27: continue
		clipped.append(idx[k])
		clipped.append(idx[k+1])
		clipped.append(idx[k+2])
	arrays[Mesh.ARRAY_INDEX]=clipped
	for tone in [Color(.96,.96,.96),Color(.62,.49,.39),Color(.34,.26,.22),Color(.83,.79,.69)]:
		var cols=PackedColorArray()
		for t in uv:
			cols.append(image.get_pixel(int(t.x*(image.get_width()-1)),int(t.y*(image.get_height()-1))).srgb_to_linear()*tone)
		arrays[Mesh.ARRAY_COLOR]=cols
		var shape=ArrayMesh.new()
		shape.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES,arrays)
		scan_faces.append(shape)
	print("scan triangles per walking character ",clipped.size()/3)
	scene.free()

func clothes(i:int,actor:Node3D) -> void:
	var root_tr=Transform3D.IDENTITY.scaled(actor.scale)
	var tr=Transform3D(Basis(Vector3.UP,PI).scaled(Vector3(.049+(i%3)*.0015,.051,.05)),Vector3(-.004,1.57,-.012))
	var tag=21+i*5
	save_mesh(scan_faces[(i*7+i/6)%4],tag,[root_tr*tr])
	var accent=[Color("#ba6e28"),Color("#743341"),Color("#334960"),Color("#96adb0"),Color("#3a3c41"),Color("#302626"),Color("#c1a668")][i%7].srgb_to_linear()
	# Vary winter hats and scarves, and add backpacks to some commuters.
	if i%3!=1:
		var hat=actor.get_node("Beanie")
		save_mesh(hat.mesh,tag,[root_tr*hat.transform],[accent])
	else:
		var hair=actor.get_node("Beanie")
		save_mesh(hair.mesh,tag,[root_tr*Transform3D(Basis.IDENTITY.scaled(Vector3(.185,.116,.228)),Vector3(0,1.728,.019))],[Color(.025,.017,.013)])
	if i%2==1:
		save_mesh(actor.get_node("Collar").mesh,tag,[root_tr*Transform3D(Basis.IDENTITY.scaled(Vector3(.33,.14,.267)),Vector3(0,1.497,.002))],[accent])
	if i%3!=1:
		var glasses=BoxMesh.new()
		var dark=Color(.024,.027,.033)
		for side in [-1,1]:
			var rim=Transform3D(Basis(Vector3.UP,-.12*side).scaled_local(Vector3(.064,.034,.009)),Vector3(.037*side,1.65,-.118))
			save_mesh(glasses,tag,[root_tr*rim],[dark])
			var temple=Transform3D(Basis.IDENTITY.scaled(Vector3(.006,.007,.118)),Vector3(.068*side,1.66,-.056))
			save_mesh(glasses,tag,[root_tr*temple],[dark])
		save_mesh(glasses,tag,[root_tr*Transform3D(Basis.IDENTITY.scaled(Vector3(.032,.007,.009)),Vector3(0,1.658,-.125))],[dark])
	if i%4==1:
		var hood=actor.get_node("Collar").mesh
		save_mesh(hood,tag,[root_tr*Transform3D(Basis.IDENTITY.scaled(Vector3(.226,.285,.207)),Vector3(0,1.65,.067))],[accent])
	if i%3==0:
		var bag=BoxMesh.new()
		save_mesh(bag,tag,[root_tr*Transform3D(Basis.IDENTITY.scaled(Vector3(.312,.402,.17)),Vector3(0,1.16,.216))],[Color(.034,.04,.042)])
		for side in [-1,1]:
			save_mesh(bag,tag,[root_tr*Transform3D(Basis.IDENTITY.scaled(Vector3(.043,.388,.055)),Vector3(.118*side,1.29,-.147))],[Color(.048,.046,.044)])

func run() -> void:
	if DisplayServer.get_name()=="headless":
		push_error("Export using Forward+ so MultiMesh transforms are available.")
		quit(1)
		return
	city=load("res://map.tscn").instantiate()
	root.add_child(city)
	await physics_frame
	grid=city.block.global_transform.affine_inverse()
	file=FileAccess.open(DEST+".tmp",FileAccess.WRITE)
	assert(file)
	file.store_32(0x4d544e33)
	file.store_32(0)
	var street=city.extras.fx.street
	var lamps:=PackedVector3Array()
	for n in street.get_children():
		if n is SpotLight3D: lamps.append(n.position)
	add_streets(lamps)
	population()
	prepare_scan()
	file.store_32(lamps.size())
	file.store_buffer(lamps.to_byte_array())
	# Bake the original taxi spline at regular length intervals and carry the
	# crossing schedule and sidewalk endpoints together with their models.
	var block=city.block
	var length:float=block.route.get_baked_length()
	for value in [length,block.cross_stop,block.yield_point]: file.store_float(value)
	for i in 1024: vec(block.route.sample_baked(length*i/1024.0))
	file.store_32(block.walkers.size())
	for w in block.walkers:
		vec(w.start)
		vec(w.end)
		file.store_32(w.group)
		file.store_float(w.pace)
		file.store_float(w.delay)
	save_signs()
	var survey=city.get_node("Survey")
	for n in survey.find_children("*","MeshInstance3D",true,false): single(n,0,grid)
	single(city.get_node("Terrain"),1,grid)
	var trim=survey.get_node("Architecture")
	for id in trim.lots:
		if Vector2(id).distance_to(Vector2(-2,6))>1.65: continue
		var detail=trim.build(trim.lots[id])
		group(detail,2)
		detail.free()
	for n in city.block.get_children():
		if n is MultiMeshInstance3D: group(n,2)
		if n is MeshInstance3D:
			var signal_id=-1
			for info in block.lights:
				if info[0]!=n.material_override: continue
				signal_id=11+(0 if info[1] else 5)+(3 if info[2] else info[3])
				var color=Color("#fff8cc") if info[2] else [Color("#ff3421"),Color("#ffbe45"),Color("#5df297")][info[3]]
				save_mesh(n.mesh,signal_id,[grid*n.global_transform],[color.srgb_to_linear()])
				if info[2]: save_mesh(n.mesh,signal_id+1,[grid*n.global_transform],[Color(.95,.18,.038)])
				break
			if signal_id<0: single(n,2,grid)
		if n is Label3D:
			var label:=TextMesh.new()
			label.text=n.text
			label.curve_step=2.
			label.font_size=n.font_size
			label.pixel_size=n.pixel_size
			label.depth=.012
			var frame=grid*n.global_transform
			if n.text in ["W 34 St","5 Av"]:
				frame=frame.translated_local(Vector3(0,0,.061))
				if n.text=="W 34 St" and frame.origin.x>81: label.text="E 34 St"
			save_mesh(label,3,[frame],[Color(.98,.89,.71)])
	for n in street.get_children():
		if n is MeshInstance3D: single(n,2,grid)
	for n in street.find_children("*","MultiMeshInstance3D",true,false):
		group(n,2)
	for n in block.taxi.find_children("*","MeshInstance3D",true,false):
		single(n,10,block.taxi.global_transform.affine_inverse())
	for i in block.walkers.size():
		var actor=block.walkers[i].node
		clothes(i,actor)
		for n in actor.get_children():
			if not n is MeshInstance3D or n.name in ["Head","Nose","Beanie"]: continue
			var limb=0
			if n.name in ["LeftLeg","LeftBoot"]: limb=1
			if n.name in ["RightLeg","RightBoot"]: limb=2
			if n.name in ["LeftSleeve","LeftHand"]: limb=3
			if n.name in ["RightSleeve","RightHand"]: limb=4
			var tr=Transform3D(Basis.IDENTITY,Vector3.DOWN*(.82 if limb<3 else 1.4) if limb else Vector3.ZERO)
			tr=tr.scaled(actor.scale)
			save_mesh(n.mesh,21+i*5+limb,[tr*n.transform],[],n.get_active_material(0))
	var rig=city.suspension
	for n in rig.chassis.find_children("*","MeshInstance3D",true,false):
		single(n,4,rig.chassis.global_transform.affine_inverse())
	for i in 4:
		for n in rig.rotors[i].get_children():
			single(n,5+i,rig.rotors[i].global_transform.affine_inverse())
	var doors=city.extras.doors
	for p in [Vector3(66,0,0),Vector3(-64,0,-31)]:
		doors.select_nearest(city.block.to_global(p))
		var room=doors.active
		for n in room.find_children("*","MeshInstance3D",true,false): single(n,9,grid)
		for n in room.find_children("*","MultiMeshInstance3D",true,false):
			if n.multimesh.mesh.material!=room.glass: group(n,9)
		for n in room.find_children("*","Label3D",true,false):
			var label:=TextMesh.new()
			label.text=n.text
			label.curve_step=2.
			label.font_size=n.font_size
			label.pixel_size=n.pixel_size
			label.depth=.01
			save_mesh(label,3,[grid*n.global_transform],[Color(.94,.71,.46)])
	var size:=file.get_position()
	file.seek(4)
	file.store_32(count)
	file.close()
	assert(DirAccess.rename_absolute(ProjectSettings.globalize_path(DEST+".tmp"),ProjectSettings.globalize_path(DEST))==OK)
	print("Midtown baked ",count," mesh groups, ",lamps.size()," lights, ",size," bytes")
	city.queue_free()
	await process_frame
	quit()
