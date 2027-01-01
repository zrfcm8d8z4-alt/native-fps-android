extends Node3D
## Articulated, original low-cost character with speed-driven joint animation.

var torso := Node3D.new()
var head := Node3D.new()
var hips: Array[Node3D] = []
var knees: Array[Node3D] = []
var feet: Array[Node3D] = []
var shoulders: Array[Node3D] = []
var elbows: Array[Node3D] = []
var phase := 0.0
var blend := 0.0
var crouch_blend := 0.0
var fall := 0.0
var team := 0
static var shared: Dictionary = {}
static var sphere := SphereMesh.new()

func joint(parent: Node3D, at: Vector3) -> Node3D:
	var j := Node3D.new()
	j.position = at
	parent.add_child(j)
	return j

func cloth(color: Color, fabric: bool = true) -> StandardMaterial3D:
	var key := str(color) + str(fabric)
	if shared.has(key):
		return shared[key]
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	m.roughness = 0.88 if fabric else 0.64
	if fabric:
		m.albedo_texture = preload("res://assets/materials/fabric_color.png")
		m.normal_enabled = true
		m.normal_texture = preload("res://assets/materials/fabric_normal.png")
		m.normal_scale = 0.5
		m.roughness_texture = preload("res://assets/materials/fabric_rough.png")
	shared[key] = m
	return m

func oval(parent: Node3D, at: Vector3, dimensions: Vector3, mat: Material) -> MeshInstance3D:
	var m := MeshInstance3D.new()
	m.mesh = sphere
	m.position = at
	m.scale = dimensions
	m.material_override = mat
	parent.add_child(m)
	return m

func build(side: int) -> void:
	team = side
	sphere.radius = 0.5
	sphere.height = 1.0
	sphere.radial_segments = 16
	sphere.rings = 8
	var uniform := cloth(Color("#465968") if side == 0 else Color("#876443"))
	var shade := cloth(Color("#303b43") if side == 0 else Color("#62523d"))
	var vest := cloth(Color("#34444e") if side == 0 else Color("#66503a"))
	var leather := cloth(Color("#272c2e"),false)
	var skin := cloth(Color("#b18a6b"),false)
	var lens := cloth(Color("#263e46"),false)
	lens.roughness = 0.24
	oval(self,Vector3(0,0.91,0),Vector3(0.52,0.29,0.34),shade)
	torso.position = Vector3(0,0.97,0)
	add_child(torso)
	oval(torso,Vector3(0,0.25,0),Vector3(0.66,0.68,0.37),uniform)
	oval(torso,Vector3(0,0.29,-0.13),Vector3(0.56,0.54,0.24),vest)
	oval(torso,Vector3(0,0.30,0.15),Vector3(0.52,0.52,0.18),vest)
	for s in [-1,1]:
		oval(torso,Vector3(s*0.23,0.48,-0.11),Vector3(0.12,0.22,0.13),shade)
		oval(torso,Vector3(s*0.15,0.18,-0.235),Vector3(0.15,0.23,0.095),shade)
	oval(torso,Vector3(0,0.56,0),Vector3(0.33,0.17,0.31),shade)
	head.position = Vector3(0,0.58,0)
	torso.add_child(head)
	oval(head,Vector3(0,0.18,-0.015),Vector3(0.29,0.39,0.30),skin)
	oval(head,Vector3(0,0.30,0.015),Vector3(0.36,0.26,0.37),vest if side == 0 else uniform)
	oval(head,Vector3(0,0.22,-0.15),Vector3(0.30,0.12,0.10),lens)
	# A compact stylized game prop held across the chest.
	oval(torso,Vector3(0.10,0.26,-0.37),Vector3(0.15,0.16,0.63),leather)
	if side == 1:
		oval(head,Vector3(0,0.08,-0.04),Vector3(0.30,0.20,0.30),shade)
	for s in [-1,1]:
		var hip := joint(self,Vector3(s*0.145,0.91,0))
		hips.append(hip)
		oval(hip,Vector3(0,-0.215,0),Vector3(0.235,0.51,0.26),uniform)
		var knee := joint(hip,Vector3(0,-0.43,0))
		knees.append(knee)
		oval(knee,Vector3(0,-0.18,0),Vector3(0.19,0.43,0.21),uniform)
		oval(knee,Vector3(0,-0.015,-0.095),Vector3(0.17,0.19,0.10),shade)
		var foot := joint(knee,Vector3(0,-0.39,0))
		feet.append(foot)
		oval(foot,Vector3(0,-0.025,-0.065),Vector3(0.205,0.15,0.37),leather)
		var shoulder := joint(torso,Vector3(s*0.32,0.44,0))
		shoulders.append(shoulder)
		oval(shoulder,Vector3(0,-0.15,0),Vector3(0.21,0.39,0.23),uniform)
		var elbow := joint(shoulder,Vector3(0,-0.31,0))
		elbows.append(elbow)
		oval(elbow,Vector3(0,-0.15,0),Vector3(0.16,0.35,0.18),shade)
		oval(elbow,Vector3(0,-0.33,0),Vector3(0.15,0.19,0.16),leather)

func animate(dt: float, speed: float, grounded: bool, crouching: bool, dead: bool, flinch: float) -> void:
	if dead:
		fall = minf(1,fall+dt*1.7)
		var ease := smoothstep(0,1,fall)
		rotation.x = lerpf(0,1.35,ease)
		position.y = -0.18*ease
		return
	blend = move_toward(blend,clampf(speed/3.2,0,1),dt*5)
	crouch_blend = move_toward(crouch_blend,1.0 if crouching else 0.0,dt*4)
	phase = fmod(phase + dt * speed * 2.5, TAU)
	var jump := 0.28 if not grounded else 0.0
	for i in range(2):
		var wave := sin(phase + float(i)*PI)
		hips[i].rotation.x = wave*0.68*blend + crouch_blend*0.58 + jump
		knees[i].rotation.x = -maxf(0,-wave)*0.82*blend - crouch_blend*0.9 - jump
		feet[i].rotation.x = -(hips[i].rotation.x+knees[i].rotation.x)*0.6
		shoulders[i].rotation.x = 0.72 - wave*0.20*blend
		elbows[i].rotation.x = 0.75
	position.y = -0.13*crouch_blend + absf(sin(phase))*0.018*blend
	torso.rotation.x = 0.07*blend + crouch_blend*0.12 - flinch*0.45
	torso.rotation.y = sin(phase)*0.045*blend
	head.rotation.y = -sin(phase)*0.025*blend
