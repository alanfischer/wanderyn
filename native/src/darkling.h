// The darklings for the native builds: the C++ that native/tools/gdsub.py makes of
// scripts/darkling/darkling_brain.gd (darkling_gen.h, the one copy of what a darkling decides),
// and its host here, the twin of scripts/darkling/darkling_brain_host.gd. Each host function
// hands on to the darkling's body by the same name, as the Godot host hands on to
// scripts/darkling.gd; the body is the game's (cast.h's on the calculator).
//
// The brain's floats are thousandths here: its metres whole millimetres, its seconds whole
// milliseconds, so it is integer on every target. Plain C++17, no heap.
#pragma once
#include <stdint.h>

#include "darkling_gen.h"

namespace darkling {

// The brain's host over a body of type Body, which has each function below by the same name.
template <typename Body> class host {
public:
	using real = int32_t;
	static constexpr real lit(double v) { return static_cast<real>(v * 1000 + (v < 0 ? -0.5 : 0.5)); }

	Body * body = nullptr;

protected:
	bool has_target() const { return body->has_target(); }
	real distance_to_target() const { return body->distance_to_target(); }
	real target_distance_from_spawn() const { return body->target_distance_from_spawn(); }
	bool sees_target() const { return body->sees_target(); }
	bool on_ground() const { return body->on_ground(); }
	bool rolled_into_something() { return body->rolled_into_something(); }
	real height_above_spawn() const { return body->height_above_spawn(); }
	bool animation_over() const { return body->animation_over(); }
	real animation_time() const { return body->animation_time(); }

	void drop_dead_target() { body->drop_dead_target(); }
	void target_player() { body->target_player(); }
	void choose_target() { body->choose_target(); }
	void hide_away() { body->hide_away(); }
	void fall_from_sky() { body->fall_from_sky(); }
	void roll_toward_target() { body->roll_toward_target(); }
	void land() { body->land(); }
	void stand_up() { body->stand_up(); }
	void stop() { body->stop(); }
	void face_target(real dt) { body->face_target(dt); }
	void walk_toward_target() { body->walk_toward_target(); }
	void animate(Anim a) { body->animate(a); }
	void strike() { body->strike(); }
	void leap() { body->leap(); }
	void hurt_target(real reach) { body->hurt_target(reach); }
};

// A darkling's brain on its body.
template <typename Body> using brain = DarklingBrain<host<Body>>;

} // namespace darkling
