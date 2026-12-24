// Wanderyn's half of the map's shaders: goldsrc-godot includes this in every shader it builds for a
// map whose import sets shader_hook, with GOLDSRC_HOOK_WORLD, _LIQUID or _SKY defined. The time of
// day turns down the sky's share of the lightmaps, Overcast's clouds shade it, and its weather wets
// and snows on the map.

// The light on the scene, linear, as shares of noon's that the map was compiled for: the sky's, and
// the sun's, which the clouds shade. sky.gd measures them as Godot lights the terrain.
global uniform vec3 wanderyn_sky_light;
global uniform vec3 wanderyn_sun_light;
// The live sun (Forward+, the desktop's renderer): the lightmap's direct sun, baked where the map's
// compiler put the sun, comes out, and the game's DirectionalLight3D lights the map in its place, as
// it lights the terrain and the models: from where the sun is now, with real shadows that move with
// it and fall from the models too. sky.gd turns it on (1) for a map that knows its sun's share.
// Past wanderyn_live_reach metres from the eye there are no shadow maps, and the baked sun stands
// in, faded across the last fifth.
global uniform float wanderyn_live_sun;
global uniform float wanderyn_live_reach;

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
#if CURRENT_RENDERER == RENDERER_FORWARD_PLUS
#define WANDERYN_LIVE_SUN
#define GOLDSRC_LIGHT
// Surface detail (Forward+ only, so the browser's texture units stay free): each texture's relief,
// roughness and occlusion (tools/make_materials.py), which scripts/surfaces.gd sets on its material.
#define GOLDSRC_MATERIAL
#define GOLDSRC_SPECULAR
uniform sampler2D wanderyn_normal_map : hint_normal, filter_linear_mipmap_anisotropic;
uniform sampler2D wanderyn_orm_map : hint_default_white, filter_linear_mipmap_anisotropic;
// 1 where this texture has its maps; 0 draws it as before.
uniform float wanderyn_surface = 0.0;
// How strongly the relief bends the light, how much the recesses darken the lightmap's light, and
// how much the lightmap's light picks out the relief from the way it falls across the face.
uniform float wanderyn_relief = 1.0;
uniform float wanderyn_occlusion = 1.0;
uniform float wanderyn_baked_relief = 1.0;
// Parallax (the height in the ORM map's alpha): metres from the face down to the deepest joint.
// 0 leaves the texture flat.
#define GOLDSRC_RELIEF
uniform float wanderyn_parallax = 0.0;
// Where the faces meet (GoldSrcEdges, which scripts/surfaces.gd runs on the map): corners rounded
// and worn, inside corners shaded, rain streaks down from a wall's top and grime along its foot.
#define GOLDSRC_EDGES
uniform float wanderyn_edges = 0.0;
// Masonry and rock, which take moss and damp stains (Surfaces.apply_map sets it by texture).
uniform float wanderyn_weathers = 0.0;
// The island's ground, for the grime where a wall stands in it: heights (metres, world) over the
// terrain's grid, and how world x and z map onto it (uv = xz * scale + offset). 0 = no ground.
uniform sampler2D wanderyn_ground : filter_linear, repeat_disable;
uniform vec4 wanderyn_ground_uv = vec4(0.0);
uniform float wanderyn_has_ground = 0.0;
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
	float direct = min(sun_share.y, share) * wanderyn_live_share(world_pos);
	if (sky == vec3(1.0) && direct == 0.0) {
		return lm;
	}
	// Lightmaps hold pow(light, 0.55), so the share is scaled before that curve, not after.
	vec3 kept = vec3(1.0 - share) + (share - direct) * sky;
	return lm * pow(max(kept, vec3(0.0)), vec3(0.55));
}

void goldsrc_surface(inout vec3 lit_srgb, inout vec3 albedo, vec3 light, float sun_share,
		vec3 world_pos, vec3 world_normal, vec3 normal_view, vec3 view) {
	overcast_wet(lit_srgb, albedo, light, world_pos, world_normal, normal_view, view);
	overcast_snow(lit_srgb, albedo, light, sun_share, world_pos, world_normal, normal_view, view);
}

