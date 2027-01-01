extends Node3D
## An original, compact Dust 2-inspired reconstruction. Coordinates are in 2 m cells.

const SURFACE := preload("res://shaders/surface.gdshader")
const CELL := 2.0
const SITE_A := Vector2(32,-40)
const SITE_B := Vector2(-34,-40)
const AREAS: Array[Rect2i] = [
	Rect2i(-7,20,14,7),    # T spawn
	Rect2i(5,15,10,9),     # outside Long
	Rect2i(10,11,5,9),     # Long doors
	Rect2i(14,-10,8,25),   # Long
	Rect2i(19,5,5,10),    # Pit
	Rect2i(12,-18,11,10),  # Long corner / ramp
	Rect2i(9,-26,15,10),   # A site
	Rect2i(4,-22,8,8),     # Short A
	Rect2i(3,-15,5,19),     # Catwalk
	Rect2i(-4,-21,8,43),   # Mid
	Rect2i(-14,-24,25,7), # CT mid
	Rect2i(-7,-28,17,7),   # CT spawn
	Rect2i(-24,-27,13,12), # B site
	Rect2i(-15,-22,7,5),   # B doors
	Rect2i(-23,-19,8,8),   # upper tunnel exit
	Rect2i(-23,-14,8,23),  # Upper tunnels
	Rect2i(-23,7,13,11),   # outside tunnels
	Rect2i(-17,2,7,9),     # tunnel entry
	Rect2i(-15,-3,12,7),   # Lower tunnels
	Rect2i(-15,-10,6,9),   # tunnel stairs
]
var solids: Array[Rect2] = []
var grid := AStarGrid2D.new()
var cells: Dictionary = {}
var mats: Dictionary = {}
var batches: Dictionary = {}
var collision := StaticBody3D.new()
var unit_box := BoxMesh.new()
var rng := RandomNumberGenerator.new()

func height_at(x: float, z: float) -> float:
	var a := smoothstep(1.0,9.0,x) * (1.0-smoothstep(-19.0,1.0,z)) * 2.8
	var b := (1.0-smoothstep(-21.0,-13.0,x)) * (1.0-smoothstep(-20.0,-9.0,z)) * 0.8
	var pit := smoothstep(18.5,21.5,x) * smoothstep(4.0,8.0,z) * (1.0-smoothstep(12.0,16.0,z)) * 1.2
	return a + b - pit

func floor_y(p: Vector2) -> float:
	return height_at(p.x / CELL,p.y / CELL)

func create_material(key: String, scale_value: float, metal: float = 0.0) -> void:
	var m := ShaderMaterial.new()
	m.shader = SURFACE
	for channel in ["color","normal","rough"]:
		var tex: Texture2D = load("res://assets/materials/%s_%s.png" % [key,channel])
		m.set_shader_parameter(channel + "_map",tex)
	m.set_shader_parameter("tile_scale",scale_value)
	m.set_shader_parameter("normal_strength",0.7)
	m.set_shader_parameter("metallic_amount",metal)
	mats[key] = m

func stamp(key: String, mesh: Mesh, transform: Transform3D) -> void:
	var sector := Vector2i(floori(transform.origin.x/24),floori(transform.origin.z/24))
	var batch_key := "%s:%d:%d" % [key,sector.x,sector.y]
	if not batches.has(batch_key):
		var batch := SurfaceTool.new()
		batch.begin(Mesh.PRIMITIVE_TRIANGLES)
		batches[batch_key] = batch
	var st: SurfaceTool = batches[batch_key]
	st.append_from(mesh,0,transform)

func block(key: String, at: Vector3, size: Vector3, solid: bool = false, rotation: Basis = Basis.IDENTITY, nav_block: bool = true) -> void:
	var basis := rotation * Basis.from_scale(size)
	stamp(key,unit_box,Transform3D(basis,at))
	if solid:
		var shape := CollisionShape3D.new()
		var box := BoxShape3D.new()
		box.size = size
		shape.shape = box
		shape.transform = Transform3D(rotation,at)
		collision.add_child(shape)
		if nav_block and rotation.is_equal_approx(Basis.IDENTITY):
			solids.append(Rect2(at.x-size.x/2,at.z-size.z/2,size.x,size.z))

