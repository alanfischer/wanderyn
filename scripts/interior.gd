extends WorldEnvironment
## Indoors, on the desktop (Quality.full_lighting): no sky, the fires and the maps' lit walls light
## what moves (scripts/lighting.gd), a thin haze holds the firelight, and the eye gets used to the
## dark. Anywhere else the level is drawn as it always was, with no environment of its own.

## The haze: thin enough to see the far end through, thick enough to catch the fires.
const HAZE_DENSITY := 0.02


func _ready() -> void:
	if environment != null or not Quality.full_lighting():
		return
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color.BLACK
	env.ambient_light_source = Environment.AMBIENT_SOURCE_DISABLED
	env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	env.glow_enabled = true
	env.glow_intensity = 0.6
	env.glow_bloom = 0.1
	env.glow_hdr_threshold = 1.0
	env.ssr_enabled = true
	env.volumetric_fog_enabled = true
	env.volumetric_fog_density = HAZE_DENSITY
	env.volumetric_fog_albedo = Color(0.9, 0.85, 0.8)
	env.volumetric_fog_anisotropy = 0.5
	env.volumetric_fog_length = 48.0
	env.volumetric_fog_ambient_inject = 0.0
	Lighting.apply(self, env, false)
	environment = env
