extends MeshInstance3D

var mirror := SubViewport.new()
var reflected := Camera3D.new()
var water := ShaderMaterial.new()
var main: Camera3D

func setup(city) -> void:
	main=city.camera
	# Only the world above the water is rendered by this camera. Layer 2
	# excludes both the river itself and the undersides of the islands.
	layers=2
	cast_shadow=GeometryInstance3D.SHADOW_CASTING_SETTING_OFF
	var plane:=PlaneMesh.new()
	plane.size=Vector2(12000,12000)
	plane.subdivide_width=380
	plane.subdivide_depth=380
	mesh=plane
	position=Vector3(0,-2.6,-1600)
	water.shader=preload("res://night/river.gdshader")
	material_override=water
	if DisplayServer.get_name()=="headless": return
	mirror.render_target_update_mode=SubViewport.UPDATE_DISABLED
	mirror.size=Vector2i(640,360)
	add_child(mirror)
	mirror.world_3d=city.get_world_3d()
	reflected.cull_mask=1
	reflected.far=4200
	mirror.add_child(reflected)
	reflected.current=true
	var simple: Environment=city.get_node("Environment").environment.duplicate()
	simple.volumetric_fog_enabled=false
	simple.ssao_enabled=false
	simple.ssil_enabled=false
	simple.ssr_enabled=false
	simple.glow_enabled=false
	reflected.environment=simple
	water.set_shader_parameter("reflection_map",mirror.get_texture())

func _process(_dt: float) -> void:
	if not is_visible_in_tree() or not reflected.is_inside_tree(): return
	var s:=get_viewport().get_visible_rect().size
	mirror.size=Vector2i(640,roundi(640*s.y/s.x))
	reflected.fov=main.fov
	var eye:=main.global_position
	eye.y=2*global_position.y-eye.y
	reflected.global_position=eye
	reflected.look_at(eye+main.global_basis.z.reflect(Vector3.UP),main.global_basis.y.reflect(Vector3.UP))
	mirror.render_target_update_mode=SubViewport.UPDATE_ONCE

func _exit_tree() -> void:
	water.set_shader_parameter("reflection_map",null)
	if not reflected.is_inside_tree() and not mirror.is_inside_tree() and mirror.get_parent()==null:
		reflected.free()
		mirror.free()
