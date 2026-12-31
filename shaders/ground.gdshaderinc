// What the island's ground and its stones share (terrain.gdshader, rock.gdshader): the close-up
// textures, the weather, and the light.
// GROUND_QUICK, in a headset, which draws a great many pixels and has no rain or snow: the clouds'
// shade taken at the vertices, a metre or less apart where the shade is tens across, and nothing of
// the wet or the snow.
#include "res://addons/overcast/shaders/clouds.gdshaderinc"
#include "res://addons/overcast/shaders/wet.gdshaderinc"
#include "res://addons/overcast/shaders/snow.gdshaderinc"

// Layers, in tools/ground_textures.py's order.
const int TURF = 0;
const int SOIL = 1;
const int ROCK = 2;
const int SHINGLE = 3;

uniform sampler2DArray ground_albedo : source_color, filter_linear_mipmap_anisotropic, repeat_enable;
uniform sampler2DArray ground_normal : filter_linear_mipmap, repeat_enable;
uniform float water_level = -5.0;

varying vec3 world_pos;
varying vec2 glint;
#ifdef GROUND_QUICK
varying float cloud_shade;
#endif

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

// How wet the sea keeps what stands `over_water` metres over it, 0 to 1.
float sea_damp(float over_water) {
	return 1.0 - smoothstep(0.06, 0.34, over_water);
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
#ifdef GROUND_QUICK
		light *= cloud_shade;
#else
		light *= cloud_sunlight(world_pos);
#endif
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
#ifndef GROUND_QUICK
	SPECULAR_LIGHT += light * ndl * overcast_snow_glint(world_pos, glint.x, glint.y, NORMAL, VIEW, LIGHT);
#endif
}
