// WanderynStory: the story's steps (native/src/story.h) for GDScript. scripts/story_manager.gd
// reports what it sees, calls think(), and carries out what comes back; the steps themselves
// are the same C++ the calculator runs.
#pragma once

#include <godot_cpp/classes/ref_counted.hpp>
#include <godot_cpp/variant/array.hpp>
#include <godot_cpp/variant/string.hpp>
#include <godot_cpp/variant/vector3.hpp>

#include "story.h"

class WanderynStory : public godot::RefCounted {
	GDCLASS(WanderynStory, godot::RefCounted);

public:
	int get_step() const { return tale_.get_step(); }
	void set_step(int step) { tale_.set_step(static_cast<story::step>(step)); }

	// What the story sees, in Godot's space: metres, y up.
	void set_actor(int who, bool present, const godot::Vector3 & pos, bool speaking);
	// A story point by its entity's name and number ("Jeff", 2); its id, or -1 for none the
	// story knows.
	int set_point(const godot::String & name, int number, const godot::Vector3 & pos);
	void set_portal(bool present, const godot::Vector3 & pos);
	void clear_points();
	void set_voice_waiting(bool waiting) { seen_.voice_waiting = waiting; }
	void set_golem(bool present, bool roaring, bool dead);

	// One think: what should happen, each a Dictionary of what, who, arg and target.
	godot::Array think();

protected:
	static void _bind_methods();

private:
	story::machine<float> tale_ { story::godot_space };
	story::facts<float> seen_;
};
