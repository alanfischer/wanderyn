// A fire's sparks (scripts/flame.gd): round specks that face the eye and fade as they cool.
// They only add their light: premultiplied, with no cover. (By blend_add, the Compatibility renderer
// left the alpha out beside the island's campfire, and they came out as full squares.)
shader_type spatial;
render_mode unshaded, blend_premul_alpha, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;

void vertex() {
	MODELVIEW_MATRIX = VIEW_MATRIX * mat4(MAIN_CAM_INV_VIEW_MATRIX[0], MAIN_CAM_INV_VIEW_MATRIX[1],
		MAIN_CAM_INV_VIEW_MATRIX[2], MODEL_MATRIX[3]);
}

void fragment() {
	ALBEDO = COLOR.rgb * COLOR.a * (1.0 - smoothstep(0.3, 1.0, length(UV * 2.0 - 1.0)));
#if CURRENT_RENDERER != RENDERER_COMPATIBILITY
	ALBEDO *= vec3(1.0, 0.45, 0.16);  // as shaders/fire.gdshader
#endif
	ALPHA = 0.0;
}
