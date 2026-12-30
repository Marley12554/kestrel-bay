extends SceneTree
func _initialize():
	var shape=load("res://meshes/footprints.res")
	var v=shape.get_faces()
	var tr=Transform3D(Basis(Vector3.UP,-atan2(.488,.873)),Vector3(-208.099,0,573.891)).affine_inverse()
	var walls=PackedFloat32Array()
	for i in range(0,v.size(),6):
		var a=tr*v[i]
		var b=tr*v[i+2]
		walls.append_array(PackedFloat32Array([-a.z,a.x,-b.z,b.x]))
	var f=FileAccess.open("res://../MidtownCity/Content/Bay/Footprints.bin",FileAccess.WRITE)
	f.store_buffer(walls.to_byte_array())
	f.close()
	print(walls.size()/4," walls")
	quit()
