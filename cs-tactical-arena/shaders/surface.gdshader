shader_type spatial;
render_mode diffuse_burley, specular_schlick_ggx;

uniform sampler2D color_map : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D normal_map : hint_normal, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2D rough_map : hint_default_white, filter_linear_mipmap_anisotropic, repeat_enable;
uniform float tile_scale = 0.25;
uniform float normal_strength = 0.6;
uniform float metallic_amount = 0.0;
varying vec3 world_pos;
varying vec3 world_normal;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = normalize(MODEL_NORMAL_MATRIX * NORMAL);
}
void fragment() {
	vec3 n = normalize(world_normal);
	vec3 w = pow(abs(n), vec3(5.0));
	w /= max(w.x + w.y + w.z, 0.0001);
	vec3 p = world_pos * tile_scale;
	vec2 ux = p.zy;
	vec2 uy = p.xz;
	vec2 uz = p.xy;
	// Axis-aligned faces usually need only one projection.
	vec3 albedo = vec3(0.0);
	float rough = 0.0;
	vec3 bump = vec3(0.0);
	if (w.x > 0.001) {
		albedo += texture(color_map, ux).rgb*w.x;
		rough += texture(rough_map, ux).r*w.x;
		vec2 b = texture(normal_map, ux).rg*2.0-1.0;
		bump += vec3(0.0,b.y,b.x)*w.x;
	}
	if (w.y > 0.001) {
		albedo += texture(color_map, uy).rgb*w.y;
		rough += texture(rough_map, uy).r*w.y;
		vec2 b = texture(normal_map, uy).rg*2.0-1.0;
		bump += vec3(b.x,0.0,b.y)*w.y;
	}
	if (w.z > 0.001) {
		albedo += texture(color_map, uz).rgb*w.z;
		rough += texture(rough_map, uz).r*w.z;
		vec2 b = texture(normal_map, uz).rg*2.0-1.0;
		bump += vec3(b.x,b.y,0.0)*w.z;
	}
	bump -= n * dot(n, bump);
	vec3 perturbed = normalize(n + bump * normal_strength);
	NORMAL = normalize((VIEW_MATRIX * vec4(perturbed, 0.0)).xyz);
	ALBEDO = albedo;
	ROUGHNESS = clamp(rough, 0.12, 1.0);
	METALLIC = metallic_amount;
}
