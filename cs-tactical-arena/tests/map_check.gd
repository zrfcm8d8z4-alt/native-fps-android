extends SceneTree

func _initialize() -> void:
	call_deferred("check")

func check() -> void:
	var game = load("res://scenes/main.tscn").instantiate()
	root.add_child(game)
	await physics_frame
	var arena = game.arena
	var ct: Vector3 = arena.spawn_point(0,0)
	var t: Vector3 = arena.spawn_point(1,0)
	var a := Vector3(32,3,-40)
	var b := Vector3(-34,1,-40)
	var mid := Vector3(0,0,0)
	for pair in [[t,a],[t,b],[ct,a],[ct,b],[mid,a],[mid,b],[t,ct]]:
		var path: PackedVector2Array = arena.route(pair[0],pair[1])
		if path.size() < 3:
			push_error("Disconnected map route: %s" % str(pair))
			quit(1)
			return
	game.bots = 10
	game.start_match()
	var starts: Array[Vector3] = []
	for actor in game.actors:
		starts.append(actor.global_position)
	for i in range(120):
		await physics_frame
	if game.player.global_position.y < -2:
		push_error("Player fell through terrain")
		quit(1)
		return
	var moved := false
	for i in range(1,game.actors.size()):
		if game.actors[i].global_position.distance_to(starts[i]) > 1:
			moved = true
	if not moved:
		push_error("Bots did not move")
		quit(1)
		return
	print("Map test passed: seven routes, terrain collision and bot movement")
	quit()
