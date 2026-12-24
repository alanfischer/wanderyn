shader_type spatial;
// Stone the game adds to a map indoors (rubble, capstones, corner stones), lit as the map's own faces
// are: its texture times the map's baked light where it lies (COLOR, from GoldSrcEdges.light, gamma,
// halved so it fits), composited in gamma and clamped as GoldSrc did, so it sits in the map's light
// instead of under the torches' real-time lights, which the map's faces never see. A little shading
// by which way each face turns keeps the pieces' shape. The texture is laid on in world space at the
// map's own texel size.
render_mode unshaded, cull_back;

uniform sampler2D albedo_texture : source_color, filter_linear_mipmap_anisotropic;
uniform vec2 texel_metres = vec2(1.6);
// How much a face turned up catches over one turned sideways, and one turned down loses.
uniform float shape_shading = 0.18;

varying vec3 world_pos;
varying vec3 world_normal;

void vertex() {
	world_pos = (MODEL_MATRIX * vec4(VERTEX, 1.0)).xyz;
	world_normal = normalize((MODEL_MATRIX * vec4(NORMAL, 0.0)).xyz);
}

vec3 to_srgb(vec3 c) {
	return mix(c * 12.92, 1.055 * pow(c, vec3(1.0 / 2.4)) - 0.055, step(vec3(0.0031308), c));
}

vec3 to_linear(vec3 c) {
	return mix(c / 12.92, pow((c + 0.055) / 1.055, vec3(2.4)), step(vec3(0.04045), c));
}

void fragment() {
	vec3 w = pow(abs(world_normal), vec3(4.0));
	w /= w.x + w.y + w.z;
	vec2 s = 1.0 / texel_metres;
	vec3 tex = texture(albedo_texture, world_pos.zy * vec2(s.x, -s.y)).rgb * w.x
			+ texture(albedo_texture, world_pos.xz * s).rgb * w.y
			+ texture(albedo_texture, world_pos.xy * vec2(s.x, -s.y)).rgb * w.z;
	// Faces turned up catch a little more, faces turned down a little less.
	float shape = 1.0 - shape_shading + shape_shading * world_normal.y;
	vec3 lit = min(to_srgb(tex) * COLOR.rgb * 2.0 * shape, vec3(1.0));
	ALBEDO = to_linear(lit);
}