func terrain() -> void:
	var st := SurfaceTool.new()
	st.begin(Mesh.PRIMITIVE_TRIANGLES)
	for key in cells:
		var c: Vector2i = key
		for corner in [Vector2(0,0),Vector2(1,0),Vector2(0,1),Vector2(1,0),Vector2(1,1),Vector2(0,1)]:
			var p: Vector2 = (Vector2(c)+corner)*CELL
			var h := floor_y(p)
			var dx := (floor_y(p+Vector2(0.1,0))-floor_y(p-Vector2(0.1,0)))/0.2
			var dz := (floor_y(p+Vector2(0,0.1))-floor_y(p-Vector2(0,0.1)))/0.2
			st.set_normal(Vector3(-dx,1,-dz).normalized())
			st.set_uv(p*0.2)
			st.add_vertex(Vector3(p.x,h,p.y))
	var mesh := st.commit()
	var floor_mesh := MeshInstance3D.new()
	floor_mesh.mesh = mesh
	floor_mesh.material_override = mats["sand"]
	add_child(floor_mesh)
	var shape := CollisionShape3D.new()
	shape.shape = mesh.create_trimesh_shape()
	collision.add_child(shape)

func wall_segment(horizontal: bool, coord: int, start: int, finish: int, side: int) -> void:
	var length := (finish-start)*CELL
	var along := (start+finish)*CELL*0.5
	var fixed := coord*CELL
	var pos := Vector3(along,0,fixed) if horizontal else Vector3(fixed,0,along)
	var dims := Vector3(length+0.6,10,0.9) if horizontal else Vector3(0.9,10,length+0.6)
	pos.y = 1.5
	block("stone",pos,dims,true)
	# Layered plinth, belt course and coping on the visible face.
	var inward := Vector3(0,0,side) if horizontal else Vector3(side,0,0)
	for data in [[-0.8,0.8,0.20],[3.3,0.18,0.15],[6.55,0.28,0.28]]:
		var v: Vector3 = pos + inward * (0.45+data[2]*0.5)
		v.y = data[0]
		var d := Vector3(length+0.65,data[1],data[2]) if horizontal else Vector3(data[2],data[1],length+0.65)
		block("concrete",v,d)
	if length < 7:
		return
	# Recess-like shutters, sills and pilasters along long façades.
	var count := int(length / 6)
	for i in range(count):
		var t := (float(i)+0.5)/float(count)
		var center := Vector3(along-length/2+length*t,0,fixed) if horizontal else Vector3(fixed,0,along-length/2+length*t)
		center += inward * 0.465
		var h := maxf(-0.2,floor_y(Vector2(center.x,center.z)))
		var window := center
		window.y = h+3.0
		block("wood",window,Vector3(1.35,1.35,0.07) if horizontal else Vector3(0.07,1.35,1.35))
		for yoff in [-0.76,0.76]:
			var sill := window + Vector3(0,yoff,0) + inward*0.05
			block("concrete",sill,Vector3(1.65,0.16,0.24) if horizontal else Vector3(0.24,0.16,1.65))
		var pillar := center + (Vector3(2.5,0,0) if horizontal else Vector3(0,0,2.5))
		pillar.y = h+2.0
		block("stone",pillar,Vector3(0.28,4.2,0.23) if horizontal else Vector3(0.23,4.2,0.28))

func boundaries() -> void:
	var edges: Dictionary = {}
	for key in cells:
		var c: Vector2i = key
		for d in [Vector2i.UP,Vector2i.DOWN,Vector2i.LEFT,Vector2i.RIGHT]:
			if cells.has(c+d):
				continue
			var horizontal: bool = d.y != 0
			var coord: int = c.y + (1 if d.y > 0 else 0) if horizontal else c.x + (1 if d.x > 0 else 0)
			var side: int = -d.y if horizontal else -d.x
			var id := Vector3i(1 if horizontal else 0,coord,side)
			if not edges.has(id):
				edges[id] = []
			edges[id].append(c.x if horizontal else c.y)
	for key in edges:
		var id: Vector3i = key
		var values: Array = edges[key]
		values.sort()
		var start: int = values[0]
		var last: int = start
		for i in range(1,values.size()):
			var n: int = values[i]
			if n != last+1:
				wall_segment(id.x == 1,id.y,start,last+1,id.z)
				start = n
			last = n
		wall_segment(id.x == 1,id.y,start,last+1,id.z)

