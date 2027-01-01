extends SceneTree
func _initialize() -> void:
	for entry in [["res://shaders/surface.gdshader",6],["res://shaders/effect.gdshader",1]]:
		var shader: Shader = load(entry[0])
		if not shader or shader.get_shader_uniform_list().size() < entry[1]:
			push_error("Shader validation failed: %s" % entry[0])
			quit(1)
			return
	print("Shader validation passed")
	quit()
