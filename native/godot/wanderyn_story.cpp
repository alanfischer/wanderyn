#include "wanderyn_story.h"

#include <godot_cpp/core/class_db.hpp>
#include <godot_cpp/variant/dictionary.hpp>

using namespace godot;

namespace {

void put(float (&out)[3], const Vector3 & v) {
	out[0] = v.x;
	out[1] = v.y;
	out[2] = v.z;
}

} // namespace

void WanderynStory::set_actor(int who, bool present, const Vector3 & pos, bool speaking) {
	if (who < 0 || who >= story::actors)
		return;
	seen_.present[who] = present;
	seen_.speaking[who] = speaking;
	put(seen_.pos[who], pos);
}

int WanderynStory::set_point(const String & name, int number, const Vector3 & pos) {
	const story::point p = story::point_of(name.utf8().get_data(), number);
	if (p == story::no_point)
		return -1;
	seen_.has[p] = true;
	put(seen_.at[p], pos);
	return p;
}

void WanderynStory::set_portal(bool present, const Vector3 & pos) {
	seen_.has[story::portal] = present;
	put(seen_.at[story::portal], pos);
}

void WanderynStory::clear_points() {
	for (bool & h : seen_.has)
		h = false;
}

void WanderynStory::set_golem(bool present, bool roaring, bool dead) {
	seen_.golem = present;
	seen_.golem_roaring = roaring;
	seen_.golem_dead = dead;
}

Array WanderynStory::think() {
	story::command said[8];
	const int n = tale_.think(seen_, said, 8);
	Array out;
	for (int i = 0; i < n; ++i) {
		Dictionary c;
		c["what"] = static_cast<int>(said[i].what);
		c["who"] = said[i].who == story::nobody ? -1 : static_cast<int>(said[i].who);
		c["arg"] = static_cast<int>(said[i].arg);
		c["target"] = said[i].target == story::nobody ? -1 : static_cast<int>(said[i].target);
		out.push_back(c);
	}
	return out;
}

void WanderynStory::_bind_methods() {
	ClassDB::bind_method(D_METHOD("get_step"), &WanderynStory::get_step);
	ClassDB::bind_method(D_METHOD("set_step", "step"), &WanderynStory::set_step);
	ClassDB::bind_method(D_METHOD("set_actor", "who", "present", "pos", "speaking"), &WanderynStory::set_actor);
	ClassDB::bind_method(D_METHOD("set_point", "name", "number", "pos"), &WanderynStory::set_point);
	ClassDB::bind_method(D_METHOD("set_portal", "present", "pos"), &WanderynStory::set_portal);
	ClassDB::bind_method(D_METHOD("clear_points"), &WanderynStory::clear_points);
	ClassDB::bind_method(D_METHOD("set_voice_waiting", "waiting"), &WanderynStory::set_voice_waiting);
	ClassDB::bind_method(D_METHOD("set_golem", "present", "roaring", "dead"), &WanderynStory::set_golem);
	ClassDB::bind_method(D_METHOD("think"), &WanderynStory::think);

	const StringName cls = get_class_static();
	ClassDB::bind_integer_constant(cls, "Actor", "PLAYER", story::player);
	ClassDB::bind_integer_constant(cls, "Actor", "BOB", story::bob);
	ClassDB::bind_integer_constant(cls, "Actor", "JEFF", story::jeff);
	ClassDB::bind_integer_constant(cls, "Actor", "FRED", story::fred);
	ClassDB::bind_integer_constant(cls, "Act", "FACE", static_cast<int>(story::act::face));
	ClassDB::bind_integer_constant(cls, "Act", "SAY", static_cast<int>(story::act::say));
	ClassDB::bind_integer_constant(cls, "Act", "WALK", static_cast<int>(story::act::walk));
	ClassDB::bind_integer_constant(cls, "Act", "LOAD_LEVEL_2", static_cast<int>(story::act::load_level_2));
	ClassDB::bind_integer_constant(cls, "Act", "PLAY", static_cast<int>(story::act::play));
	ClassDB::bind_integer_constant(cls, "Act", "SHOW_PORTAL", static_cast<int>(story::act::show_portal));
	ClassDB::bind_integer_constant(cls, "Act", "CREDITS", static_cast<int>(story::act::credits));
	ClassDB::bind_integer_constant(cls, "Music", "MUSIC_CATHEDRAL", story::music_cathedral);
	ClassDB::bind_integer_constant(cls, "Music", "MUSIC_STOP", story::music_stop);
	ClassDB::bind_integer_constant(cls, "Music", "MUSIC_BATTLE", story::music_battle);
	ClassDB::bind_integer_constant(cls, "Music", "MUSIC_FALLEN", story::music_fallen);
}