func gate(p: Vector2, width: float, along_x: bool) -> void:
	var h := floor_y(p)
	var dir := Vector3.RIGHT if along_x else Vector3.BACK
	var center := Vector3(p.x,h,p.y)
	for s in [-1,1]:
		var post: Vector3 = center + dir*s*(width/2+0.35)
		block("stone",post+Vector3.UP*2.0,Vector3(0.8,4,0.8),true)
		block("concrete",post+Vector3.UP*3.85,Vector3(1.0,0.25,1.0))
		# Short open door leaves remain against the side posts.
		var leaf: Vector3 = post - dir*s*0.35 + (Vector3.BACK if along_x else Vector3.RIGHT)*0.85
		block("wood",leaf+Vector3.UP*1.55,Vector3(0.16,3.0,1.65) if along_x else Vector3(1.65,3.0,0.16),true)
	# Individual voussoirs form a shallow stone arch above the passage.
	var turn := Basis.IDENTITY if along_x else Basis(Vector3.UP,PI/2)
	for i in range(13):
		var t := (float(i)+0.5)*PI/13.0
		var local := Vector3(cos(t)*width/2,2.7+sin(t)*1.9,0)
		var tangent := Vector2(-sin(t)*width/2,cos(t)*1.9)
		var rot := turn * Basis(Vector3.BACK,atan2(tangent.y,tangent.x))
		block("stone",center+turn*local,Vector3(tangent.length()*PI/13+0.12,0.55,0.95),true,rot,false)
	block("concrete",center+Vector3.UP*4.85,Vector3(1.05,0.20,1.08) if not along_x else Vector3(1.05,0.20,1.08))

func cover(p: Vector2, dimensions: Vector3) -> void:
	var h := floor_y(p)
	var center := Vector3(p.x,h+dimensions.y/2,p.y)
	block("wood",center,dimensions,true)
	for y in [-0.38,0.38]:
		block("metal",center+Vector3.UP*dimensions.y*y,Vector3(dimensions.x+0.06,0.10,dimensions.z+0.06))
	for x in [-0.39,0.39]:
		block("wood",center+Vector3(dimensions.x*x,0,-dimensions.z/2-0.04),Vector3(0.14,dimensions.y,0.10))

