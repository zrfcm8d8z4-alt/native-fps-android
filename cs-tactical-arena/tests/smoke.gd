extends SceneTree

func _initialize() -> void:
	call_deferred("run_test")

func run_test() -> void:
	var game = load("res://scenes/main.tscn").instantiate()
	root.add_child(game)
	await process_frame
	if ProjectSettings.get_setting("display/window/handheld/orientation") != DisplayServer.SCREEN_SENSOR_LANDSCAPE:
		push_error("Landscape sensor orientation required")
		quit(1)
		return
	game.open_settings()
	await process_frame
	if game.mode != "settings":
		push_error("Settings failed")
		quit(1)
		return
	game.return_from_settings()
	game.bots = 10
	game.start_match()
	for i in range(150):
		await physics_frame
	if game.actors.size() != 11 or not is_instance_valid(game.player):
		push_error("Match failed to spawn all actors")
		quit(1)
		return
	if not game.hud.minimap.visible:
		push_error("Minimap failed")
		quit(1)
		return
	game.hud.minimap.expanded = true
	await process_frame
	game.hud.minimap.expanded = false
	game.player.hit(1000)
	if game.player.alive:
		push_error("Damage failed")
		quit(1)
		return
	game.end_round(1)
	await process_frame
	if game.score[1] != 1:
		push_error("Round scoring failed")
		quit(1)
		return
	game.start_round()
	await physics_frame
	game.open_pause()
	if game.mode != "pause":
		push_error("Pause failed")
		quit(1)
		return
	print("Smoke test passed: 10 bots, damage, scoring, restart, pause")
	quit()
