extends Control

var game
var fingers: Dictionary = {}
var actions: Dictionary = {}
var pulses: Dictionary = {}
var move_vector := Vector2.ZERO
var joystick := -1
var look := -1
var minimap
var controls := {
	"run": Vector2(0.13,0.57), "fire": Vector2(0.92,0.65),
	"jump": Vector2(0.80,0.81), "crouch": Vector2(0.68,0.88),
	"reload": Vector2(0.92,0.87), "switch": Vector2(0.78,0.60),
	"pause": Vector2(0.95,0.08)
}
var titles := {"run":"RUN","fire":"●","jump":"↑","crouch":"↓","reload":"R","switch":"⇄","pause":"Ⅱ"}

func _ready() -> void:
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	set_anchors_and_offsets_preset(Control.PRESET_FULL_RECT)
	minimap = preload("res://scripts/minimap.gd").new()
	minimap.game = game
	minimap.hud = self
	add_child(minimap)

func unit() -> float:
	return minf(size.x / 1280.0, size.y / 720.0)

func center(key: String) -> Vector2:
	return controls[key] * size

func radius(key: String) -> float:
	return (43.0 if key == "fire" else 30.0) * unit() * game.touch_scale

func held(key: String) -> bool:
	return actions.values().has(key)

func consume(key: String) -> bool:
	if pulses.has(key):
		pulses.erase(key)
		return true
	return false

func reset() -> void:
	fingers.clear()
	actions.clear()
	pulses.clear()
	if minimap:
		minimap.expanded = false
	joystick = -1
	look = -1
	move_vector = Vector2.ZERO

func update_joystick(p: Vector2) -> void:
	var v := (p - Vector2(0.13,0.79) * size) / (75 * unit())
	move_vector = v.limit_length()

func _input(e: InputEvent) -> void:
	if not is_visible_in_tree() or not game or not game.playing():
		return
	if e is InputEventScreenTouch:
		var t := e as InputEventScreenTouch
		if t.pressed:
			if minimap.visible and Rect2(minimap.position,minimap.size).has_point(t.position):
				minimap.expanded = not minimap.expanded
				return
			if minimap.expanded:
				return
			for key in controls:
				if t.position.distance_to(center(key)) <= radius(key) * 1.3:
					if key == "pause":
						game.call_deferred("open_pause")
						return
					actions[t.index] = key
					pulses[key] = true
					return
			if t.position.x < size.x * 0.32 and t.position.y > size.y * 0.38 and joystick == -1:
				joystick = t.index
				update_joystick(t.position)
			elif t.position.x > size.x * 0.30 and look == -1:
				look = t.index
		else:
			actions.erase(t.index)
			if t.index == joystick:
				joystick = -1
				move_vector = Vector2.ZERO
			if t.index == look:
				look = -1
	elif e is InputEventScreenDrag:
		if e.index == joystick:
			update_joystick(e.position)
		elif e.index == look:
			game.look_by(e.relative)
	elif e is InputEventMouseMotion and not game.mobile and Input.mouse_mode == Input.MOUSE_MODE_CAPTURED:
		game.look_by(e.relative)
	elif e is InputEventKey and e.pressed and not e.echo:
		if e.physical_keycode == KEY_Q:
			pulses["switch"] = true
		elif e.physical_keycode == KEY_M:
			minimap.expanded = not minimap.expanded

func label_at(p: Vector2, s: String, font_size: int, color: Color) -> void:
	draw_string(ThemeDB.fallback_font, p, s, HORIZONTAL_ALIGNMENT_LEFT, -1, maxi(10, int(font_size * unit())), color)

func _process(_dt: float) -> void:
	if visible:
		queue_redraw()

func _draw() -> void:
	if not game or not game.playing():
		return
	var u := unit()
	var white := Color("#edf2f2")
	var accent := Color("#f1ac52")
	var c := size * 0.5
	draw_line(c - Vector2(12,0)*u, c - Vector2(4,0)*u, white, 2*u)
	draw_line(c + Vector2(4,0)*u, c + Vector2(12,0)*u, white, 2*u)
	draw_line(c - Vector2(0,12)*u, c - Vector2(0,4)*u, white, 2*u)
	draw_line(c + Vector2(0,4)*u, c + Vector2(0,12)*u, white, 2*u)
	var top: float = (32 + 210 * game.map_size) * u if game.show_map else 18*u
	draw_rect(Rect2(18*u,top,230*u,66*u), Color(0.04,0.07,0.09,0.72))
	if game.show_fps:
		label_at(Vector2(30*u,top+22*u), "FPS  %d" % Engine.get_frames_per_second(), 18, accent)
	if is_instance_valid(game.player):
		label_at(Vector2(30*u,top+49*u), "HP %d   ARM %d" % [game.player.health, game.player.armor], 21, white)
		var status := "RELOAD" if game.player.reload_left > 0 else "%02d / ∞" % game.player.ammo
		label_at(Vector2(size.x - 180*u, size.y - 28*u), status, 24, white)
	var secs := ceili(game.time_left)
	label_at(Vector2(size.x * 0.5 - 105*u, 40*u), "%d    %02d:%02d    %d" % [game.score[0], secs / 60, secs % 60, game.score[1]], 23, white)
	if game.mobile:
		var jc := Vector2(0.13,0.79) * size
		draw_circle(jc, 75*u, Color(0.07,0.1,0.13,0.34))
		draw_arc(jc, 75*u, 0, TAU, 48, Color(1,1,1,0.35), 2*u)
		draw_circle(jc + move_vector * 48*u, 27*u, Color(0.85,0.9,0.93,0.5))
		for key in controls:
			var p := center(key)
			var r := radius(key)
			draw_circle(p, r, Color(0.9,0.55,0.19,0.55) if held(key) else Color(0.06,0.09,0.12,game.touch_opacity))
			draw_arc(p, r, 0, TAU, 32, Color(1,1,1,0.45), 2*u)
			var font := ThemeDB.fallback_font
			var fs := maxi(11, int(19*u))
			var label := str(titles[key])
			var width := font.get_string_size(label, HORIZONTAL_ALIGNMENT_LEFT, -1, fs).x
			draw_string(font, p + Vector2(-width/2,fs*0.34), label, HORIZONTAL_ALIGNMENT_LEFT, -1, fs, white)
