// A fire with depth (scripts/flame.gd): the eye's ray is walked through a small volume of flame, so it
// is as round from above as from the side, and never repeats. It is drawn on a quad that faces the
// eye through the fire's middle, so what stands nearer than that hides it, and nothing needs the
// depth of the scene, which a phone's browser would have to copy.
shader_type spatial;
render_mode unshaded, blend_premul_alpha, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;

uniform sampler2D noise : filter_linear_mipmap, repeat_enable;
uniform vec2 size = vec2(0.5, 1.5);  // metres: across the base, and to the highest tip
uniform float seed = 0.0;            // so no two burn alike
uniform float speed = 1.0;           // how fast the flame climbs, in its own heights
uniform float ragged = 1.0;          // 0 a candle's one still drop, 1 a campfire's torn tongues
uniform int steps = 16;

varying vec3 at;            // on the quad, from the fire's foot, in metres
varying flat vec3 eye;      // the same for the eye

void vertex() {
	vec3 foot = MODEL_MATRIX[3].xyz;
	vec3 middle = foot + vec3(0.0, size.y * 0.5, 0.0);
	vec3 back = normalize(MAIN_CAM_INV_VIEW_MATRIX[3].xyz - middle);
	vec3 right = cross(vec3(0.0, 1.0, 0.0), back);
	right = length(right) > 0.001 ? normalize(right) : vec3(1.0, 0.0, 0.0);
	vec3 up = cross(back, right);
	// The volume's outline from here, and a little over for perspective.
	float tall = length(vec2(size.y * 0.5 * up.y, size.x * back.y));
	at = middle - foot + (right * VERTEX.x * size.x + up * VERTEX.y * tall) * 2.3;
	eye = MAIN_CAM_INV_VIEW_MATRIX[3].xyz - foot;
	MODELVIEW_MATRIX = VIEW_MATRIX;
	VERTEX = at + foot;
}

// How deep in the flame p is, under 0 outside it. p.y is 0 at the foot and 1 at the tip, p.xz 1 at
// the base's edge.
float flame(vec3 p, float t) {
	float y = p.y;
	// The whole leans one way and the other, the more the higher.
	vec2 sway = vec2(textureLod(noise, vec2(seed, y * 0.22 - t * 0.3), 0.0).r,
		textureLod(noise, vec2(y * 0.22 - t * 0.3, seed + 0.37), 0.0).r) - 0.5;
	vec2 q = p.xz + sway * y * mix(0.5, 1.9, ragged);
	// Tongues: here it burns high, there low, and that wanders.
	float reach = mix(0.95, 0.35 + 1.0 * textureLod(noise, q * 0.21 + vec2(seed, t * 0.13), 0.0).r, ragged);
	y /= reach;
	// Two sheets of noise, crossed, climb through it and tear its edge.
	float n = textureLod(noise, vec2(q.x * 0.30 + q.y * 0.13 + seed, p.y * 0.5 - t * 0.62), 0.0).r
		+ textureLod(noise, vec2(q.y * 0.33 - q.x * 0.11 - seed, p.y * 0.85 - t * 0.95), 0.0).r - 1.0;
	float wide = 0.8 * smoothstep(-0.2, 0.22, y) * pow(max(1.0 - y, 0.0), 0.8);
	return wide - length(q) + n * ragged * (0.45 + 0.8 * p.y) - max(y - 0.8, 0.0) * 1.5;
}

void fragment() {
	// Into the fire's own measure, where its bounds are a unit ball.
	vec3 scale = vec3(size.x, size.y * 0.5, size.x);
	vec3 from = (eye - vec3(0.0, scale.y, 0.0)) / scale;
	vec3 ray = (at - eye) / scale;
	float a = dot(ray, ray);
	float b = dot(from, ray);
	float hit = b * b - a * (dot(from, from) - 1.0);
	if (hit <= 0.0) {
		discard;
	}
	hit = sqrt(hit);
	float near = max((-b - hit) / a, 0.0);
	float stride = ((-b + hit) / a - near) / float(steps);
	float len = stride * length(ray);
	// Each pixel starts a little off its neighbours, or the steps show as shells.
	float jitter = fract(52.9829189 * fract(dot(FRAGCOORD.xy, vec2(0.06711056, 0.00583715))));
	float t = TIME * speed;
	vec3 glow = vec3(0.0);
	float cover = 0.0;
	for (int i = 0; i < steps; i++) {
		vec3 p = from + ray * (near + (float(i) + jitter) * stride);
		float height = p.y * 0.5 + 0.5;
		// Gone by the volume's edge, or the edge would cut it round.
		float deep = flame(vec3(p.x, height, p.z), t) - smoothstep(0.75, 1.0, dot(p, p));
		if (deep > 0.0) {
			// Hottest at the heart and low down, red where it thins out.
			float heat = clamp(deep * 1.9 * (1.3 - height), 0.0, 1.0);
			vec3 colour = mix(vec3(0.55, 0.035, 0.002), vec3(1.0, 0.23, 0.015), smoothstep(0.0, 0.3, heat));
			colour = mix(colour, vec3(1.25, 0.66, 0.16), smoothstep(0.2, 0.75, heat));
			colour = mix(colour, vec3(1.5, 1.15, 0.55), smoothstep(0.7, 1.0, heat));
			float thick = 1.0 - exp(-len * (0.7 + 5.0 * heat) * smoothstep(0.0, 0.2, deep)
				* smoothstep(0.0, 0.12, height));
			glow += (1.0 - cover) * thick * colour;
			cover += (1.0 - cover) * thick;
		}
	}
	// Premultiplied: the thin edges mostly add their light, the heart covers what is behind.
	ALBEDO = glow * 1.1;
#if CURRENT_RENDERER != RENDERER_COMPATIBILITY
	// The film's curve there flattens the flame and turns its orange to cream: more contrast going in.
	ALBEDO = pow(ALBEDO, vec3(1.5)) * vec3(0.85, 0.44, 0.05);
#endif
	ALPHA = cover * smoothstep(0.0, 0.8, cover);
}
