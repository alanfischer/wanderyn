// The island's ground (scripts/terrain_look.gd puts it on the terrain's tiles): turf, soil, rock and
// shingle, each a texture sharp enough to stand on, laid where the terrain's own colour map is
// green, brown or pale, and round the sea. The colour map covers 200 m in 256 points, a blur up
// close, so it says only what lies where, and how dark. Shaded, wetted and snowed on by Overcast.
// GROUND_PLAIN, on a phone, leaves out the bumps, which are half of what it reads.
shader_type spatial;

#include "res://shaders/ground.gdshaderinc"

// Metres each covers before it repeats.
const vec4 TILE = vec4(2.3, 2.9, 3.6, 2.4);
// Far off, where repeats would show as rows, the same again this many times larger.
const float FAR = 5.3;

// The colour map as it is stored, sRGB on every renderer; in its alpha, the path people have worn
// (scripts/trail.gd).
uniform sampler2D colour_map : filter_linear_mipmap, repeat_disable;
void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
#ifdef GROUND_QUICK
	cloud_shade = cloud_sunlight(world_pos);
#endif
}

void fragment() {
	vec2 p = world_pos.xz;
	vec2 dx = dFdx(p);
	vec2 dy = dFdy(p);
	vec3 up = normalize((INV_VIEW_MATRIX * vec4(NORMAL, 0.0)).xyz);
	// Two noises, a few metres and half a metre across, -1 to 1.
	float broad = value_noise(p * 0.31) * 2.0 - 1.0;
	float fine = value_noise(p * 1.9 + 17.0) * 2.0 - 1.0;

	// What lies here. The colour map's edges are frayed by the noise, or its blur would show.
	vec3 map = texture(colour_map, UV + vec2(fine, broad) * 0.002).rgb;
	float path = texture(colour_map, UV + vec2(fine, -fine) * 0.0008).a;
	float luma = dot(map, vec3(0.299, 0.587, 0.114));
	float turf = clamp((map.g - max(map.r, map.b)) * 6.0 + 0.35 + 0.2 * fine, 0.0, 1.0);  // as the grass grows
	float pale = smoothstep(0.34, 0.56, luma + 0.06 * fine);
	float over_water = world_pos.y - water_level;
	float shore = 1.0 - smoothstep(0.55, 1.0, over_water + 0.3 * broad + 0.12 * fine);
	vec4 share = vec4(turf, (1.0 - turf) * (1.0 - pale), (1.0 - turf) * pale, 0.0);
	share = mix(share, vec4(0.0, 0.0, 1.0, 0.0), 0.7 * smoothstep(0.87, 0.82, up.y + 0.03 * broad));
	// Bare earth, ragged at its edges; over rock, only what has gathered there.
	float worn = smoothstep(0.25, 0.75, path + 0.18 * fine + 0.1 * broad);
	share = mix(share, vec4(0.0, 1.0, 0.0, 0.0), worn * mix(1.0, 0.55, share.z));
	share = mix(share, vec4(0.0, 0.0, 0.0, 1.0), shore);

	// Each layer near and far, and how high it stands: where two meet, the higher shows.
	float away = smoothstep(6.0, 35.0, length(world_pos - CAMERA_POSITION_WORLD));
	vec4 colour[4];
	vec3 bump[4];
	vec4 stand = vec4(0.0);
	for (int i = 0; i < 4; i++) {
		colour[i] = vec4(0.0);
		bump[i] = vec3(0.5, 0.5, 1.0);
		if (share[i] < 0.01) {
			continue;
		}
		float layer = float(i);
		if (away < 1.0) {
			float s = 1.0 / TILE[i];
			colour[i] = textureGrad(ground_albedo, vec3(p * s, layer), dx * s, dy * s) * (1.0 - away);
#ifndef GROUND_PLAIN
			bump[i] = textureGrad(ground_normal, vec3(p * s, layer), dx * s, dy * s).rgb;
#endif
		}
		if (away > 0.0) {
			float s = 1.0 / (TILE[i] * FAR);
			vec2 q = p * s + 0.37;
			colour[i] += textureGrad(ground_albedo, vec3(q, layer), dx * s, dy * s) * away;
#ifndef GROUND_PLAIN
			bump[i] = mix(bump[i], textureGrad(ground_normal, vec3(q, layer), dx * s, dy * s).rgb, away);
#endif
		}
		stand[i] = share[i] + 0.45 * colour[i].a * min(share[i] * 4.0, 1.0);
	}
	float top = max(max(stand.x, stand.y), max(stand.z, stand.w));
	vec4 weight = max(stand - (top - 0.18), vec4(0.0));
	weight /= dot(weight, vec4(1.0));

	vec3 alb = vec3(0.0);
	vec3 detail = vec3(0.0);
	for (int i = 0; i < 4; i++) {
		alb += colour[i].rgb * weight[i];
		detail += bump[i] * weight[i];
	}
	// The colour map's light and dark over tens of metres, but for the beach; the path trodden pale.
	alb *= mix(clamp(0.45 + 1.25 * luma, 0.6, 1.35), 1.0, weight.w) * (1.0 + 0.1 * broad);
	alb *= 1.0 + 0.3 * weight.y * smoothstep(0.4, 1.0, path);

	// The sea keeps the foot of the beach wet.
	float damp = sea_damp(over_water + 0.08 * fine + 0.05 * broad);
	alb *= mix(1.0, 0.5, damp);
	float rough = mix(clamp(detail.b, 0.5, 1.0), 0.55, damp);
	float spec = mix(0.15, 0.4, damp);

#ifdef GROUND_QUICK
	vec2 wet = vec2(0.0);
	float snow = 0.0;
#else
	vec2 wet = overcast_wet_pbr(alb, rough, spec, world_pos, up);
	float snow = overcast_snow_pbr(alb, rough, spec, world_pos, up);
	glint = vec2(snow, overcast_snow_footprint(world_pos));
#endif

	// The bumps lie along the ground: x east, the texture's up north.
	vec2 slope = (detail.xy * 2.0 - 1.0) * (1.0 - snow) * (1.0 - 0.8 * wet.y);
	vec3 bent = normalize(up + vec3(slope.x, 0.0, -slope.y));
	NORMAL = normalize((VIEW_MATRIX * vec4(bent, 0.0)).xyz);
#ifndef GROUND_QUICK
	NORMAL = overcast_wet_normal(NORMAL, mat3(VIEW_MATRIX), world_pos, wet);
	NORMAL = overcast_snow_normal(NORMAL, (VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz, snow);
#endif

	ALBEDO = alb;
	ROUGHNESS = rough;
	SPECULAR = spec;
	METALLIC = 0.0;
}
