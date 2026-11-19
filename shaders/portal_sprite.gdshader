// The portal's swirl: additive, its brightness as its alpha.
shader_type spatial;
render_mode blend_add, unshaded, cull_disabled, depth_draw_opaque, fog_disabled;

uniform sampler2D portal_texture : source_color;

void fragment() {
	vec4 col = texture(portal_texture, UV);
	ALBEDO = col.rgb * 1.5;
	ALPHA = max(col.r, max(col.g, col.b));
}
