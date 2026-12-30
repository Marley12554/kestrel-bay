extends SceneTree

func _initialize() -> void:
	run.call_deferred()

func run() -> void:
	var city=load("res://map.tscn").instantiate()
	root.add_child(city)
	await physics_frame
	var hud=city.extras
	assert(hud and hud.night)
	var trim=city.get_node("Survey/Architecture")
	assert(trim.tower_count>0 and trim.glazed_count>0)
	var street:Vector3=city.walker.position
	hud.handle_key(KEY_I)
	assert(hud.doors.inside and not hud.rain.visible and city.walker.collision_mask==8)
	await physics_frame
	var ahead:Vector3=-hud.doors.entrance.basis.z
	for i in 110: city.walk(ahead,true,1./60)
	var local:Vector3=hud.doors.entrance.affine_inverse()*city.walker.position
	assert(local.z < -4. and local.z > -6.71,"Reception desk stops indoor movement")
	hud.handle_key(KEY_I)
	assert(city.walker.position.is_equal_approx(street) and hud.rain.visible and city.walker.collision_mask==3)
	hud.handle_key(KEY_3)
	hud.handle_key(KEY_I)
	assert(hud.doors.inside and hud.doors.current_map and hud.bay.trim.glazed_count>0)
	hud.handle_key(KEY_1)
	assert(not hud.doors.inside and not hud.wide and city.walker.collision_mask==3)
	print("Facades, room entry, furniture collision and exit passed")
	hud.handle_key(KEY_N)
	assert(not hud.night)
	hud.handle_key(KEY_N)
	hud.handle_key(KEY_4)
	assert(city.driving and hud.wide)
	await physics_frame
	var bay=hud.bay
	assert(bay.islands.size()==4 and bay.data.parcels.size()==1377 and bay.data.roads.size()==827)
	for p in bay.points:
		assert(absf(bay.floor_at(p)-p.y)<.05,"Bad road height at "+str(p))
	assert(bay.routes[2].has(bay.points[444]))
	var car=city.block.parked
	var road:=PackedVector3Array()
	for leg in bay.routes:
		road.append_array(leg.slice(1))
	for i in road.size():
		var dest:=Vector2(road[i].x,road[i].z)
		var corner:=false
		if i+1<road.size() and i>0:
			corner=(road[i]-road[i-1]).angle_to(road[i+1]-road[i])>.35
		for step in 1800:
			var delta:=dest-Vector2(car.position.x,car.position.z)
			if delta.length()<5.: break
			var angle:=wrapf(atan2(-delta.x,-delta.y)-car.rotation.y,-PI,PI)
			var target:=31.
			if corner: target=minf(target,sqrt(60.+21.*maxf(0.,delta.length()-9)))
			if absf(angle)>.32: target=7.
			var throttle:float=target/city.block.top_speed if city.block.driver_speed<target+1. else -1.
			city.block.drive(1./60,throttle,clampf(-angle*1.65,-1,1))
			var height:float=bay.floor_at(car.position)
			assert(height>=0,"Left road at "+str(car.position))
			car.position.y=height+.09
			hud._process(1./60)
		assert(dest.distance_to(Vector2(car.position.x,car.position.z))<5.1,"Stuck at "+str(car.position)+" heading for "+str(dest))
	print("Coastal circuit | ",215.-hud.remaining," s | $",hud.cash)
	assert(hud.cash==650)
	for key in [KEY_1,KEY_3,KEY_5,KEY_6,KEY_7,KEY_8,KEY_9,KEY_1]:
		hud.handle_key(key)
		assert(not city.driving and city.ground(city.walker.position)>=0)
		city.interact()
		assert(city.driving)
		city.interact()
		assert(not city.driving)
	assert(not hud.wide and city.walker.collision_mask==3)
	for key in [KEY_2,KEY_4]:
		hud.handle_key(key)
		var rig=city.suspension
		rig.update_pose(1./60)
		for hub in rig.hubs:
			var floor_y:float=rig.surface_y(Vector3(hub.global_position.x,car.global_position.y,hub.global_position.z))
			assert(absf(hub.global_position.y-rig.RADIUS-floor_y)<.002)
		for rotor in rig.rotors: assert(rotor.get_child_count()==3)
		var original:Transform3D=car.transform
		var body_height:float=rig.chassis.position.y
		hud.handle_key(KEY_J)
		for tick in 90: rig.update_pose(1./60)
		assert(rig.chassis.position.y>body_height+.055)
		hud.handle_key(KEY_J)
		for tick in 90: rig.update_pose(1./60)
		assert(rig.chassis.position.y<body_height-.02)
		hud.handle_key(KEY_J)
		city.block.steer=.44
		rig.update_pose(1./60)
		assert(rig.hubs[1].rotation.y<rig.hubs[0].rotation.y and rig.hubs[0].rotation.y<0.)
		assert(absf(rig.hubs[2].rotation.y)<.001)
		city.block.steer=0
		var before:Basis=rig.rotors[0].basis
		car.translate_object_local(Vector3.FORWARD*rig.RADIUS)
		rig.update_pose(1./60)
		assert(absf(rig.rotors[0].basis.get_euler().x+1.)<.001)
		car.transform=original
		rig.update_pose(1./60)
		assert((rig.rotors[0].basis.x-before.x).length()<.001 and (rig.rotors[0].basis.y-before.y).length()<.001)
		print("Wheel contact, steering, forward/reverse spin and lift passed")
		# Isolate the limiter from traffic and buildings on the straight.
		var mask:int=car.collision_mask
		car.collision_mask=0
		for tick in 1020:
			city.block.drive(1./60,1.,0.)
			assert(city.block.driver_speed<=130.*.44704+.0001)
		var mph:float=car.velocity.length()/city.METRES_PER_SECOND_PER_MPH
		assert(absf(mph-130.)<.001)
		print("Bay" if hud.wide else "Midtown"," top speed | ",roundi(mph)," mph")
		city.block.drive(1./60,-1.,0.)
		assert(city.block.driver_speed<130.*.44704)
		car.collision_mask=mask
		rig.reset_pending=true
		for tick in 90: rig.update_pose(1./60)
		assert(rig.pressure_height<0.)
	print("Night city checks passed")
	city.queue_free()
	await process_frame
	quit()
