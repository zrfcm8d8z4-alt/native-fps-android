extends CharacterBody3D

var game
var team := 0
var human := false
var health := 100
var armor := 50
var alive := true
var yaw := 0.0
var pitch := 0.0
var camera: Camera3D
var view: Node3D
var body: Node3D
var cooldown := 0.0
var reload_left := 0.0
var ammo := 24
var slot := 0
var kick := 0.0
var stride := 0.0
var route_points := PackedVector2Array()
var route_index := 0
var think_left := 0.0
var target
var wander := Vector3.ZERO
var rng := RandomNumberGenerator.new()
var capsule: CollisionShape3D
var crouched := false
var cover_left := 0.0
var cover_point := Vector3.ZERO
var shots_fired := 0
var rig
var flinch := 0.0
var switch_left := 0.0
var flash_left := 0.0
var flash: MeshInstance3D
var landing := 0.0
var was_grounded := false
static var soft_mesh := SphereMesh.new()

func part(parent: Node3D, size: Vector3, pos: Vector3, color: Color) -> MeshInstance3D:
	var m := BoxMesh.new()
	m.size = size
	var mat := StandardMaterial3D.new()
	mat.albedo_color = color
	mat.roughness = 0.78
	m.material = mat
	var item := MeshInstance3D.new()
	item.mesh = m
	item.position = pos
	parent.add_child(item)
	return item

func _ready() -> void:
	rng.seed = hash(str(get_instance_id()))
	floor_snap_length = 0.4
	floor_max_angle = deg_to_rad(48)
	collision_layer = 2 if human else 4
	collision_mask = 1 | 2 | 4
	capsule = CollisionShape3D.new()
	var shape := CapsuleShape3D.new()
	shape.radius = 0.34
	shape.height = 1.8
	capsule.shape = shape
	capsule.position.y = 0.9
	add_child(capsule)
	body = Node3D.new()
	add_child(body)
	if human:
		body.visible = false
		camera = Camera3D.new()
		camera.position.y = 1.62
		camera.near = 0.05
		camera.fov = 75
		add_child(camera)
		camera.current = true
		view = Node3D.new()
		camera.add_child(view)
		make_view()
	else:
		make_body()
		think_left = rng.randf_range(0.1, 0.8)
		wander = global_position

func make_body() -> void:
	rig = preload("res://scripts/character_visual.gd").new()
	body.add_child(rig)
	rig.build(team)

func soft_part(parent: Node3D, size: Vector3, pos: Vector3, color: Color) -> void:
	soft_mesh.radius = 0.5
	soft_mesh.height = 1.0
	soft_mesh.radial_segments = 16
	soft_mesh.rings = 8
	var mat := StandardMaterial3D.new()
	mat.albedo_color = color
	mat.roughness = 0.82
	var item := MeshInstance3D.new()
	item.mesh = soft_mesh
	item.material_override = mat
	item.position = pos
	item.scale = size
	parent.add_child(item)

func make_view() -> void:
	for child in view.get_children():
		child.queue_free()
	var dark := Color("#303940")
	var edge := Color("#56626a")
	var grip := Color("#242a2e")
	var sleeve := Color("#475965")
	var glove := Color("#786d5c")
	var length := 0.62 if slot == 0 else 0.43
	part(view, Vector3(0.15,0.17,length), Vector3(0,-0.04,-0.29), dark)
	part(view, Vector3(0.11,0.08,length*0.68), Vector3(0,0.06,-0.31), edge)
	part(view, Vector3(0.09,0.09,0.13), Vector3(0,0.12,-0.24), grip)
	part(view, Vector3(0.1,0.22,0.11), Vector3(0,-0.18,-0.21), grip)
	part(view, Vector3(0.18,0.13,0.24), Vector3(0,-0.06,0.09), grip)
	soft_part(view, Vector3(0.19,0.17,0.25), Vector3(0.08,-0.17,-0.07), glove)
	soft_part(view, Vector3(0.2,0.2,0.55), Vector3(0.24,-0.31,0.15), sleeve)
	soft_part(view, Vector3(0.17,0.17,0.24), Vector3(-0.09,-0.14,-0.4), glove)
	soft_part(view, Vector3(0.2,0.2,0.53), Vector3(-0.23,-0.31,-0.15), sleeve)
	var quad := QuadMesh.new()
	quad.size = Vector2(0.30,0.30)
	var effect := ShaderMaterial.new()
	effect.shader = preload("res://shaders/effect.gdshader")
	effect.set_shader_parameter("effect_kind",1)
	flash = MeshInstance3D.new()
	flash.mesh = quad
	flash.material_override = effect
	flash.position = Vector3(0,0,-0.68 if slot == 0 else -0.58)
	flash.visible = false
	view.add_child(flash)

