extends Node3D

const ArenaScript = preload("res://scripts/arena.gd")
const ActorScript = preload("res://scripts/actor.gd")
const HudScript = preload("res://scripts/hud.gd")
var arena
var hud
var player
var actors: Array = []
var mode := "menu"
var settings_return := "menu"
var side := 0
var bots := 6
var difficulty := 1
var sensitivity := 0.0028
var show_map := true
var rotate_map := true
var map_size := 1.0
var show_fps := true
var render_scale := 1.0
var shadows := true
var fps_limit := 60
var game_volume := 0.7
var touch_scale := 1.0
var touch_opacity := 0.48
var sun_light: DirectionalLight3D
var mobile := OS.has_feature("android") or OS.has_feature("ios")
var score := [0, 0]
var time_left := 120.0
var intermission := 0.0
var message := ""
var menu_layer: CanvasLayer
var menu_root: Control
var panel_box: VBoxContainer
var menu_camera: Camera3D
var orbit := 0.0
var rng := RandomNumberGenerator.new()
var impact_material: ShaderMaterial
var marks: Array[MeshInstance3D] = []
var sound: AudioStreamWAV
var config := ConfigFile.new()

func _ready() -> void:
	rng.randomize()
	if config.load("user://settings.cfg") == OK:
		sensitivity = float(config.get_value("controls","sensitivity",0.0028))
		show_map = bool(config.get_value("display","show_map",true))
		rotate_map = bool(config.get_value("display","rotate_map",true))
		map_size = float(config.get_value("display","map_size",1.0))
		show_fps = bool(config.get_value("display","show_fps",true))
		render_scale = float(config.get_value("graphics","render_scale",1.0))
		shadows = bool(config.get_value("graphics","shadows",true))
		fps_limit = int(config.get_value("graphics","fps_limit",60))
		game_volume = float(config.get_value("audio","volume",0.7))
		touch_scale = float(config.get_value("controls","touch_scale",1.0))
		touch_opacity = float(config.get_value("controls","touch_opacity",0.48))
	setup_lighting()
	apply_settings()
	arena = ArenaScript.new()
	add_child(arena)
	menu_camera = Camera3D.new()
	add_child(menu_camera)
	menu_camera.current = true
	setup_sound()
	impact_material = ShaderMaterial.new()
	impact_material.shader = preload("res://shaders/effect.gdshader")
	impact_material.set_shader_parameter("effect_kind",0)
	var layer := CanvasLayer.new()
	layer.layer = 5
	add_child(layer)
	hud = HudScript.new()
	hud.game = self
	layer.add_child(hud)
	hud.hide()
	menu_layer = CanvasLayer.new()
	menu_layer.layer = 10
	add_child(menu_layer)
	menu_root = Control.new()
	menu_root.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	menu_layer.add_child(menu_root)
	show_menu()

func setup_lighting() -> void:
	var world := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	var sky := Sky.new()
	var sky_mat := ProceduralSkyMaterial.new()
	sky_mat.sky_top_color = Color("#6598c4")
	sky_mat.sky_horizon_color = Color("#e8d9bc")
	sky_mat.ground_bottom_color = Color("#786a56")
	sky_mat.ground_horizon_color = Color("#e8d9bc")
	sky.sky_material = sky_mat
	env.sky = sky
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color("#e4d8c6")
	env.ambient_light_energy = 0.62
	env.fog_enabled = true
	env.fog_light_color = Color("#e3d3b8")
	env.fog_density = 0.0035
	world.environment = env
	add_child(world)
	var sun := DirectionalLight3D.new()
	sun_light = sun
	sun.rotation_degrees = Vector3(-52,-32,0)
	sun.light_color = Color("#ffe4bb")
	sun.light_energy = 1.15
	sun.shadow_enabled = true
	sun.directional_shadow_max_distance = 55
	add_child(sun)

