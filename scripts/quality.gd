@tool
class_name Quality
extends RefCounted
## How much the device can draw. A phone's browser draws the island many times slower than a
## desktop, at a screen three times as dense, so on a phone or tablet the game draws less: the 3D at
## a lower resolution (scripts/frame_budget.gd), fewer shadow cascades and no glow (scripts/sky.gd),
## thinner and nearer grass (scripts/ground_cover.gd), and fires without shadows (scripts/flame.gd).
##
## In the browser the page's address can choose: ?quality=low or ?quality=high. Otherwise a touch
## screen (a coarse pointer, as the page itself asks; it catches iPads, which call themselves Macs)
## or a native mobile export is low.

static var _low := -1


## Godot's own global light on the maps and models, and a camera's eye (scripts/lighting.gd): the
## desktop's Forward+ renderer only. `-- --classic-lighting` on the command line turns it off, to
## compare.
static func full_lighting() -> bool:
	return RenderingServer.get_current_rendering_method() == "forward_plus" and not low() \
		and not "--classic-lighting" in OS.get_cmdline_user_args()


## The game's sun on the maps in place of their lightmaps' (scripts/sky.gd use_map_sun), so the walls
## and the ground beside them are lit from the same place: on the desktop's Forward+ renderer as
## part of its lighting, and in the browser (Compatibility), phones included. `-- --classic-lighting`
## turns it off, to compare.
static func live_map_sun() -> bool:
	if "--classic-lighting" in OS.get_cmdline_user_args():
		return false
	return full_lighting() or RenderingServer.get_current_rendering_method() == "gl_compatibility"


## Sharper map textures (scripts/hd_textures.gd): not on a phone or tablet, whose browser would
## download them and whose memory would hold them. `-- --classic-textures` on the command line turns
## them off, to compare.
static func full_textures() -> bool:
	return not low() and not "--classic-textures" in OS.get_cmdline_user_args()


static func low() -> bool:
	if _low < 0:
		_low = 1 if _detect() else 0
	return _low == 1


## A flag in the page's address (?name or ?name=value), "" where there is none or no page.
static func page_param(name: String) -> String:
	if not OS.has_feature("web"):
		return ""
	var value = JavaScriptBridge.eval(
		"(() => { const p = new URLSearchParams(location.search); return p.has('%s') ? (p.get('%s') || 'yes') : ''; })()"
		% [name, name], true)
	return str(value).to_lower() if value != null else ""


static func _detect() -> bool:
	if Engine.is_editor_hint():
		return false
	match page_param("quality"):
		"low":
			return true
		"high":
			return false
	if OS.has_feature("web"):
		return bool(JavaScriptBridge.eval("matchMedia('(pointer:coarse)').matches", true))
	return OS.has_feature("mobile")
