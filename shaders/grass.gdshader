// Grass blades and heather sprigs (scripts/ground_cover.gd builds the clumps): bent by the wind, lit through when
// the sun is behind them, shaded by Overcast's clouds, sunk under its snow.
// GROUND_QUICK, in a headset: the clouds' shade taken at the vertices (see ground.gdshaderinc).
// GRASS_BLADES: only blades, none of the heather's bushes.
shader_type spatial;
render_mode cull_disabled, specular_disabled;

#include "res://addons/overcast/shaders/clouds.gdshaderinc"

global uniform vec3 wanderyn_wind;       // m/s, world
global uniform vec2 wanderyn_wind_carried;  // metres the wind has carried the air, wrapped
global uniform float overcast_snow_cover;

uniform vec3 root_color : source_color = vec3(0.32, 0.38, 0.18);
uniform vec3 tip_color : source_color = vec3(0.72, 0.76, 0.45);
// Heather's flowers, on the ends of the sprigs whose UV.x says so. Where that is below 0 it is the
// bush itself: leaves and flowers too fine for triangles, UV.y how far up it from the ground.
uniform vec3 flower_color : source_color = vec3(0.56, 0.36, 0.5);
// How far a blade's tip leans per m/s of wind, as a share of its height.
uniform float sway = 0.05;

varying vec3 world_pos;
varying float tip;
varying vec3 tint;
varying vec3 bush_pos;
#ifdef GROUND_QUICK
varying float cloud_shade;
#endif

float gust(vec2 p) {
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
	tip = UV.y;
	bush_pos = VERTEX;
	tint = INSTANCE_CUSTOM.rgb * 2.0;
	vec3 root = (MODEL_MATRIX * vec4(0.0, 0.0, 0.0, 1.0)).xyz;
	// Gusts roll across the field with the air; each clump flutters a little on its own.
	float g = gust((root.xz - wanderyn_wind_carried) * 0.12);
	float flutter = sin(TIME * 4.0 + INSTANCE_CUSTOM.a * 40.0) * 0.15;
	vec3 lean = wanderyn_wind * sway * (0.45 + 0.9 * g + flutter);
	lean.y = 0.0;
	lean = clamp(lean, vec3(-0.9), vec3(0.9));
	vec3 local_lean = (inverse(mat3(MODEL_MATRIX)) * lean);
	float bend = tip * tip;
	float height = VERTEX.y;
	VERTEX.xz += local_lean.xz * height * bend;
	VERTEX.y -= length(local_lean.xz) * height * bend * 0.4;
	// Snow buries it.
	VERTEX.y *= 1.0 - 0.9 * overcast_snow_cover;
	// Blades take the ground's light more than their own facing: they read as a field.
	NORMAL = normalize(mix(NORMAL, vec3(0.0, 1.0, 0.0), 0.55));
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
#ifdef GROUND_QUICK
	cloud_shade = cloud_sunlight(world_pos);
#endif
}

void fragment() {
	// Both faces take the light from above: Godot turns a back face's normal over.
	if (!FRONT_FACING) {
		NORMAL = -NORMAL;
	}
	float up = tip;
	float flower = UV.x * smoothstep(0.55, 0.9, tip);
#ifndef GRASS_BLADES
	if (UV.x < 0.0) {
		// Sprigs end on, a centimetre across and three tall, each its own shade; from where they are
		// finer than a pixel, their mean.
		vec3 p = bush_pos * vec3(85.0, 32.0, 85.0) + sin(bush_pos.zxy * 60.0) * 0.6;
		float seen = 1.0 - smoothstep(0.7, 2.0, length(fwidth(bush_pos)) * 85.0);
		vec3 cell = floor(p);
		float a = fract(sin(dot(cell, vec3(127.1, 311.7, 74.7))) * 43758.5453);
		float b = fract(sin(dot(cell, vec3(269.5, 183.3, 246.1))) * 43758.5453);
		up = mix(0.52, a * 0.95, seen) * mix(0.3, 1.0, tip);
		flower = mix(0.12, step(0.78, b) * 0.85, seen) * smoothstep(0.3, 0.8, tip);
	}
#endif
	ALBEDO = mix(root_color, tip_color, up) * tint;
	ALBEDO = mix(ALBEDO, flower_color, flower);
	ROUGHNESS = 0.8;
	// Darker down among the blades.
	AO = mix(0.55, 1.0, up);
	AO_LIGHT_AFFECT = 0.4;
}

void light() {
	vec3 light = LIGHT_COLOR * ATTENUATION;
	if (LIGHT_IS_DIRECTIONAL) {
#ifdef GROUND_QUICK
		light *= cloud_shade;
#else
		light *= cloud_sunlight(world_pos);
#endif
	}
	float ndl = dot(NORMAL, LIGHT);
	float wrap = max((ndl + 0.4) / 1.4, 0.0);
	// The sun behind a blade shines through it, toward the eye.
	float through = pow(max(dot(-VIEW, LIGHT), 0.0), 4.0) * tip * 0.8;
	DIFFUSE_LIGHT += light * (wrap + through) * (1.0 / PI);
}