func setup_sound() -> void:
	# Short synthesized feedback for the game's firing action.
	var samples := PackedByteArray()
	samples.resize(4410 * 2)
	var previous := 0.0
	for i in range(4410):
		var t := float(i) / 44100.0
		previous = previous * 0.62 + rng.randf_range(-1,1) * 0.38
		var v := (previous * 0.8 + sin(TAU * (120*t - 230*t*t)) * 0.18) * exp(-t*48)
		samples.encode_s16(i*2, int(clampf(v,-1,1)*25000))
	sound = AudioStreamWAV.new()
	sound.format = AudioStreamWAV.FORMAT_16_BITS
	sound.mix_rate = 44100
	sound.data = samples

func playing() -> bool:
	return mode == "match"

func look_by(delta: Vector2) -> void:
	if not playing() or not is_instance_valid(player) or not player.alive:
		return
	player.yaw -= delta.x * sensitivity
	player.pitch = clampf(player.pitch - delta.y * sensitivity, -1.35, 1.35)

func _input(e: InputEvent) -> void:
	if e is InputEventKey and e.pressed and not e.echo and e.keycode == KEY_ESCAPE:
		if mode == "match":
			open_pause()
		elif mode == "pause":
			resume()
		elif mode == "settings":
			return_from_settings()
		elif mode == "result":
			show_menu()
		get_viewport().set_input_as_handled()

func _process(dt: float) -> void:
	if mode == "menu" or mode == "settings" and settings_return == "menu":
		orbit += dt * 0.045
		menu_camera.position = Vector3(cos(orbit)*78, 42 + sin(orbit*0.7)*5, sin(orbit)*78)
		menu_camera.look_at(Vector3(0,0,0))
	elif mode == "match":
		time_left = maxf(0, time_left - dt)
		var count := [0,0]
		for a in actors:
			if is_instance_valid(a) and a.alive:
				count[a.team] += 1
		if bots > 0 and (count[0] == 0 or count[1] == 0):
			end_round(0 if count[0] > 0 else 1)
		elif time_left <= 0:
			end_round(0 if count[0] >= count[1] else 1)
		elif is_instance_valid(player) and not player.alive:
			# Keep the round running while the remaining bots finish.
			pass
	elif mode == "intermission":
		intermission -= dt
		if intermission <= 0:
			if score[0] >= 5 or score[1] >= 5:
				show_result()
			else:
				start_round()

func clear_actors() -> void:
	for mark in marks:
		if is_instance_valid(mark):
			mark.queue_free()
	marks.clear()
	for a in actors:
		if is_instance_valid(a):
			a.collision_layer = 0
			a.queue_free()
	actors.clear()
	player = null

func start_match() -> void:
	score = [0,0]
	start_round()

func spawn_actor(team: int, human: bool, index: int):
	var a = ActorScript.new()
	a.game = self
	a.team = team
	a.human = human
	a.position = arena.spawn_point(team,index)
	a.yaw = PI if team == 0 else 0.0
	add_child(a)
	actors.append(a)
	return a

func start_round() -> void:
	clear_actors()
	time_left = 120
	mode = "match"
	menu_layer.hide()
	hud.reset()
	hud.show()
	menu_camera.current = false
	player = spawn_actor(side, true, 0)
	var indexes := [1 if side == 0 else 0, 1 if side == 1 else 0]
	for i in range(bots):
		var team := 1-side if i % 2 == 0 else side
		spawn_actor(team, false, indexes[team])
		indexes[team] += 1
	if not mobile:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED

func end_round(winner: int) -> void:
	if mode != "match":
		return
	score[winner] += 1
	message = "Победа CT" if winner == 0 else "Победа T"
	mode = "intermission"
	intermission = 3.0
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	hud.reset()
	make_overlay(message, "Счёт %d : %d" % [score[0],score[1]])
	menu_layer.show()