#ifdef GOLDSRC_MATERIAL
// The texture's own surface. The live sun and the fires light the relief itself (NORMAL_MAP) and
// shine off it as rough or smooth as it is. The lightmap's light has no direction, but it brightens
// toward what lit it (a torch, a window, the sky past an eave), so its slope across the face stands
// in for one: the relief's faces turned that way take more of it, those turned away less, and the
// occlusion dims the recesses. Water fills the grain and smooths it, a puddle to a mirror; ice
// glazes it; snow covers it.
void goldsrc_material(vec2 uv, inout vec3 lit_srgb, inout vec3 albedo, vec3 light,
		vec2 light_slope, inout vec3 normal_map, inout float normal_map_depth,
		inout float roughness, inout float metallic, vec3 world_pos, vec3 world_normal) {
	if (wanderyn_surface <= 0.0) {
		return;
	}
	vec3 orm = texture(wanderyn_orm_map, uv).rgb;
	normal_map = texture(wanderyn_normal_map, uv).rgb;
	// Tangent space: x along S, y toward -T (the binormal), z out of the face. The maps import as
	// two-channel normal maps, so z is rebuilt from x and y, as Godot does for NORMAL_MAP.
	vec2 slope = (normal_map.xy * 2.0 - 1.0) * wanderyn_relief;
	vec3 n = normalize(vec3(slope, sqrt(max(1.0 - dot(slope, slope) / (wanderyn_relief * wanderyn_relief), 0.05))));
	float level = max(dot(light, vec3(0.2126, 0.7152, 0.0722)), 1e-3);
	// Capped: where a face's lightmap meets its neighbour's in the atlas the slope is meaningless,
	// and uncapped it would draw a bright or dark seam along the face's edge.
	vec2 toward = vec2(light_slope.x, -light_slope.y) / level * 12.0;
	toward *= min(1.0, 1.5 / max(length(toward), 1e-4));
	vec3 from = normalize(vec3(toward, 1.0));
	float facing = clamp(dot(n, from) / from.z, 0.55, 1.45);
	lit_srgb *= mix(1.0, facing, wanderyn_baked_relief) * mix(1.0, orm.r, wanderyn_occlusion);
	roughness = orm.g;
	metallic = orm.b;
	float flat_ = 0.0;
	vec3 wet = overcast_wet_ice(world_pos, world_normal);
	if (wet.x > 0.0) {
		float ice = wet.z * wet.x;
		roughness = mix(mix(mix(roughness, min(roughness, 0.3), wet.x), 0.02, wet.y), 0.04, ice);
		flat_ = max(wet.y, ice);
	}
	if (overcast_snow_cover > 0.0) {
		vec2 h = overcast_snow_height(world_pos, world_normal, overcast_snow_ground(albedo));
		float k = overcast_snow_amount(h);
		roughness = mix(roughness, 0.8, k);
		metallic *= 1.0 - k;
		flat_ = max(flat_, k);
	}
	normal_map_depth = wanderyn_relief * (1.0 - flat_);
}
#endif

