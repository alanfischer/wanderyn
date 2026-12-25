class_name Lighting
extends RefCounted
## The desktop's lighting (Quality.full_lighting: Forward+, not a phone), over what every build has:
##
## - Global light (SDFGI): the terrain, the models and the fog take light from what is round them,
##   the sky they can see and the light the maps' walls give off, so the soldiers darken in a
##   doorway and warm by a fire, and a cave of the island's rock is dark inside. It works with no
##   bake, so it follows the time of day and the weather. The maps keep their lightmaps for this:
##   GoldSrc's compiler already bounced the light round them.
## - The live sun (shaders/goldsrc_hook.gdshaderinc, scripts/sky.gd): on the island the maps take
##   their sun from SunLight, so their shadows turn with the day and the models cast theirs on them.
## - A camera's eye: AgX keeps colour in the bright sky and the fires, and the exposure follows what
##   is in view, so the cathedral is dark as it is entered and opens up as the eye gets used to it.

## How bright the scene is drawn for (lower is darker): the island by day comes out about as before.
const EXPOSURE_SCALE := 0.3
## The same for the island by night, as an eye that knows it is night sees it: exposed as the day is,
## a dark sky comes out a pale one.
const NIGHT_EXPOSURE_SCALE := 0.22
## How far the eye opens up in the dark (ISO; 100 is as the scene is lit), and how far it stops
## down in the light.
const DARK_SENSITIVITY := 200.0
const LIGHT_SENSITIVITY := 50.0
## How fast it gets used to a change: a few seconds walking into the dark.
const ADAPT_SPEED := 0.3


## Global light, tone and exposure on env and the camera attributes of world_env. Outdoors the
## sky lights the scene too; indoors only the fires and the maps' walls do.
static func apply(world_env: WorldEnvironment, env: Environment, outdoors: bool) -> void:
	env.sdfgi_enabled = true
	env.sdfgi_use_occlusion = true
	env.sdfgi_read_sky_light = outdoors
	env.sdfgi_bounce_feedback = 0.4
	# The island's cascades reach 205 m; the cathedral's half that, at twice the detail.
	env.sdfgi_min_cell_size = 0.2 if outdoors else 0.1
	# Indoors the walls' light is all there is to bounce, and the models are dark stone and cloth.
	env.sdfgi_energy = 1.0 if outdoors else 1.5
	# The global light brightens the fog too: outdoors a little, or rain's mist turns milky; indoors
	# fully, so the haze holds the firelight off the walls.
	env.volumetric_fog_gi_inject = 0.3 if outdoors else 1.0
	env.ssao_enabled = true
	env.ssil_enabled = true
	env.tonemap_mode = Environment.TONE_MAPPER_AGX
	env.tonemap_agx_contrast = 1.25
	var eye := CameraAttributesPractical.new()
	eye.auto_exposure_enabled = true
	eye.auto_exposure_scale = EXPOSURE_SCALE
	eye.auto_exposure_speed = ADAPT_SPEED
	eye.auto_exposure_min_sensitivity = LIGHT_SENSITIVITY
	eye.auto_exposure_max_sensitivity = DARK_SENSITIVITY
	world_env.camera_attributes = eye


## Turns world_env's eye from day's exposure to night's as `night` goes from 0 to 1.
static func set_night(world_env: WorldEnvironment, night: float) -> void:
	var eye := world_env.camera_attributes as CameraAttributesPractical
	if eye:
		eye.auto_exposure_scale = lerpf(EXPOSURE_SCALE, NIGHT_EXPOSURE_SCALE, night)
