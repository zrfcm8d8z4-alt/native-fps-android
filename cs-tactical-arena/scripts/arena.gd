extends Node3D

var solids: Array[Rect2] = []
var grid := AStarGrid2D.new()
var materials: Dictionary = {}
var grain: ImageTexture
var normal_map: ImageTexture
var rough_map: ImageTexture

func material(key: String, color: Color, rough: float = 0.9, textured: bool = true) -> StandardMaterial3D:
	if materials.has(key):
		return materials[key]
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = rough
	if textured:
		m.albedo_texture = grain
		m.normal_enabled = true
		m.normal_texture = normal_map
		m.normal_scale = 0.55
		m.roughness_texture = rough_map
		m.uv1_triplanar = true
		m.uv1_world_triplanar = true
		m.uv1_scale = Vector3.ONE * 0.32
	materials[key] = m
	return m

func box(pos: Vector3, dimensions: Vector3, mat: Material, solid: bool = true) -> void:
	var mesh := BoxMesh.new()
	mesh.size = dimensions
	mesh.material = mat
	var visual := MeshInstance3D.new()
	visual.mesh = mesh
	visual.position = pos
	add_child(visual)
	if solid:
		var body := StaticBody3D.new()
		body.position = pos
		body.collision_layer = 1
		body.collision_mask = 0
		var shape := CollisionShape3D.new()
		var resource := BoxShape3D.new()
		resource.size = dimensions
		shape.shape = resource
		body.add_child(shape)
		add_child(body)

func obstacle(x: float, z: float, w: float, d: float, h: float, mat: Material, base: float = 0.0) -> void:
	box(Vector3(x, base + h / 2.0, z), Vector3(w, h, d), mat)
	if base < 1.8:
		solids.append(Rect2(x - w / 2.0, z - d / 2.0, w, d))

