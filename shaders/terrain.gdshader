// The island's ground (scripts/terrain_look.gd puts it on the terrain's tiles): turf, soil, rock and
// shingle, each a texture sharp enough to stand on, laid where the terrain's own colour map is
// green, brown or pale, and round the sea. The colour map covers 200 m in 256 points, a blur up
// close, so it says only what lies where, and how dark. Shaded, wetted and snowed on by Overcast.
// GROUND_PLAIN, on a phone, leaves out the bumps, which are half of what it reads.
shader_type spatial;

#include "res://addons/overcast/shaders/clouds.gdshaderinc"
#include "res://addons/overcast/shaders/wet.gdshaderinc"
#include "res://addons/overcast/shaders/snow.gdshaderinc"

// Layers, in tools/ground_textures.py's order.
const int TURF = 0;
const int SOIL = 1;
const int ROCK = 2;
const int SHINGLE = 3;
// Metres each covers before it repeats.
const vec4 TILE = vec4(2.3, 2.9, 3.6, 2.4);
// Far off, where repeats would show as rows, the same again this many times larger.
const float FAR = 5.3;

uniform sampler2DArray ground_albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray ground_normal : filter_linear_mipmap, repeat_enable;
// The colour map as it is stored, sRGB on every renderer.
uniform sampler2D colour_map : filter_linear_mipmap, repeat_disable;
uniform float water_level = -5.0;

varying vec3 world_pos;
varying vec2 glint;

float value_noise(vec2 p) {
	vec2 i = floor(p);
	vec2 f = fract(p);
	f = f * f * (3.0 - 2.0 * f);
	float a = fract(sin(dot(i, vec2(127.1, 311.7))) * 43758.5453);
	float b = fract(sin(dot(i + vec2(1.0, 0.0), vec2(127.1, 311.7))) * 43758.5453);
	float c = fract(sin(dot(i + vec2(0.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
	float d = fract(sin(dot(i + vec2(1.0, 1.0), vec2(127.1, 311.7))) * 43758.5453);
	return mix(mix(a, b, f.x), mix(c, d, f.x), f.y);
}

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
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
	float luma = dot(map, vec3(0.299, 0.587, 0.114));
	float turf = clamp((map.g - max(map.r, map.b)) * 6.0 + 0.35 + 0.2 * fine, 0.0, 1.0);  // as the grass grows
	float pale = smoothstep(0.34, 0.56, luma + 0.06 * fine);
	float over_water = world_pos.y - water_level;
	float shore = 1.0 - smoothstep(0.55, 1.0, over_water + 0.3 * broad + 0.12 * fine);
	vec4 share = vec4(turf, (1.0 - turf) * (1.0 - pale), (1.0 - turf) * pale, 0.0);
	share = mix(share, vec4(0.0, 0.0, 1.0, 0.0), 0.7 * smoothstep(0.87, 0.82, up.y + 0.03 * broad));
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
	// The colour map's light and dark over tens of metres, but for the beach.
	alb *= mix(clamp(0.45 + 1.25 * luma, 0.6, 1.35), 1.0, weight.w) * (1.0 + 0.1 * broad);

	// The sea keeps the foot of the beach wet.
	float damp = 1.0 - smoothstep(0.06, 0.34, over_water + 0.08 * fine + 0.05 * broad);
	alb *= mix(1.0, 0.5, damp);
	float rough = mix(clamp(detail.b, 0.5, 1.0), 0.55, damp);
	float spec = mix(0.15, 0.4, damp);

	vec2 wet = overcast_wet_pbr(alb, rough, spec, world_pos, up);
	float snow = overcast_snow_pbr(alb, rough, spec, world_pos, up);
	glint = vec2(snow, overcast_snow_footprint(world_pos));

	// The bumps lie along the ground: x east, the texture's up north.
	vec2 slope = (detail.xy * 2.0 - 1.0) * (1.0 - snow) * (1.0 - 0.8 * wet.y);
	vec3 bent = normalize(up + vec3(slope.x, 0.0, -slope.y));
	NORMAL = normalize((VIEW_MATRIX * vec4(bent, 0.0)).xyz);
	NORMAL = overcast_wet_normal(NORMAL, mat3(VIEW_MATRIX), world_pos, wet);
	NORMAL = overcast_snow_normal(NORMAL, (VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz, snow);

	ALBEDO = alb;
	ROUGHNESS = rough;
	SPECULAR = spec;
	METALLIC = 0.0;
}

float schlick(float u) {
	float m = 1.0 - u;
	float m2 = m * m;
	return m2 * m2 * m;
}

// Godot's own light, Lambert and GGX, the clouds aside; a dull stone's reflectance throughout.
void light() {
	float ndl = clamp(dot(NORMAL, LIGHT), 0.0, 1.0);
	vec3 light = LIGHT_COLOR * ATTENUATION;
	if (LIGHT_IS_DIRECTIONAL && ndl > 0.0) {
		light *= cloud_sunlight(world_pos);
	}
	DIFFUSE_LIGHT += light * ndl * (1.0 / PI);
	float ndv = max(dot(NORMAL, VIEW), 1e-4);
	vec3 h = normalize(VIEW + LIGHT);
	float ndh = clamp(dot(NORMAL, h), 0.0, 1.0);
	float a = ROUGHNESS * ROUGHNESS;
	float ah = ndh * a;
	float k = a / (1.0 - ndh * ndh + ah * ah);
	float g = 0.5 / mix(2.0 * ndl * ndv, ndl + ndv, a);
	float f = mix(0.02, 1.0, schlick(clamp(dot(LIGHT, h), 0.0, 1.0)));
	SPECULAR_LIGHT += ndl * k * k * (1.0 / PI) * g * f * light * SPECULAR_AMOUNT;
	SPECULAR_LIGHT += light * ndl * overcast_snow_glint(world_pos, glint.x, glint.y, NORMAL, VIEW, LIGHT);
}
