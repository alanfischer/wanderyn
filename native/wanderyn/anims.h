// The animations Wanderyn's sprite sheets can have (render_sprites.gd renders them), numbered as
// maps.mk's ANIMS lists them for lite-godot's sprites.py. A sheet without one plays its first. The
// darklings' roll, stand, attack, leap and die play once, and the golem's roar, attack (its throw)
// and die.
#pragma once
#include <stdint.h>

namespace anims {

enum anim : uint8_t { idle, run, talk, roll, stand, attack, leap, die, roar, count };

} // namespace anims
