// The stones and boulders lying on the island (scripts/ground_cover.gd): the ground's own rock, laid
// on from the three sides so it does not stretch, tinted a little stone by stone, with turf creeping
// over the tops of the big ones. Shaded, wetted and snowed on as the ground is.
shader_type spatial;

#include "res://shaders/ground.gdshaderinc"

uniform float tile = 1.6;  // metres the texture covers
// How much turf grows on what faces up, and how far down a stone the ground's dark reaches.
uniform float moss : hint_range(0.0, 1.0) = 0.0;
uniform float buried = 0.12;

varying vec3 world_normal;
varying vec3 tint;
varying float above;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
#ifdef GROUND_QUICK
	cloud_shade = cloud_sunlight(world_pos);
#endif
	// MODEL_NORMAL_MATRIX and not MODEL_MATRIX: the stones are squashed.
	world_normal = normalize(MODEL_NORMAL_MATRIX * NORMAL);
	tint = COLOR.rgb;
	above = world_pos.y - (MODEL_MATRIX * vec4(0.0, 0.0, 0.0, 1.0)).y;
}

void fragment() {
	vec3 up = normalize(world_normal);
	vec3 side = pow(abs(up), vec3(4.0));
	side /= side.x + side.y + side.z;
	vec3 p = world_pos / tile;
	float layer = float(ROCK);
	vec3 alb = texture(ground_albedo, vec3(p.zy, layer)).rgb * side.x
		+ texture(ground_albedo, vec3(p.xz, layer)).rgb * side.y
		+ texture(ground_albedo, vec3(p.xy, layer)).rgb * side.z;
	alb *= tint;
	float rough = 0.85;
	vec3 bent = up;
#ifndef GROUND_PLAIN
	vec3 nx = texture(ground_normal, vec3(p.zy, layer)).rgb;
	vec3 ny = texture(ground_normal, vec3(p.xz, layer)).rgb;
	vec3 nz = texture(ground_normal, vec3(p.xy, layer)).rgb;
	vec2 bx = (nx.xy * 2.0 - 1.0) * side.x;
	vec2 by = (ny.xy * 2.0 - 1.0) * side.y;
	vec2 bz = (nz.xy * 2.0 - 1.0) * side.z;
	bent = normalize(up + vec3(by.x + bz.x, -bx.y - bz.y, bx.x - by.y));
	rough = clamp(nx.b * side.x + ny.b * side.y + nz.b * side.z, 0.5, 1.0);
#endif

	if (moss > 0.0) {
		vec4 turf = texture(ground_albedo, vec3(world_pos.xz / 2.3, float(TURF)));
		float grown = moss * smoothstep(0.55, 0.8, up.y + 0.35 * (value_noise(world_pos.xz * 2.1) - 0.5) + 0.2 * (turf.a - 0.5));
		alb = mix(alb, turf.rgb, grown);
	}
	// Where it goes into the ground it is dark and earthy, so it lies in it and not on it.
	alb *= mix(0.5, 1.0, smoothstep(-buried, buried, above));
	float damp = sea_damp(world_pos.y - water_level + 0.1 * (value_noise(world_pos.xz * 1.9) - 0.5));
	alb *= mix(1.0, 0.5, damp);
	rough = mix(rough, 0.5, damp);
	float spec = mix(0.2, 0.4, damp);

#ifdef GROUND_QUICK
	NORMAL = normalize((VIEW_MATRIX * vec4(bent, 0.0)).xyz);
#else
	vec2 wet = overcast_wet_pbr(alb, rough, spec, world_pos, up);
	float snow = overcast_snow_pbr(alb, rough, spec, world_pos, up);
	glint = vec2(snow, overcast_snow_footprint(world_pos));
	NORMAL = normalize((VIEW_MATRIX * vec4(mix(bent, up, snow), 0.0)).xyz);
	NORMAL = overcast_wet_normal(NORMAL, mat3(VIEW_MATRIX), world_pos, wet);
	NORMAL = overcast_snow_normal(NORMAL, (VIEW_MATRIX * vec4(0.0, 1.0, 0.0, 0.0)).xyz, snow);
#endif
	ALBEDO = alb;
	ROUGHNESS = rough;
	SPECULAR = spec;
}