func _ready() -> void:
	var noise := FastNoiseLite.new()
	noise.frequency = 0.085
	var image := Image.create(128, 128, false, Image.FORMAT_RGB8)
	for y in range(128):
		for x in range(128):
			var v := clampf(0.82 + noise.get_noise_2d(x, y) * 0.12 + sin(x * 37.1 + y * 17.7) * 0.035, 0.0, 1.0)
			image.set_pixel(x, y, Color(v, v, v))
	image.generate_mipmaps()
	grain = ImageTexture.create_from_image(image)
	var normals := Image.create(128,128,false,Image.FORMAT_RGB8)
	var roughness := Image.create(128,128,false,Image.FORMAT_RGB8)
	for y in range(128):
		for x in range(128):
			var dx := image.get_pixel((x+1)%128,y).r - image.get_pixel((x+127)%128,y).r
			var dy := image.get_pixel(x,(y+1)%128).r - image.get_pixel(x,(y+127)%128).r
			var n := Vector3(-dx*3,-dy*3,1).normalized()
			normals.set_pixel(x,y,Color(n.x*0.5+0.5,n.y*0.5+0.5,n.z*0.5+0.5))
			var r := clampf(0.7 + image.get_pixel(x,y).r*0.3,0,1)
			roughness.set_pixel(x,y,Color(r,r,r))
	normals.generate_mipmaps()
	roughness.generate_mipmaps()
	normal_map = ImageTexture.create_from_image(normals)
	rough_map = ImageTexture.create_from_image(roughness)
	var sand := material("sand", Color("#d2b37d"))
	var wall := material("wall", Color("#d3b88a"))
	var trim := material("trim", Color("#aa916b"))
	var concrete := material("concrete", Color("#8d8980"))
	var wood := material("wood", Color("#947045"))
	var metal := material("metal", Color("#536166"), 0.55)
	var paint := material("paint", Color("#9c4931"), 0.9, false)
	box(Vector3(0, -0.5, 0), Vector3(76, 1, 64), sand)
	obstacle(0, -31, 76, 2, 6, wall)
	obstacle(0, 31, 76, 2, 6, wall)
	obstacle(-37, 0, 2, 60, 6, wall)
	obstacle(37, 0, 2, 60, 6, wall)
	# Courtyards and central lanes
	var masonry: Array[Transform3D] = []
	for a in [
		[-24,-17,2,22,5], [-15,-22,16,2,5], [-8,-16,2,12,4],
		[-22,10,2,19,5], [-14,20,16,2,5], [-7,14,2,12,4],
		[17,-21,2,18,5], [25,-12,16,2,5], [29,-21,2,16,5],
		[15,20,2,18,5], [24,12,16,2,5], [29,22,2,14,5],
		[-1,-5,2,13,3.8], [5,7,2,12,3.8], [9,-15,2,11,4.5],
		[-13,-5,8,2,3], [-15,6,8,2,3], [14,3,7,2,3]
	]:
		obstacle(a[0], a[1], a[2], a[3], a[4], wall)
		# Narrow masonry coping
		box(Vector3(a[0], a[4] + 0.06, a[1]), Vector3(a[2] + 0.12, 0.12, a[3] + 0.12), trim, false)
		# Shallow stone courses on both long faces, drawn as one batch.
		var along_x: bool = a[2] > a[3]
		var length: float = a[2] if along_x else a[3]
		for face in [-1,1]:
			for level in [0.28, 1.65, 3.15]:
				if level >= a[4]:
					continue
				var at := Vector3(a[0],level,a[1])
				var dims: Vector3
				if along_x:
					at.z += face * (a[3]*0.5+0.012)
					dims = Vector3(length,0.045,0.035)
				else:
					at.x += face * (a[2]*0.5+0.012)
					dims = Vector3(0.035,0.045,length)
				masonry.append(Transform3D(Basis.from_scale(dims),at))
	var batch := MultiMesh.new()
	batch.transform_format = MultiMesh.TRANSFORM_3D
	batch.mesh = BoxMesh.new()
	batch.instance_count = masonry.size()
	for i in range(masonry.size()):
		batch.set_instance_transform(i,masonry[i])
	var courses := MultiMeshInstance3D.new()
	courses.multimesh = batch
	courses.material_override = trim
	add_child(courses)
	# Roofed passages with open ends
	for z in [-22.0, 23.0]:
		obstacle(0, z, 2, 9, 3.6, wall)
		obstacle(8, z, 2, 9, 3.6, wall)
		box(Vector3(4, 3.8, z), Vector3(10, 0.4, 9), trim)
	# Cover and crates
	for p in [Vector3(-29,0,-18), Vector3(-29,0,17), Vector3(23,0,-24), Vector3(23,0,23), Vector3(-4,0,2), Vector3(10,0,-5), Vector3(-17,0,-14), Vector3(-15,0,15)]:
		obstacle(p.x, p.z, 2.1, 2.1, 1.55, wood)
		for dy in [0.18, 1.32]:
			box(p + Vector3(0,dy,0), Vector3(2.16,0.12,2.16), metal, false)
	for p in [Vector3(-29,0,0), Vector3(21,0,0), Vector3(4,0,-8)]:
		obstacle(p.x, p.z, 3.8, 1.3, 1.0, concrete)
	# Low steps along the approach
	for i in range(4):
		var h := 0.15 * (i + 1)
		obstacle(-32 + i * 0.7, -8, 0.7, 3, h, concrete)
	# Site paint and lane markings
	for site in [Vector3(-30,0,-24), Vector3(25,0,26)]:
		box(site + Vector3(0,0.015,0), Vector3(3.5,0.02,0.18), paint, false)
		box(site + Vector3(-1.7,0.015,1), Vector3(0.18,0.02,2), paint, false)
	for sign_data in [[Vector3(-23,2.4,-12), "A  ›"], [Vector3(16,2.4,16), "‹  B"], [Vector3(-7,2.4,12), "MID"]]:
		var sign := Label3D.new()
		sign.text = sign_data[1]
		sign.position = sign_data[0]
		sign.font_size = 64
		sign.pixel_size = 0.009
		sign.modulate = Color("#94482e")
		sign.outline_size = 0
		sign.rotation.y = PI / 2
		add_child(sign)
	grid.region = Rect2i(-18, -15, 37, 31)
	grid.cell_size = Vector2(2, 2)
	grid.diagonal_mode = AStarGrid2D.DIAGONAL_MODE_NEVER
	grid.update()
	for x in range(-18, 19):
		for z in range(-15, 16):
			var p := Vector2(x * 2, z * 2)
			for r in solids:
				if r.grow(0.6).has_point(p):
					grid.set_point_solid(Vector2i(x,z), true)
					break

func route(from: Vector3, to: Vector3) -> PackedVector2Array:
	var a := Vector2i(roundi(from.x / 2), roundi(from.z / 2))
	var b := Vector2i(roundi(to.x / 2), roundi(to.z / 2))
	if not grid.is_in_boundsv(a) or not grid.is_in_boundsv(b):
		return PackedVector2Array()
	if grid.is_point_solid(a):
		a = nearest_open(a)
	if grid.is_point_solid(b):
		b = nearest_open(b)
	if not grid.is_in_boundsv(a) or not grid.is_in_boundsv(b):
		return PackedVector2Array()
	return grid.get_id_path(a, b)

func nearest_open(p: Vector2i) -> Vector2i:
	for radius in range(1, 4):
		for x in range(-radius, radius + 1):
			for y in range(-radius, radius + 1):
				var q := p + Vector2i(x,y)
				if grid.is_in_boundsv(q) and not grid.is_point_solid(q):
					return q
	return Vector2i(-100,-100)