#ifdef GOLDSRC_RELIEF
// Parallax: the texture read where the eye's ray meets the relief, so a joint's far side hides
// behind the stone in front of it. Fades out where the texture is minified, where it would only
// shimmer, and at a grazing look, where the low-resolution textures would smear.
void goldsrc_relief(inout vec2 uv, vec3 view_tangent, vec2 uv_dx, vec2 uv_dy, float uv_per_unit) {
	if (wanderyn_surface <= 0.0 || wanderyn_parallax <= 0.0) {
		return;
	}
	vec3 v = normalize(view_tangent);
	vec2 texels = vec2(textureSize(wanderyn_orm_map, 0));
	float minify = max(length(uv_dx * texels), length(uv_dy * texels));
	float fade = (1.0 - smoothstep(1.0, 3.0, minify)) * smoothstep(0.3, 0.6, v.z);
	if (fade <= 0.0) {
		return;
	}
	// Tangent space: x along S (+u), y toward -T (-v).
	vec2 reach = vec2(v.x, -v.y) / v.z * wanderyn_parallax * uv_per_unit * fade;
	float steps = mix(14.0, 6.0, v.z);
	float layer = 1.0 / steps;
	vec2 step_uv = reach * layer;
	vec2 at = uv;
	float depth = 0.0;
	float surface = 1.0 - textureGrad(wanderyn_orm_map, at, uv_dx, uv_dy).a;
	for (int i = 0; i < 16; i++) {
		if (depth >= surface || float(i) >= steps) {
			break;
		}
		at -= step_uv;
		depth += layer;
		surface = 1.0 - textureGrad(wanderyn_orm_map, at, uv_dx, uv_dy).a;
	}
	vec2 before_uv = at + step_uv;
	float after = surface - depth;
	float before = (1.0 - textureGrad(wanderyn_orm_map, before_uv, uv_dx, uv_dy).a) - (depth - layer);
	float w = after / min(after - before, -1e-5);
	uv = mix(at, before_uv, clamp(w, 0.0, 1.0));
}
#endif