func fire_at(origin: Vector3, direction: Vector3, source, damage: int) -> void:
	if not playing():
		return
	var query := PhysicsRayQueryParameters3D.create(origin, origin + direction * 80)
	query.collision_mask = 1 | 2 | 4
	query.exclude = [source.get_rid()]
	var hit := get_world_3d().direct_space_state.intersect_ray(query)
	if not hit.is_empty():
		var victim = hit.get("collider")
		if is_instance_valid(victim) and victim.has_method("hit") and victim.team != source.team:
			victim.hit(damage)
		if not (victim is CharacterBody3D):
			var mark := MeshInstance3D.new()
			var decal := QuadMesh.new()
			decal.size = Vector2(0.35,0.35)
			mark.mesh = decal
			mark.material_override = impact_material
			add_child(mark)
			var normal: Vector3 = hit.normal
			mark.global_position = hit.position + normal*0.015
			mark.quaternion = Quaternion(Vector3.BACK,normal)
			marks.append(mark)
			if marks.size() > 40:
				var old: MeshInstance3D = marks.pop_front()
				if is_instance_valid(old):
					old.queue_free()
		var spark := MeshInstance3D.new()
		var sphere := SphereMesh.new()
		sphere.radius = 0.055
		sphere.height = 0.11
		var mat := StandardMaterial3D.new()
		mat.albedo_color = Color("#f3be70")
		mat.emission_enabled = true
		mat.emission = Color("#ff9a42")
		mat.emission_energy_multiplier = 1.4
		sphere.material = mat
		spark.mesh = sphere
		add_child(spark)
		spark.global_position = hit.position
		var tween := create_tween()
		tween.tween_property(spark,"scale",Vector3.ZERO,0.22)
		tween.tween_callback(spark.queue_free)
	if source.human:
		var audio := AudioStreamPlayer.new()
		audio.stream = sound
		audio.volume_db = -12 + linear_to_db(maxf(0.001,game_volume))
		add_child(audio)
		audio.finished.connect(audio.queue_free)
		audio.play()

func closest_enemy(source):
	var best = null
	var distance := INF
	for a in actors:
		if is_instance_valid(a) and a.alive and a.team != source.team:
			var d: float = source.global_position.distance_squared_to(a.global_position)
			if d < distance:
				distance = d
				best = a
	return best

func can_see(a, b) -> bool:
	var q := PhysicsRayQueryParameters3D.create(a.global_position + Vector3.UP*1.4, b.global_position + Vector3.UP*1.3)
	q.collision_mask = 1 | 2 | 4
	q.exclude = [a.get_rid()]
	var hit := get_world_3d().direct_space_state.intersect_ray(q)
	return hit.is_empty() or hit.get("collider") == b

func find_cover(a, enemy):
	var best = null
	var best_distance := 14.0
	for r in arena.solids:
		var rect: Rect2 = r
		var mid := rect.get_center()
		for p in [Vector2(rect.position.x-1.3,mid.y), Vector2(rect.end.x+1.3,mid.y), Vector2(mid.x,rect.position.y-1.3), Vector2(mid.x,rect.end.y+1.3)]:
			var spot := Vector3(p.x,0.1,p.y)
			var d: float = a.global_position.distance_to(spot)
			if d >= best_distance:
				continue
			var q := PhysicsRayQueryParameters3D.create(spot + Vector3.UP*1.35, enemy.global_position + Vector3.UP*1.3)
			q.collision_mask = 1
			if not get_world_3d().direct_space_state.intersect_ray(q).is_empty():
				var path: PackedVector2Array = arena.route(a.global_position,spot)
				if path.size() > 1:
					best = spot
					best_distance = d
	return best

func bot_spread() -> float:
	return [0.16,0.085,0.045][difficulty]

func roam_point() -> Vector3:
	return arena.roam_point()

func clear_menu() -> void:
	for c in menu_root.get_children():
		menu_root.remove_child(c)
		c.queue_free()

func style_panel() -> StyleBoxFlat:
	var s := StyleBoxFlat.new()
	s.bg_color = Color(0.055,0.078,0.095,0.96)
	s.border_width_left = 4
	s.border_color = Color("#e9a34e")
	s.content_margin_left = 26
	s.content_margin_right = 26
	s.content_margin_top = 22
	s.content_margin_bottom = 22
	return s

func make_overlay(title: String, subtitle: String) -> void:
	clear_menu()
	var shade := ColorRect.new()
	shade.color = Color(0.02,0.035,0.05,0.35)
	shade.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	menu_root.add_child(shade)
	var center := CenterContainer.new()
	center.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	menu_root.add_child(center)
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel",style_panel())
	center.add_child(panel)
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation",10)
	panel.add_child(col)
	var heading := Label.new()
	heading.text = title
	heading.add_theme_font_size_override("font_size",32)
	col.add_child(heading)
	var sub := Label.new()
	sub.text = subtitle
	col.add_child(sub)
	panel_box = col

