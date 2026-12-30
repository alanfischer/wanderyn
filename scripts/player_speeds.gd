class_name PlayerSpeeds
## How the player moves, for every build: Godot's player.gd reads this, and the GBA and the calculator the C++
## gdsub makes of it (native/wanderyn/player_speeds_gen.h). Metres and seconds.

const WALK := 5.0
const SPRINT := 10.0
const JUMP := 6.0
const GRAVITY := 14.7  # half as much again as the world's 9.8