func request_reload() -> void:
	if alive and reload_left <= 0 and ammo < capacity():
		reload_left = 1.55

func capacity() -> int:
	return 24 if slot == 0 else 12

func switch_slot() -> void:
	if not alive:
		return
	slot = 1 - slot
	switch_left = 0.3
	ammo = capacity()
	reload_left = 0
	if human:
		make_view()

func hit(amount: int) -> void:
	if not alive:
		return
	flinch = 1.0
	var absorbed := mini(armor, roundi(amount * 0.4))
	armor -= absorbed
	health = maxi(0, health - (amount - absorbed))
	if health == 0:
		alive = false
		collision_layer = 0
		if view:
			view.visible = false

func fire(direction: Vector3) -> void:
	if cooldown > 0 or reload_left > 0 or not alive:
		return
	if ammo <= 0:
		request_reload()
		return
	ammo -= 1
	flash_left = 0.045
	cooldown = 0.13 if slot == 0 else 0.28
	kick = minf(kick + 0.045, 0.13)
	var origin := camera.global_position if human else global_position + Vector3.UP * 1.4
	game.fire_at(origin, direction.normalized(), self, 27 if slot == 0 else 34)

func _physics_process(dt: float) -> void:
	if not game or not game.playing():
		return
	if not alive:
		if rig:
			rig.animate(dt,0,true,false,true,0)
		return
	flinch = move_toward(flinch,0,dt*4)
	switch_left = move_toward(switch_left,0,dt)
	flash_left = move_toward(flash_left,0,dt)
	cooldown = maxf(0, cooldown - dt)
	kick = move_toward(kick, 0, dt * 0.22)
	if reload_left > 0:
		reload_left -= dt
		if reload_left <= 0:
			ammo = capacity()
	if human:
		move_human(dt)
	else:
		move_bot(dt)
		if rig:
			rig.animate(dt,Vector2(velocity.x,velocity.z).length(),is_on_floor(),cover_left > 0,false,flinch)

