shader_type spatial;
// Stone the game adds to a map (rubble, capstones, corner stones), lit as the map's own faces are,
// by shaders/goldsrc_hook.gdshaderinc: its texture times the map's baked light where it lies, from
// GoldSrcEdges.light (gamma, halved so it fits, in COLOR), with the sky's share of it turned down by
// the time of day and the clouds and the live sun's share taken out, composited in gamma and
// clamped as GoldSrc did; and Godot's own lights on top, the live sun in its share, the fires as
// they are. So it sits in the map's light by day and by night, indoors and out. A little shading by
// which way each face turns keeps the pieces' shape. The texture is laid on in world space at the
// map's own texel size.
render_mode cull_back, ambient_light_disabled, specular_disabled;

#if CURRENT_RENDERER != RENDERER_COMPATIBILITY
#include "res://addons/overcast/shaders/clouds.gdshaderinc"
#define MAP_STONE_CLOUDS
#endif

global uniform vec3 wanderyn_sky_light;
global uniform vec3 wanderyn_sun_light;
global uniform float wanderyn_live_sun;
global uniform float wanderyn_live_reach;

uniform sampler2D albedo_texture : source_color, filter_linear_mipmap_anisotropic;
uniform vec2 texel_metres = vec2(1.6);
// How much a face turned up catches over one turned sideways, and one turned down loses.
uniform float shape_shading = 0.18;
// The sky shares come per instance (a MultiMesh's custom data) or per vertex (CUSTOM0).
uniform bool instanced = false;

varying vec3 world_pos;
varying vec3 world_normal;
varying vec2 sky_share;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
	sky_share = instanced ? INSTANCE_CUSTOM.xy : CUSTOM0.xy;
}

vec3 to_srgb(vec3 c) {
	return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

vec3 to_linear(vec3 c) {
	return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

float live_share(vec3 p) {
#ifdef MAP_STONE_CLOUDS
	float d = distance(p, overcast_viewer);
	return wanderyn_live_sun * (1.0 - smoothstep(0.8 * wanderyn_live_reach, wanderyn_live_reach, d));
#else
	return 0.0;
#endif
}

float clouds(vec3 p) {
#ifdef MAP_STONE_CLOUDS
	return cloud_sunlight(p);
#else
	return 1.0;
#endif
}

void fragment() {
	vec3 w = pow(abs(world_normal), vec3(4.0));
	w /= w.x + w.y + w.z;
	vec2 s = 1.0 / texel_metres;
	vec3 tex = texture(albedo_texture, world_pos.zy * vec2(s.x, -s.y)).rgb * w.x
			+ texture(albedo_texture, world_pos.xz * s).rgb * w.y
			+ texture(albedo_texture, world_pos.xy * vec2(s.x, -s.y)).rgb * w.z;
	// As goldsrc_lightmap does.
	float share = sky_share.x;
	vec3 sky = wanderyn_sky_light + wanderyn_sun_light * (share > 0.0 ? clouds(world_pos) : 1.0);
	float direct = min(sky_share.y, share) * live_share(world_pos);
	vec3 kept = vec3(1.0 - share) + (share - direct) * sky;
	vec3 light = COLOR.rgb * 2.0 * pow(max(kept, vec3(0.0)), vec3(0.55));
	float shape = 1.0 - shape_shading + shape_shading * world_normal.y;
	EMISSION = to_linear(min(to_srgb(tex) * light * shape, vec3(1.0)));
	ALBEDO = tex;
}

void light() {
	float shade = max(dot(NORMAL, LIGHT), 0.0) * ATTENUATION;
	if (LIGHT_IS_DIRECTIONAL) {
		shade *= live_share(world_pos) * clouds(world_pos);
	}
	DIFFUSE_LIGHT += LIGHT_COLOR * shade / PI;
}