func button(parent: Control, title: String, action: Callable) -> Button:
	var b := Button.new()
	b.text = title
	b.custom_minimum_size = Vector2(220,43)
	b.add_theme_font_size_override("font_size",19)
	for state in ["normal","hover","pressed"]:
		var style := StyleBoxFlat.new()
		style.bg_color = Color("#283740") if state == "normal" else Color("#495e69") if state == "hover" else Color("#9c642e")
		style.border_width_bottom = 2
		style.border_color = Color("#d99a4e") if state == "pressed" else Color("#52636b")
		style.set_corner_radius_all(3)
		b.add_theme_stylebox_override(state,style)
	b.pressed.connect(action)
	parent.add_child(b)
	return b

func show_menu() -> void:
	mode = "menu"
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	clear_actors()
	hud.hide()
	menu_camera.current = true
	menu_layer.show()
	clear_menu()
	var shade := ColorRect.new()
	shade.color = Color(0.02,0.04,0.055,0.28)
	shade.set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	menu_root.add_child(shade)
	var margin := MarginContainer.new()
	margin.add_theme_constant_override("margin_left",44)
	margin.add_theme_constant_override("margin_top",24)
	margin.add_theme_constant_override("margin_bottom",24)
	margin.set_anchors_and_offsets_preset(Control.PRESET_LEFT_WIDE)
	margin.offset_right = 490
	menu_root.add_child(margin)
	var panel := PanelContainer.new()
	panel.add_theme_stylebox_override("panel",style_panel())
	margin.add_child(panel)
	var col := VBoxContainer.new()
	col.add_theme_constant_override("separation",8)
	panel.add_child(col)
	var eyebrow := Label.new()
	eyebrow.text = "TACTICAL  /  OFFLINE"
	eyebrow.modulate = Color("#e9a34e")
	col.add_child(eyebrow)
	var title := Label.new()
	title.text = "CS Tactical Arena"
	title.add_theme_font_size_override("font_size",32)
	col.add_child(title)
	var sides := HBoxContainer.new()
	col.add_child(sides)
	for i in range(2):
		var b := button(sides, "CT" if i == 0 else "T", select_side.bind(i))
		b.custom_minimum_size = Vector2(120,40)
		b.toggle_mode = true
		b.button_pressed = side == i
	var row := HBoxContainer.new()
	col.add_child(row)
	button(row,"−",change_bots.bind(-1)).custom_minimum_size = Vector2(48,38)
	var n := Label.new()
	n.text = "  Боты  %d  " % bots
	row.add_child(n)
	button(row,"+",change_bots.bind(1)).custom_minimum_size = Vector2(48,38)
	var opt := OptionButton.new()
	for text in ["Легко","Нормально","Сложно"]:
		opt.add_item(text)
	opt.select(difficulty)
	opt.item_selected.connect(func(i): difficulty = i)
	col.add_child(opt)
	button(col,"Играть",start_match)
	button(col,"Настройки",open_settings)
	button(col,"Выход",func(): get_tree().quit())

func select_side(i: int) -> void:
	side = i
	show_menu()

func change_bots(delta: int) -> void:
	bots = clampi(bots + delta,0,10)
	show_menu()

func open_pause() -> void:
	if mode != "match":
		return
	mode = "pause"
	Input.mouse_mode = Input.MOUSE_MODE_VISIBLE
	hud.reset()
	hud.hide()
	make_overlay("Пауза","CS Tactical Arena")
	menu_layer.show()
	button(panel_box,"Продолжить",resume)
	button(panel_box,"Настройки",open_settings)
	button(panel_box,"В меню",show_menu)

func resume() -> void:
	mode = "match"
	menu_layer.hide()
	hud.show()
	if not mobile:
		Input.mouse_mode = Input.MOUSE_MODE_CAPTURED