func move_human(dt: float) -> void:
	var input := Vector2.ZERO
	if Input.is_physical_key_pressed(KEY_D): input.x += 1
	if Input.is_physical_key_pressed(KEY_A): input.x -= 1
	if Input.is_physical_key_pressed(KEY_S): input.y += 1
	if Input.is_physical_key_pressed(KEY_W): input.y -= 1
	input += game.hud.move_vector
	input = input.limit_length()
	var speed := 4.2
	if Input.is_physical_key_pressed(KEY_SHIFT) or game.hud.held("run"):
		speed = 6.1
	var low: bool = Input.is_physical_key_pressed(KEY_CTRL) or game.hud.held("crouch")
	if low != crouched:
		crouched = low
		var shape := capsule.shape as CapsuleShape3D
		shape.height = 1.2 if low else 1.8
		capsule.position.y = shape.height * 0.5
	if crouched:
		speed = 2.3
	rotation.y = yaw
	var move := Vector3(input.x,0,input.y).rotated(Vector3.UP, yaw)
	velocity.x = move.x * speed
	velocity.z = move.z * speed
	if not is_on_floor():
		velocity.y -= 19 * dt
	elif game.hud.consume("jump") or Input.is_physical_key_pressed(KEY_SPACE):
		velocity.y = 6.1
	else:
		velocity.y = -0.5
	var fall_speed := velocity.y
	move_and_slide()
	if is_on_floor() and not was_grounded and fall_speed < -3:
		landing = minf(0.13,absf(fall_speed)*0.012)
	was_grounded = is_on_floor()
	landing = move_toward(landing,0,dt*0.55)
	camera.rotation.x = pitch
	if input.length() > 0.1 and is_on_floor():
		stride += dt * speed * 2.5
	var bob := sin(stride) * 0.012 * input.length()
	camera.position.y = move_toward(camera.position.y, (1.08 if crouched else 1.62)-landing, dt * 7)
	var reload_pose := sin(clampf(1.0-reload_left/1.55,0,1)*PI) if reload_left > 0 else 0.0
	var switch_pose := sin(clampf(switch_left/0.3,0,1)*PI)
	view.position = Vector3(0.32, -0.29 + bob - reload_pose*0.17 - switch_pose*0.16, -0.55 + kick)
	view.rotation.x = -kick*1.8 - reload_pose*0.5 - switch_pose*0.35
	view.rotation.z = reload_pose*0.3
	if flash:
		flash.visible = flash_left > 0
	if game.hud.held("fire") or (not game.mobile and Input.is_mouse_button_pressed(MOUSE_BUTTON_LEFT) and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED):
		fire(-camera.global_basis.z)
	if game.hud.consume("reload") or Input.is_physical_key_pressed(KEY_R):
		request_reload()
	if game.hud.consume("switch"):
		switch_slot()

func move_bot(dt: float) -> void:
	think_left -= dt
	cover_left = maxf(0, cover_left - dt)
	if think_left <= 0:
		think_left = rng.randf_range(0.65, 1.05)
		target = game.closest_enemy(self)
		if is_instance_valid(target):
			wander = target.global_position
		else:
			wander = game.roam_point()
		if cover_left > 0:
			wander = cover_point
		route_points = game.arena.route(global_position, wander)
		route_index = 1
	var direction := Vector3.ZERO
	while route_index < route_points.size():
		var p := route_points[route_index]
		var dest := Vector3(p.x * 2, global_position.y, p.y * 2)
		if global_position.distance_to(dest) < 0.65:
			route_index += 1
		else:
			direction = global_position.direction_to(dest)
			direction.y = 0
			break
	var visible_enemy := false
	if is_instance_valid(target) and target.alive:
		visible_enemy = game.can_see(self, target)
		if visible_enemy:
			var aim: Vector3 = (target.global_position + Vector3.UP * 1.3 - global_position - Vector3.UP * 1.4).normalized()
			body.rotation.y = lerp_angle(body.rotation.y,atan2(-aim.x,-aim.z),minf(1,dt*9))
			if global_position.distance_to(target.global_position) < 19 and cover_left <= 0:
				direction = Vector3.ZERO
				if cooldown <= 0:
					var spread: float = game.bot_spread()
					fire((aim + Vector3(rng.randf_range(-spread,spread), rng.randf_range(-spread,spread), rng.randf_range(-spread,spread))).normalized())
					shots_fired += 1
					if shots_fired >= 4:
						var candidate = game.find_cover(self, target)
						if candidate is Vector3:
							cover_point = candidate
							cover_left = 2.8
							think_left = 0
						shots_fired = 0
	if not visible_enemy and direction.length() > 0.1:
		body.rotation.y = lerp_angle(body.rotation.y,atan2(-direction.x,-direction.z),minf(1,dt*7))
	velocity.x = direction.x * 3.2
	velocity.z = direction.z * 3.2
	velocity.y = -1 if is_on_floor() else velocity.y - 19 * dt
	move_and_slide()
	if ammo <= 0:
		request_reload()