#ifdef GOLDSRC_EDGES
float wanderyn_hash(vec3 p) {
	p = fract(p * 0.3183099 + 0.1);
	p *= 17.0;
	return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float wanderyn_noise(vec3 x) {
	vec3 i = floor(x);
	vec3 f = fract(x);
	f = f * f * (3.0 - 2.0 * f);
	return mix(mix(mix(wanderyn_hash(i), wanderyn_hash(i + vec3(1, 0, 0)), f.x),
			mix(wanderyn_hash(i + vec3(0, 1, 0)), wanderyn_hash(i + vec3(1, 1, 0)), f.x), f.y),
		mix(mix(wanderyn_hash(i + vec3(0, 0, 1)), wanderyn_hash(i + vec3(1, 0, 1)), f.x),
			mix(wanderyn_hash(i + vec3(0, 1, 1)), wanderyn_hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

// How far a rounded corner reaches onto each face, how far an inside corner's shade, a wall
// foot's grime and a top's rain streaks reach (metres).
const float WANDERYN_ROUND = 0.07;
const float WANDERYN_CORNER_SHADE = 0.45;
const float WANDERYN_GRIME = 0.55;
const float WANDERYN_STREAKS = 1.6;

// The brush corners, as stone and timber would have them: rounded where they stand out, so the sun
// runs along them and the edge catches the light, and chipped lighter where weather and hands wear
// them; shaded into the inside corners, which the coarse lightmap leaves as bright as the open wall;
// dark streaks where rain runs off a wall's top, outdoors; grime and damp along a wall's foot, where
// it meets a floor or stands in the island's ground.
void goldsrc_edges(vec4 edge0, vec4 edge1, vec4 edge2, vec4 edge3, inout vec3 lit_srgb,
		inout vec3 albedo, inout vec3 normal, float sun_share, vec3 world_pos, vec3 world_normal) {
	if (wanderyn_edges <= 0.0) {
		return;
	}
	vec4 slots[4] = vec4[](edge0, edge1, edge2, edge3);
	float wear = 0.0;
	float catch_light = 0.0;
	float shade = 1.0;
	float grime = 0.0;
	float streaks = 0.0;
	float rough_noise = wanderyn_noise(world_pos * 9.0) * 0.6 + wanderyn_noise(world_pos * 31.0) * 0.4;
	bool wall = abs(world_normal.y) < 0.35;
	for (int i = 0; i < 4; i++) {
		float turn = length(slots[i].xyz);
		if (turn < 1e-3) {
			continue;
		}
		vec3 outward = slots[i].xyz / turn;
		float d = abs(slots[i].w);
		if (slots[i].w > 0.0) {
			// A fillet: each face turns half the corner's angle by the edge, meeting its neighbour.
			// The width wanders a little, as a hand-dressed edge would.
			float width = WANDERYN_ROUND * mix(0.6, 1.4, rough_noise);
			float t = 1.0 - clamp(d / width, 0.0, 1.0);
			float bend = t * t * (3.0 - 2.0 * t) * 0.5 * min(turn, 1.6);
			normal = normalize(normal * cos(bend) + outward * sin(bend));
			float chip = smoothstep(0.45, 0.75, wanderyn_noise(world_pos * 14.0 + outward * 3.0));
			wear = max(wear, t * (0.35 + 0.65 * chip));
			// The baked light has no direction to bend, but a rounded edge sees the light of both
			// faces, so it reads brighter than either.
			catch_light = max(catch_light, t * t * min(turn / 1.5708, 1.0));
			if (wall && outward.y > 0.7) {
				// Rain off the top: thin dark streaks, thickest under the edge, broken along it.
				vec3 along = normalize(cross(world_normal, vec3(0.0, 1.0, 0.0)));
				float u = dot(world_pos, along);
				float s = smoothstep(0.35, 0.75, wanderyn_noise(vec3(u * 6.0, world_pos.y * 0.15, 0.0)))
						* mix(0.4, 1.0, wanderyn_noise(vec3(u * 1.3, 0.0, 3.0)));
				float run = 1.0 - clamp(d / (WANDERYN_STREAKS * mix(0.4, 1.0, wanderyn_noise(vec3(u * 2.3, 0.0, 9.0)))), 0.0, 1.0);
				streaks = max(streaks, s * run * run);
			}
		} else {
			float t = 1.0 - clamp(d / WANDERYN_CORNER_SHADE, 0.0, 1.0);
			shade *= 1.0 - 0.45 * t * t * min(turn / 1.5708, 1.0);
			if (wall && outward.y < -0.7) {
				// The wall's foot, where it meets the floor.
				float g = 1.0 - clamp(d / (WANDERYN_GRIME * mix(0.5, 1.2, rough_noise)), 0.0, 1.0);
				grime = max(grime, g * g);
			} else if (world_normal.y > 0.7) {
				// The floor along a wall's foot: dirt gathers in the corner.
				float g = 1.0 - clamp(d / (0.35 * mix(0.5, 1.3, rough_noise)), 0.0, 1.0);
				grime = max(grime, g * g * 0.7);
			}
		}
	}
	float near_ground = 0.0;
	if (wanderyn_has_ground > 0.0) {
		vec2 g_uv = world_pos.xz * wanderyn_ground_uv.xy + wanderyn_ground_uv.zw;
		if (all(greaterThan(g_uv, vec2(0.0))) && all(lessThan(g_uv, vec2(1.0)))) {
			float above = world_pos.y - texture(wanderyn_ground, g_uv).r;
			near_ground = 1.0 - clamp(above / (1.6 * mix(0.5, 1.3, rough_noise)), 0.0, 1.0);
			if (wall) {
				float g = 1.0 - clamp(above / (0.9 * mix(0.5, 1.3, rough_noise)), 0.0, 1.0);
				grime = max(grime, g * g);
			}
		}
	}
	vec3 wear_tint = mix(vec3(1.0), vec3(1.28, 1.24, 1.18), wear * 0.6);
	float outdoors = clamp(sun_share * 3.0, 0.0, 1.0);
	vec3 streak_tint = mix(vec3(1.0), vec3(0.5, 0.48, 0.44), streaks * outdoors);
	vec3 grime_tint = mix(vec3(1.0), vec3(0.42, 0.4, 0.3), grime * mix(0.65, 1.0, rough_noise));
	vec3 tint = wear_tint * streak_tint * grime_tint;
	vec3 tint_srgb = tint;
	if (wanderyn_weathers > 0.0) {
		// Damp: big stains with a darker tide line at their edge, run tall down the walls, most
		// indoors and up from a wall's foot.
		float sn = wanderyn_noise(vec3(world_pos.x * 0.45, world_pos.y * 0.16, world_pos.z * 0.45)) * 0.72
				+ wanderyn_noise(world_pos * 1.9) * 0.28;
		float damp_zone = (1.0 - outdoors) + 0.5 * max(grime, near_ground);
		float lo = mix(0.8, 0.52, clamp(damp_zone, 0.0, 1.0));
		float stain = smoothstep(lo, lo + 0.04, sn) * (wall ? 1.0 : 0.45);
		float rim = stain * (1.0 - smoothstep(lo + 0.04, lo + 0.1, sn));
		vec3 damp = mix(vec3(1.0), vec3(0.62, 0.58, 0.5), stain) * mix(1.0, 0.72, rim);
		// Moss, outdoors: bold patches on the tops and ledges, up from where a wall stands in the
		// ground.
		float mn = wanderyn_noise(world_pos * 0.8) * 0.6 + wanderyn_noise(world_pos * 3.3) * 0.25
				+ wanderyn_noise(world_pos * 11.0) * 0.15;
		float moss_zone = max(smoothstep(0.55, 0.85, world_normal.y), near_ground);
		float moss = smoothstep(0.5, 0.55, mn * 0.8 + moss_zone * 0.4) * smoothstep(0.0, 0.3, moss_zone) * outdoors;
		// Moss covers the stone: its colour, not a tint of it.
		vec3 moss_albedo = vec3(0.04, 0.062, 0.018) * mix(0.7, 1.3, wanderyn_noise(world_pos * 7.0));
		vec3 to_moss = clamp(moss_albedo / max(albedo * tint * damp, vec3(0.02)), vec3(0.0), vec3(1.0));
		vec3 moss_tint = mix(vec3(1.0), to_moss, moss);
		tint *= damp * moss_tint;
		tint_srgb *= damp * mix(vec3(1.0), pow(to_moss, vec3(1.0 / 2.2)), moss);
	}
	lit_srgb = min(lit_srgb * tint_srgb * shade * (1.0 + 0.35 * catch_light), vec3(1.0));
	albedo *= tint;
}
#endif

#ifdef GOLDSRC_SPECULAR
// Light off the surface itself (GGX, as Godot's own lights shine off the models): the sun on
// marble, steel and wet stone, and the fires in the cathedral's floor.
void goldsrc_specular(inout vec3 specular, vec3 light_dir, vec3 view, vec3 normal,
		vec3 light_color, float attenuation, bool directional, vec3 albedo, float roughness,
		float metallic, vec3 world_pos) {
	if (wanderyn_surface <= 0.0) {
		return;
	}
	float ndl = dot(normal, light_dir);
	if (ndl <= 0.0) {
		return;
	}
	float shade = ndl * attenuation;
	if (directional) {
		shade *= wanderyn_live_share(world_pos);
#ifdef WANDERYN_CLOUD_SHADE
		shade *= cloud_sunlight(world_pos);
#endif
	}
	vec3 h = normalize(light_dir + view);
	float ndh = max(dot(normal, h), 0.0);
	float ndv = max(dot(normal, view), 1e-4);
	float a = max(roughness * roughness, 0.002);
	float a2 = a * a;
	float d = ndh * ndh * (a2 - 1.0) + 1.0;
	float dist = a2 / (PI * d * d);
	float k = a * 0.5;
	float vis = 0.25 / ((ndl * (1.0 - k) + k) * (ndv * (1.0 - k) + k));
	vec3 f0 = mix(vec3(0.04), albedo, metallic);
	vec3 fresnel = f0 + (1.0 - f0) * pow(1.0 - max(dot(view, h), 0.0), 5.0);
	specular += dist * vis * fresnel * light_color * shade;
}
#endif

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
