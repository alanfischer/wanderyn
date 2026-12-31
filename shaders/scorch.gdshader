// What a big fire has done to the wood and ground it stands on (scripts/scorch.gd): singed at the edge,
// then charred black and cracked, with embers in the cracks under the flame. Laid over the level's own
// triangles, as Godot's decals are not in the Compatibility renderer (the browser's).
shader_type spatial;
render_mode unshaded, blend_premul_alpha, depth_draw_never, cull_disabled, shadows_disabled;

uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
uniform float radius = 0.8;  // metres

varying vec3 at;      // from the fire's foot, metres
varying vec3 facing;

void vertex() {
	at = VERTEX;
	facing = NORMAL;
	// A hair nearer the eye than the surface it lies on.
	vec4 seen = MODELVIEW_MATRIX * vec4(VERTEX, 1.0);
	seen.xyz *= 0.997;
	POSITION = PROJECTION_MATRIX * seen;
}

vec2 hash(vec2 p) {
	p = fract(p * vec2(0.1031, 0.1030) + 0.137);
	p += dot(p, p.yx + 33.33);
	return fract((p.xx + p.yx) * p.yx);
}

// How far uv is from the nearest crack: the borders of irregular cells, as burnt wood splits.
float crack(vec2 uv) {
	vec2 cell = floor(uv);
	vec2 f = uv - cell;
	float first = 8.0;
	float second = 8.0;
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			vec2 o = vec2(float(x), float(y));
			float d = length(o + 0.15 + 0.7 * hash(cell + o + 64.0) - f);
			second = min(second, max(d, first));
			first = min(first, d);
		}
	}
	return second - first;
}

void fragment() {
	vec3 n = abs(facing);
	vec2 uv = n.y > max(n.x, n.z) ? at.xz : (n.x > n.z ? at.zy : at.xy);
	float rough = texture(noise, uv * 0.9).r;
	float fine = texture(noise, uv * 3.1 + 0.4).r;
	// Flames climb: what is above the foot burns from further off than what is below it.
	float far = length(at * vec3(1.0, at.y > 0.0 ? 0.6 : 1.0, 1.0)) / radius
		+ (rough - 0.5) * 0.28 + (fine - 0.5) * 0.07;
	float singed = 1.0 - smoothstep(0.5, 1.0, far);
	if (singed <= 0.0) {
		discard;
	}
	float burnt = 1.0 - smoothstep(0.42, 0.85, far);
	float split = crack(uv * 13.0 + (rough - 0.5) * 1.5);

	vec3 colour = mix(vec3(0.045, 0.018, 0.007), vec3(0.012, 0.010, 0.009), burnt);
	// The tops of the char catch the light, and hold some ash.
	colour += burnt * smoothstep(0.1, 0.5, split) * mix(0.006, 0.045, smoothstep(0.5, 0.8, fine));
	colour *= mix(1.0, smoothstep(0.0, 0.14, split), burnt);
	float cover = max(singed * 0.8, burnt * 0.97);

	// Embers breathe, each patch in its own time.
	float breath = 0.55 + 0.45 * sin(TIME * 1.7 + rough * 25.0);
	float ember = (1.0 - smoothstep(0.0, 0.16, split)) * (1.0 - smoothstep(0.15, 0.55, far)) * breath;
	ALBEDO = colour * cover + vec3(1.0, 0.17, 0.012) * ember * 1.2;
	ALPHA = cover;
}