func apply_settings() -> void:
	Engine.max_fps = fps_limit
	get_viewport().scaling_3d_scale = render_scale
	if is_instance_valid(sun_light):
		sun_light.shadow_enabled = shadows

func save_settings() -> void:
	config.set_value("controls","sensitivity",sensitivity)
	config.set_value("controls","touch_scale",touch_scale)
	config.set_value("controls","touch_opacity",touch_opacity)
	config.set_value("display","show_map",show_map)
	config.set_value("display","rotate_map",rotate_map)
	config.set_value("display","map_size",map_size)
	config.set_value("display","show_fps",show_fps)
	config.set_value("graphics","render_scale",render_scale)
	config.set_value("graphics","shadows",shadows)
	config.set_value("graphics","fps_limit",fps_limit)
	config.set_value("audio","volume",game_volume)
	config.save("user://settings.cfg")

func setting_toggle(parent: Control, title: String, initial: bool, setter: Callable) -> void:
	var check := CheckButton.new()
	check.text = title
	check.button_pressed = initial
	check.toggled.connect(func(v): setter.call(v); apply_settings())
	parent.add_child(check)

func setting_slider(parent: Control, title: String, minimum: float, maximum: float, initial: float, step: float, setter: Callable) -> void:
	var label := Label.new()
	label.text = title
	parent.add_child(label)
	var slider := HSlider.new()
	slider.min_value = minimum
	slider.max_value = maximum
	slider.step = step
	slider.value = initial
	slider.custom_minimum_size = Vector2(340,32)
	slider.value_changed.connect(func(v): setter.call(v); apply_settings())
	parent.add_child(slider)

func open_settings() -> void:
	settings_return = "pause" if mode == "pause" else "menu"
	mode = "settings"
	make_overlay("Настройки","Графика, управление и интерфейс")
	menu_layer.show()
	var scroll := ScrollContainer.new()
	scroll.custom_minimum_size = Vector2(420,420)
	scroll.horizontal_scroll_mode = ScrollContainer.SCROLL_MODE_DISABLED
	panel_box.add_child(scroll)
	var settings := VBoxContainer.new()
	settings.size_flags_horizontal = Control.SIZE_EXPAND_FILL
	scroll.add_child(settings)
	setting_slider(settings,"Чувствительность камеры",0.0008,0.008,sensitivity,0.0001,func(v): sensitivity = v)
	setting_slider(settings,"Размер сенсорных кнопок",0.8,1.3,touch_scale,0.1,func(v): touch_scale = v)
	setting_slider(settings,"Прозрачность кнопок",0.2,0.9,touch_opacity,0.05,func(v): touch_opacity = v)
	setting_slider(settings,"Масштаб рендера",0.6,1.0,render_scale,0.05,func(v): render_scale = v)
	setting_toggle(settings,"Тени",shadows,func(v): shadows = v)
	var fps := OptionButton.new()
	for n in [30,45,60]:
		fps.add_item("%d FPS" % n, n)
	fps.select([30,45,60].find(fps_limit) if [30,45,60].has(fps_limit) else 2)
	fps.item_selected.connect(func(i): fps_limit = [30,45,60][i]; apply_settings())
	settings.add_child(fps)
	setting_toggle(settings,"Мини-карта",show_map,func(v): show_map = v)
	setting_toggle(settings,"Поворот мини-карты",rotate_map,func(v): rotate_map = v)
	setting_slider(settings,"Размер мини-карты",0.8,1.3,map_size,0.1,func(v): map_size = v)
	setting_toggle(settings,"Счётчик FPS",show_fps,func(v): show_fps = v)
	setting_slider(settings,"Громкость игры",0.0,1.0,game_volume,0.05,func(v): game_volume = v)
	button(panel_box,"Назад",return_from_settings)

func return_from_settings() -> void:
	save_settings()
	if settings_return == "pause":
		mode = "match"
		open_pause()
	else:
		show_menu()

func show_result() -> void:
	mode = "result"
	make_overlay("Матч завершён","Счёт %d : %d" % [score[0],score[1]])
	button(panel_box,"Ещё матч",start_match)
	button(panel_box,"В меню",show_menu)
