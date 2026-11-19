// A flame sprite drawn on black, which reads over daylight as well as it glows at night.
// Stands upright and turns to the camera about Y.
shader_type spatial;
render_mode unshaded, blend_premul_alpha, depth_draw_never, cull_disabled, shadows_disabled, fog_disabled;

uniform sampler2D frame : source_color, filter_linear, repeat_disable;

void vertex() {
	MODELVIEW_MATRIX = VIEW_MATRIX * mat4(
		vec4(normalize(cross(vec3(0.0, 1.0, 0.0), MAIN_CAM_INV_VIEW_MATRIX[2].xyz)), 0.0),
		vec4(0.0, 1.0, 0.0, 0.0),
		vec4(normalize(cross(MAIN_CAM_INV_VIEW_MATRIX[0].xyz, vec3(0.0, 1.0, 0.0))), 0.0),
		MODEL_MATRIX[3]);
	MODELVIEW_NORMAL_MATRIX = mat3(MODELVIEW_MATRIX);
}

void fragment() {
	vec3 c = texture(frame, UV).rgb;
	// Premultiplied: the dim edges only add, the bright core covers what is behind.
	ALBEDO = c;
	ALPHA = smoothstep(0.15, 0.6, max(c.r, max(c.g, c.b)));
}
