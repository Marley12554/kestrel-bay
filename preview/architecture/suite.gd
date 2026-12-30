extends Node3D

# Rooms are built in door-local space. The street is at +Z.
const BRASS := Color("#bc905b")
const WALNUT := Color("#643d2a")
const OAK := Color("#ae7448")
const INK := Color("#13202a")
const IVORY := Color("#ead9bc")
const JADE := Color("#246058")
var mats:={}
var stone:=StandardMaterial3D.new()
var marble:=StandardMaterial3D.new()
var glass:=StandardMaterial3D.new()
var bulb:=StandardMaterial3D.new()
var solids:=StaticBody3D.new()
var parts:={}
var rng:=RandomNumberGenerator.new()
var lamp_count:=0

func finish(c:Color) -> StandardMaterial3D:
	if not mats.has(c):
		var m:=StandardMaterial3D.new()
		m.albedo_color=c
		m.roughness=.54
		if c==BRASS:
			m.metallic=.78
			m.roughness=.26
		mats[c]=m
	return mats[c]

func panel(p:Vector3,s:Vector3,mat:Material,collide:=false,rot:=0.) -> void:
	var frame:=Transform3D(Basis(Vector3.UP,rot),p)
	if not parts.has(mat): parts[mat]=[]
	parts[mat].append(frame.scaled_local(s))
	if collide:
		var collision:=CollisionShape3D.new()
		var box:=BoxShape3D.new()
		box.size=s
		collision.transform=frame
		collision.shape=box
		solids.add_child(collision)

func box(p:Vector3,s:Vector3,c:Color,collide:=false,rot:=0.) -> void:
	panel(p,s,finish(c),collide,rot)

func round_part(p:Vector3,r:float,h:float,m:Material,top:float=1.) -> MeshInstance3D:
	var n:=MeshInstance3D.new()
	var mesh:=CylinderMesh.new()
	mesh.radial_segments=24
	mesh.top_radius=r*top
	mesh.bottom_radius=r
	mesh.height=h
	mesh.material=m
	n.mesh=mesh
	n.position=p
	add_child(n)
	return n

func letters(s:String,p:Vector3,height:float,c:Color) -> void:
	var text:=Label3D.new()
	text.font_size=104
	text.pixel_size=height/104.
	text.modulate=c
	text.outline_size=0
	text.position=p
	text.text=s
	text.no_depth_test=false
	text.double_sided=false
	add_child(text)

func light(p:Vector3,color:Color,energy:float,radius:float) -> void:
	var n:=OmniLight3D.new()
	n.position=p
	n.light_color=color
	n.light_energy=energy
	n.omni_range=radius
	n.light_volumetric_fog_energy=.04
	n.shadow_enabled=lamp_count==0
	lamp_count+=1
	n.distance_fade_enabled=true
	n.distance_fade_begin=45
	n.distance_fade_length=18
	add_child(n)

func plant(x:float,z:float) -> void:
	var pot:=Vector3(x,.32,z)
	round_part(pot,.23,.61,finish(INK),1.32)
	round_part(pot+Vector3.UP*.27,.31,.046,finish(BRASS))
	for i in 15:
		var a:=i*2.4
		var t:=rng.randf_range(.16,.81)
		var axis:=Vector3(cos(a)*sin(t),cos(t),sin(a)*sin(t))
		var leaf:=round_part(pot+Vector3.UP*.26+axis*.51,.085,1.14,finish(JADE.lerp(Color("#81a44a"),rng.randf()*.51)),.04)
		leaf.basis=Basis(Quaternion(Vector3.UP,axis))