func _ready() -> void:
	rng.seed = 4202
	for area in AREAS:
		for x in range(area.position.x,area.end.x):
			for z in range(area.position.y,area.end.y):
				cells[Vector2i(x,z)] = true
	create_material("stone",0.22)
	create_material("sand",0.27)
	create_material("concrete",0.32)
	create_material("wood",0.38)
	create_material("metal",0.42,0.72)
	collision.collision_layer = 1
	collision.collision_mask = 0
	add_child(collision)
	terrain()
	boundaries()
	gate(Vector2(24,30),7,true)
	gate(Vector2(0,-38),6,true)
	gate(Vector2(-25,-39),5,false)
	# Flanking walls keep the mid and B passages defined at ground level.
	for data in [[Vector2(-7.5,-38),Vector3(7.5,4.7,0.9)],
		[Vector2(6,-38),Vector3(5,4.7,0.9)],
		[Vector2(-25,-48),Vector3(0.9,4.7,8)],
		[Vector2(-25,-36),Vector3(0.9,4.7,1.8)]]:
		var p: Vector2 = data[0]
		var size: Vector3 = data[1]
		block("stone",Vector3(p.x,floor_y(p)+size.y/2,p.y),size,true)
	# B window has a sill and open frame facing CT mid.
	var win := Vector2(-25,-33)
	var wh := floor_y(win)
	block("stone",Vector3(win.x,wh+0.48,win.y),Vector3(0.8,0.96,3.8),true)
	for dz in [-1.75,1.75]:
		block("stone",Vector3(win.x,wh+2.0,win.y+dz),Vector3(0.8,3.1,0.45),true)
	block("concrete",Vector3(win.x,wh+3.6,win.y),Vector3(0.9,0.4,4.0))
	# Tunnel ceilings and regularly spaced structural ribs.
	block("stone",Vector3(-38,5.25,-5),Vector3(14,0.7,43),true,Basis.IDENTITY,false)
	for z in range(-24,17,5):
		block("concrete",Vector3(-38,4.77,z),Vector3(14.1,0.28,0.46))
	block("stone",Vector3(-18,5.0,1),Vector3(16,0.7,6),true,Basis.IDENTITY,false)
	# Shallow stone treads on the continuous Catwalk ramp.
	for z in range(-30,-7):
		var p := Vector2(10,z)
		var h := floor_y(p+Vector2(0,-0.45))
		block("concrete",Vector3(p.x,h-0.035,p.y),Vector3(2.4,0.13,0.92))
	for p in [Vector2(39,-44),Vector2(42,-37),Vector2(-42,-46),Vector2(-31,-47),Vector2(1,5),Vector2(17,-4),Vector2(-27,-36),Vector2(34,-32)]:
		cover(p,Vector3(2.1,1.7,2.0))
	cover(Vector2(40,0),Vector3(1.8,1.5,2.0)) # Xbox
	cover(Vector2(40,-44),Vector3(2.0,2.8,2.0))
	for data in [[SITE_A,"A"],[SITE_B,"B"]]:
		var p: Vector2 = data[0]
		var label := Label3D.new()
		label.text = data[1]
		label.font_size = 100
		label.pixel_size = 0.022
		label.outline_size = 0
		label.modulate = Color("#a94e31")
		label.rotation.x = -PI/2
		label.position = Vector3(p.x,floor_y(p)+0.09,p.y)
		add_child(label)
	# Flush the material batches into five draw surfaces.
	for key in batches:
		var st: SurfaceTool = batches[key]
		var mesh := st.commit()
		if mesh and mesh.get_surface_count() > 0:
			var instance := MeshInstance3D.new()
			instance.mesh = mesh
			instance.material_override = mats[str(key).get_slice(":",0)]
			add_child(instance)
	grid.region = Rect2i(-24,-28,48,55)
	grid.cell_size = Vector2.ONE*CELL
	grid.diagonal_mode = AStarGrid2D.DIAGONAL_MODE_NEVER
	grid.update()
	for x in range(-24,24):
		for z in range(-28,27):
			var c := Vector2i(x,z)
			var p := Vector2(x*CELL,z*CELL)
			var blocked := not cells.has(c)
			for r in solids:
				if r.grow(0.45).has_point(p):
					blocked = true
					break
			if blocked:
				grid.set_point_solid(c,true)

func route(from: Vector3, to: Vector3) -> PackedVector2Array:
	var a := Vector2i(roundi(from.x/CELL),roundi(from.z/CELL))
	var b := Vector2i(roundi(to.x/CELL),roundi(to.z/CELL))
	a = nearest_open(a)
	b = nearest_open(b)
	if not grid.is_in_boundsv(a) or not grid.is_in_boundsv(b):
		return PackedVector2Array()
	var ids := grid.get_id_path(a,b)
	var result := PackedVector2Array()
	for id in ids:
		result.append(Vector2(id))
	return result

func nearest_open(p: Vector2i) -> Vector2i:
	if grid.is_in_boundsv(p) and not grid.is_point_solid(p):
		return p
	for radius in range(1,5):
		for x in range(-radius,radius+1):
			for y in range(-radius,radius+1):
				var q := p+Vector2i(x,y)
				if grid.is_in_boundsv(q) and not grid.is_point_solid(q):
					return q
	return Vector2i(-100,-100)

func spawn_point(team: int, index: int) -> Vector3:
	var x := float((index%5)-2)*1.5
	var z := -51.0+float(index/5)*2 if team == 0 else 49.0-float(index/5)*2
	return Vector3(x,floor_y(Vector2(x,z))+0.2,z)

func roam_point() -> Vector3:
	var keys := cells.keys()
	for i in range(20):
		var c: Vector2i = keys[rng.randi_range(0,keys.size()-1)]
		if not grid.is_point_solid(c):
			var p := Vector2(c)*CELL
			return Vector3(p.x,floor_y(p)+0.2,p.y)
	return spawn_point(0,0)
