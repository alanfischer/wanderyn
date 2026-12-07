// Wanderyn's half of the map's shaders: goldsrc-godot includes this in every shader it builds for a
// map whose import sets shader_hook, with GOLDSRC_HOOK_WORLD, _LIQUID or _SKY defined. The time of
// day turns down the sky's share of the lightmaps, Overcast's clouds shade it, and its weather wets
// and snows on the map.

// The light on the scene, linear, as shares of noon's that the map was compiled for: the sky's, and
// the sun's, which the clouds shade. sky.gd measures them as Godot lights the terrain.
global uniform vec3 wanderyn_sky_light;
global uniform vec3 wanderyn_sun_light;

#ifdef GOLDSRC_HOOK_WORLD
#include "res://addons/overcast/shaders/wet.gdshaderinc"
#include "res://addons/overcast/shaders/snow.gdshaderinc"
// The Compatibility renderer (the browser's) gives a shader WebGL's 16 texture units and keeps the
// top ones for the sky's light and the sun's shadows: the map's own seven, the weather's four and
// the clouds' three would run into them, and the map would draw white. There the clouds' shade
// stays off the map; the terrain and the models still have it.
#if CURRENT_RENDERER != RENDERER_COMPATIBILITY
#include "res://addons/overcast/shaders/clouds.gdshaderinc"
#define WANDERYN_CLOUD_SHADE
#endif

// sun_share.x is the sky's share, sun included; .y (the direct sun alone) is for a real-time sun.
vec3 goldsrc_lightmap(vec3 lm, vec2 sun_share, vec3 world_pos) {
	float share = sun_share.x;
	vec3 sky = wanderyn_sky_light + wanderyn_sun_light;
#ifdef WANDERYN_CLOUD_SHADE
	if (share > 0.0) {
		sky = wanderyn_sky_light + wanderyn_sun_light * cloud_sunlight(world_pos);
	}
#endif
	if (sky == vec3(1.0)) {
		return lm;
	}
	// Lightmaps hold pow(light, 0.55), so the share is scaled before that curve, not after.
	return lm * pow(max(mix(vec3(1.0), sky, share), vec3(0.0)), vec3(0.55));
}

void goldsrc_surface(inout vec3 lit_srgb, inout vec3 albedo, vec3 light, float sun_share,
		vec3 world_pos, vec3 world_normal, vec3 normal_view, vec3 view) {
	overcast_wet(lit_srgb, albedo, light, world_pos, world_normal, normal_view, view);
	overcast_snow(lit_srgb, albedo, light, sun_share, world_pos, world_normal, normal_view, view);
}
#endif

#ifdef GOLDSRC_HOOK_LIQUID
// Liquid is fullbright, so it has no lightmap share to turn down: this dims it whole.
vec3 goldsrc_liquid(vec3 albedo, int liquid_type) {
	vec3 light = wanderyn_sky_light + wanderyn_sun_light;
	if (liquid_type == 2 || light == vec3(1.0)) {
		return albedo;  // lava keeps its glow
	}
	return albedo * pow(max(light, vec3(0.0)), vec3(0.55));
}
#endif

#ifdef GOLDSRC_HOOK_SKY
// level_loader hides the sky brushes; the environment's sky shows instead.
vec3 goldsrc_sky(vec3 col, vec3 eye_dir) {
	return col;
}
#endif
