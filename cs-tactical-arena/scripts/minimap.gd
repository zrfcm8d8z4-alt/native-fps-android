extends Control

var game
var hud
var expanded := false
var rotate_map := true
var enabled := true
var scale_setting := 1.0

func _ready() -> void:
	mouse_filter = Control.MOUSE_FILTER_IGNORE
	clip_contents = true

func _process(_dt: float) -> void:
	enabled = game.show_map if game else false
	rotate_map = game.rotate_map if game else false
	scale_setting = game.map_size if game else 1.0
	visible = enabled and game and game.playing()
	if not visible:
		return
	var u: float = hud.unit()
	if expanded:
		size = Vector2(620,520) * u
		position = (hud.size - size) * 0.5
	else:
		size = Vector2(210,210) * u * scale_setting
		position = Vector2(18,18) * u
	queue_redraw()

func project_point(p: Vector2, factor: float, angle: float) -> Vector2:
	return size * 0.5 + (p * factor).rotated(angle)

func _draw() -> void:
	if not game or not is_instance_valid(game.player):
		return
	var u: float = hud.unit()
	var angle := 0.0
	if rotate_map and not expanded:
		angle = game.player.yaw
	var extent := 155.0 if absf(angle) > 0.001 else 116.0
	var factor := minf(size.x, size.y) * 0.88 / extent
	draw_rect(Rect2(Vector2.ZERO,size),Color(0.035,0.06,0.08,0.88))
	for area: Rect2i in game.arena.AREAS:
		var r := Rect2(area.position * 2, area.size * 2)
		var corners := PackedVector2Array()
		for p in [r.position,Vector2(r.end.x,r.position.y),r.end,Vector2(r.position.x,r.end.y)]:
			corners.append(project_point(p,factor,angle))
		draw_colored_polygon(corners,Color("#625849"))
	for rect: Rect2 in game.arena.solids:
		var corners := PackedVector2Array()
		for p in [rect.position, Vector2(rect.end.x,rect.position.y), rect.end, Vector2(rect.position.x,rect.end.y)]:
			corners.append(project_point(p,factor,angle))
		draw_colored_polygon(corners,Color("#8c826d"))
	for data in [[game.arena.SITE_A,"A"],[game.arena.SITE_B,"B"]]:
		var p := project_point(data[0],factor,angle)
		draw_circle(p, 9*u if expanded else 7*u,Color("#b66a36"))
		draw_string(ThemeDB.fallback_font,p+Vector2(-4,5)*u,data[1],HORIZONTAL_ALIGNMENT_LEFT,-1,maxi(10,int(13*u)),Color.WHITE)
	for a in game.actors:
		if not is_instance_valid(a) or not a.alive or a.team != game.player.team:
			continue
		var p := project_point(Vector2(a.global_position.x,a.global_position.z),factor,angle)
		if a.human:
			var heading: float = -a.yaw + angle
			var tri := PackedVector2Array()
			for v in [Vector2(0,-9),Vector2(-6,6),Vector2(6,6)]:
				tri.append(p + (v*u).rotated(heading))
			draw_colored_polygon(tri,Color("#f4b65f"))
		else:
			draw_circle(p,4*u,Color("#73c5e1"))
	draw_rect(Rect2(Vector2.ZERO,size),Color(0.8,0.72,0.55,0.65),false,2*u)
	if expanded:
		draw_string(ThemeDB.fallback_font,Vector2(14,24)*u,"Карта  ·  M / касание для закрытия",HORIZONTAL_ALIGNMENT_LEFT,-1,maxi(12,int(17*u)),Color.WHITE)
