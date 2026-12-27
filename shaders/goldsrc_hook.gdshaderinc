// Wanderyn's half of the map's shaders: goldsrc-godot includes this in every shader it builds for a
// map whose import sets shader_hook, with GOLDSRC_HOOK_WORLD, _LIQUID or _SKY defined. The time of
// day turns down the sky's share of the lightmaps, Overcast's clouds shade it, and its weather wets
// and snows on the map.

// The light on the scene, linear, as shares of noon's that the map was compiled for: the sky's, and
// the sun's, which the clouds shade. sky.gd measures them as Godot lights the terrain.
global uniform vec3 wanderyn_sky_light;
global uniform vec3 wanderyn_sun_light;
// The live sun (Forward+, the desktop's renderer, and Compatibility, the browser's): the lightmap's
// direct sun, baked where the map's compiler put the sun, comes out, and the game's DirectionalLight3D
// lights the map in its place, as it lights the terrain and the models: from where the sun is now,
// with real shadows that move with it and fall from the models too. sky.gd turns it on (1) for a map that knows its sun's share.
// Past wanderyn_live_reach metres from the eye there are no shadow maps, and the baked sun stands
// in, faded across the last fifth.
global uniform float wanderyn_live_sun;
global uniform float wanderyn_live_reach;
// The share of the lightmap's other light from the sky, its bounce and its ambient, that stays where
// the live sun lights the map (1 on the desktop). GoldSrc baked it for a sun on 8-bit screens, and in
// the browser, beside the ground Godot lights with the sky alone in the shade, it drew a wall the sun
// was not on near white.
global uniform float wanderyn_live_fill;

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
#else
// Where the eye is, which the clouds' include declares elsewhere (Overcast keeps it current).
global uniform vec3 overcast_viewer;
#endif
// The browser's too: there the baked sun, low and yellow from one side all day, lit the walls as the
// moving sun lit the ground beside them only at one hour.
#if CURRENT_RENDERER == RENDERER_FORWARD_PLUS || CURRENT_RENDERER == RENDERER_COMPATIBILITY
#define WANDERYN_LIVE_SUN
#define GOLDSRC_LIGHT
#endif

// How much of the direct sun is the live light's at world_pos (1) rather than the lightmap's (0).
float wanderyn_live_share(vec3 world_pos) {
#ifdef WANDERYN_LIVE_SUN
	float d = distance(world_pos, overcast_viewer);
	return wanderyn_live_sun * (1.0 - smoothstep(0.8 * wanderyn_live_reach, wanderyn_live_reach, d));
#else
	return 0.0;
#endif
}

// sun_share.x is the sky's share, sun included; .y (the direct sun alone) is for a real-time sun.
vec3 goldsrc_lightmap(vec3 lm, vec2 sun_share, vec3 world_pos) {
	float share = sun_share.x;
	vec3 sky = wanderyn_sky_light + wanderyn_sun_light;
#ifdef WANDERYN_CLOUD_SHADE
	if (share > 0.0) {
		sky = wanderyn_sky_light + wanderyn_sun_light * cloud_sunlight(world_pos);
	}
#endif
	// The live sun's share of the direct light leaves the lightmap: light() adds it back.
	float live = wanderyn_live_share(world_pos);
	float direct = min(sun_share.y, share) * live;
	float fill = mix(1.0, wanderyn_live_fill, live);
	if (sky == vec3(1.0) && direct == 0.0 && fill == 1.0) {
		return lm;
	}
	// Lightmaps hold pow(light, 0.55), so the share is scaled before that curve, not after.
	vec3 kept = vec3(1.0 - share) + (share - direct) * sky * fill;
	return lm * pow(max(kept, vec3(0.0)), vec3(0.55));
}

void goldsrc_surface(inout vec3 lit_srgb, inout vec3 albedo, vec3 light, float sun_share,
		vec3 world_pos, vec3 world_normal, vec3 normal_view, vec3 view) {
	overcast_wet(lit_srgb, albedo, light, world_pos, world_normal, normal_view, view);
	overcast_snow(lit_srgb, albedo, light, sun_share, world_pos, world_normal, normal_view, view);
}

#ifdef GOLDSRC_LIGHT
// Godot's own lighting, as the terrain and the models have it: the sun in the live share (and
// under the clouds' shade), the fires as they are.
void goldsrc_light(inout vec3 diffuse, vec3 light_dir, vec3 light_color, float attenuation,
		bool directional, vec3 normal, vec3 albedo, vec3 light, vec3 lit_srgb, vec3 world_pos,
		float overbright) {
	float shade = max(dot(normal, light_dir), 0.0) * attenuation;
	if (directional) {
		shade *= wanderyn_live_share(world_pos);
#ifdef WANDERYN_CLOUD_SHADE
		shade *= cloud_sunlight(world_pos);
#endif
	}
	diffuse += light_color * shade / PI;
}
#endif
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
