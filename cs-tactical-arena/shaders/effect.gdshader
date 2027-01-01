shader_type spatial;
render_mode unshaded, cull_disabled, depth_draw_never, blend_mix;
uniform int effect_kind = 0;
float grain(vec2 p) {
	return fract(sin(dot(p,vec2(12.9898,78.233)))*43758.5453);
}
void fragment() {
	vec2 p = UV*2.0-1.0;
	float r = length(p);
	float n = grain(floor(UV*42.0));
	if (effect_kind == 1) {
		float a = (1.0-smoothstep(0.12,1.0,r))*(0.65+0.35*n);
		ALBEDO = mix(vec3(1.0,0.26,0.025),vec3(1.0,0.85,0.35),clamp(1.0-r,0.0,1.0));
		EMISSION = ALBEDO*2.0;
		ALPHA = a;
	} else {
		ALBEDO = vec3(0.08,0.065,0.05);
		ALPHA = (1.0-smoothstep(0.48,0.9,r+n*0.15))*0.72;
	}
}