func bench(x:float,z:float,color:Color) -> void:
	var side:=signf(x)
	box(Vector3(x,.22,z),Vector3(.92,.38,2.16),WALNUT,true)
	box(Vector3(x+side*.38,.64,z),Vector3(.21,.82,2.13),color)
	for i in [-1.,1.]:
		box(Vector3(x,.46,z+i*.51),Vector3(.77,.21,.97),color)
		box(Vector3(x,.39,z+i*1.06),Vector3(.91,.61,.13),color)
		box(Vector3(x+side*.21,.79,z+i*.63),Vector3(.22,.37,.39),IVORY,false,i*.17)
	var table:=Vector3(x-side*1.15,.56,z)
	round_part(table,.44,.074,marble)
	round_part(table-Vector3.UP*.26,.062,.55,finish(BRASS))
	round_part(table-Vector3.UP*.49,.26,.05,finish(INK))
	box(table+Vector3(.1,.065,.05),Vector3(.21,.052,.29),WALNUT,false,.23)

func build(kind:int) -> void:
	rng.seed=1234+kind
	solids.collision_layer=8
	solids.collision_mask=0
	add_child(solids)
	marble.albedo_texture=preload("res://architecture/marble_tiles_Diffuse.jpg")
	marble.normal_enabled=true
	marble.normal_texture=preload("res://architecture/marble_tiles_nor_gl.jpg")
	marble.normal_scale=.45
	marble.roughness_texture=preload("res://architecture/marble_tiles_Rough.jpg")
	marble.roughness=.46
	marble.uv1_triplanar=true
	marble.uv1_world_triplanar=true
	marble.uv1_scale=Vector3.ONE*.126
	stone.albedo_texture=preload("res://architecture/large_sandstone_blocks_Diffuse.jpg")
	stone.normal_enabled=true
	stone.normal_texture=preload("res://architecture/large_sandstone_blocks_nor_gl.jpg")
	stone.uv1_triplanar=true
	stone.uv1_world_triplanar=true
	stone.uv1_scale=Vector3.ONE*.31
	glass.metallic=.48
	glass.roughness=.08
	glass.albedo_color=Color(.27,.43,.54,.22)
	glass.transparency=BaseMaterial3D.TRANSPARENCY_ALPHA
	glass.cull_mode=BaseMaterial3D.CULL_DISABLED
	bulb.emission_enabled=true
	bulb.emission=Color("#ffce89")
	bulb.emission_energy_multiplier=2.75
	bulb.albedo_color=IVORY
	# Floors, coffered ceiling and glazed entrance with paired pulls.
	panel(Vector3(0,.04,-5.),Vector3(9.2,.15,10.25),marble)
	box(Vector3(0,3.65,-5.),Vector3(9.35,.2,10.44),IVORY)
	panel(Vector3(0,1.87,-10.),Vector3(9.24,3.72,.19),stone,true)
	panel(Vector3(0,1.81,-.04),Vector3(8.96,3.49,.025),glass,true)
	for i in range(-3,4):
		box(Vector3(i*1.48,1.85,.0),Vector3(.071,3.61,.116),INK)
		box(Vector3(i*1.48,1.85,.067),Vector3(.028,3.61,.032),BRASS)
	for y in [.2,2.97,3.5]:
		box(Vector3(0,y,0),Vector3(9.1,.073,.12),BRASS)
	for side:float in [-1.,1.]:
		box(Vector3(.16*side,1.34,.085),Vector3(.06,.73,.078),BRASS)
		panel(Vector3(4.53*side,1.85,-5),Vector3(.18,3.7,10.1),stone,true)
		for i in 6:
			box(Vector3(4.36*side,1.81,-.45-i*1.72),Vector3(.16,3.5,.16),WALNUT)
			box(Vector3(4.26*side,1.81,-.45-i*1.72),Vector3(.04,3.5,.052),BRASS)
		for y in [.24,3.26]:
			box(Vector3(4.38*side,y,-5.),Vector3(.15,.18,10.),INK)
		for x in [1.87,3.95]:
			box(Vector3(x*side,3.48,-5.),Vector3(.14,.14,10.),WALNUT)
			panel(Vector3(x*side,3.408,-5.),Vector3(.047,.011,9.94),bulb)
		for z in [-1.1,-8.6]: plant(3.84*side,z)
		for z in [-2.3,-5.4,-8.]:
			box(Vector3(1.27*side,3.26,z),Vector3(.03,.6,.03),BRASS)
			round_part(Vector3(1.27*side,2.94,z),.27,.15,finish(BRASS),.59)
			round_part(Vector3(1.27*side,2.853,z),.245,.036,bulb)
		box(Vector3(1.44*side,.121,-4.3),Vector3(.045,.01,8.3),BRASS)
	# Reeded walnut backdrop, reception counter and small details.
	box(Vector3(0,1.87,-9.81),Vector3(6.44,3.45,.17),INK)
	for i in range(-23,24):
		var x:=i*.134
		box(Vector3(x,1.86,-9.687),Vector3(.078,3.36,.096),WALNUT if i%3 else OAK)
	box(Vector3(0,2.12,-9.57),Vector3(4.36,.99,.17),INK)
	house_sign(kind)
	box(Vector3(0,.62,-7.24),Vector3(4.6,1.01,1.04),JADE if kind==1 else INK,true)
	for i in range(-22,23):
		box(Vector3(i*.1,.64,-6.707),Vector3(.022,.88,.04),BRASS)
	panel(Vector3(0,1.18,-7.24),Vector3(4.74,.12,1.16),marble)
	panel(Vector3(0,1.09,-6.686),Vector3(4.56,.035,.03),bulb)
	for x in [-1.42,1.42]:
		box(Vector3(x,1.44,-7.22),Vector3(.055,.37,.11),BRASS)
		box(Vector3(x,1.65,-7.18),Vector3(.69,.41,.06),INK)
	if kind==1:
		for i in 8:
			round_part(Vector3(-.6+.16*i,1.33,-6.97),.054,.17,finish(IVORY),1.18)
		for i in 3:
			box(Vector3(3.25,1.02+i*.62,-9.36),Vector3(1.74,.064,.5),OAK)
			for j in 6:
				round_part(Vector3(2.56+j*.27,1.22+i*.62,-9.32),.102,.32,finish(BRASS if j%2 else INK))
	for side in [-1.,1.]:
		bench(side*3.44,-4.05,JADE if kind!=2 else Color("#a84f30"))
		for i in 2:
			var p:=Vector3(side*4.33,2.03,-3.07-1.72*i)
			box(p,Vector3(.1,1.51,1.21),BRASS)
			box(p-Vector3.RIGHT*side*.06,Vector3(.04,1.42,1.12),INK)
			for j in 7:
				box(p-Vector3.RIGHT*side*.09+Vector3(0,-.35+rng.randf()*.22,(j-3)*.136),Vector3(.02,rng.randf_range(.33,.96),.105),OAK if j%2 else JADE)
	light(Vector3(0,3.07,-5.6),Color("#ffdbac"),2.05,8.)
	light(Vector3(0,2.83,-1.69),Color("#fff2e8"),1.4,5.)
	light(Vector3(0,2.86,-8.81),Color("#ffcd80"),1.38,5.)
	for m in parts:
		var mesh:=BoxMesh.new()
		mesh.material=m
		var multi:=MultiMesh.new()
		multi.transform_format=MultiMesh.TRANSFORM_3D
		multi.mesh=mesh
		multi.instance_count=parts[m].size()
		for i in parts[m].size(): multi.set_instance_transform(i,parts[m][i])
		var node:=MultiMeshInstance3D.new()
		node.multimesh=multi
		if m==glass: node.cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
		add_child(node)
	parts.clear()

func house_sign(kind:int) -> void:
	letters(["E M P I R E   S T A T E","C O P P E R   K E T T L E","H A R B O R   H O U S E"][kind],Vector3(0,2.24,-9.463),.253,IVORY)
	letters(["350   •   FIFTH AVENUE","C O F F E E    /    T E A","R E C E P T I O N"][kind],Vector3(0,1.936,-9.456),.129,Color("#e1ac6f"))
