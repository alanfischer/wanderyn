// See walk.h. The level and the world are walk_main.cpp's, built in place the same way: as
// globals with constructors they would need static initialisation and atexit, and the
// calculator's C++ runtime is kept to nothing (no exceptions, RTTI or guarded statics).
#include "walk.h"

#include <string.h>

#include <new>

#include "hull_blob.h"
#include "lite_world.h"
#include "map.h"
#include "walk_script.h"

#include <pmove.h>
#include <pmove_lite.h>

#if defined(__sh__)
// Nothing is freed on the calculator. The level's vtable names its deleting destructor, which
// would bring libstdc++'s operator delete, and malloc behind it, into the add-in.
void operator delete(void *) noexcept {}
void operator delete(void *, unsigned) noexcept {}
#endif

namespace walk {
namespace {

using F = pmove::F;
using lite_t = hop::lite::world<F, 1, 1, true>;
using player_world = pmove_lite::world<lite_t, lite_world::level>;

const uint8_t * map_ = nullptr;
const map::ground * ground_ = nullptr; // the island's; none in the cathedral
hopbsp::hull<F> hulls_[4];
constexpr pmove::config config_ = walk_script::player_config();

alignas(lite_world::level) uint8_t level_mem_[sizeof(lite_world::level)];
alignas(lite_t) uint8_t lite_mem_[sizeof(lite_t)];
alignas(player_world) uint8_t world_mem_[sizeof(player_world)];
lite_world::level * level_ = nullptr;
player_world * world_ = nullptr;
pmove::player player_, prev_;

// pmove's world, fresh, with the player's body where p is.
void reset_world(const pmove::player & p) {
	lite_t * lite = new (lite_mem_) lite_t();
	lite->set_traceable(level_);
	world_ = new (world_mem_) player_world();
	world_->lite = lite;
	world_->level = level_;
	world_->add(p);
}

void tick_with(const pmove::command & c) {
	prev_ = player_;
	pmove::tick(player_, c, *world_, config_);
	world_->place(player_);
}

} // namespace

bool init(const uint8_t * map, const uint8_t * hulls) {
	if (!hulls::load_hulls(hulls, hulls_))
		return false;
	map_ = map;
	ground_ = map::ground_of(map);
	F mins[3], maxs[3];
	lite_world::bound_of(map, ground_, mins, maxs);
	level_ = new (level_mem_) lite_world::level(hulls_, ground_, mins, maxs);
	walk_script::start_pose s = walk_script::start_of(map);
	return place_eye(s.eye);
}

bool place_eye(const int32_t eye[3]) {
	pmove::player p;
	for (int i = 0; i < 3; ++i)
		p.origin[i] = F::from_raw(eye[i]);
	p.origin[2] = p.origin[2] - F::from_int(pmove::eye_above_origin);
	// Hull 1 is the player's box grown into the map: a point in its solid is a box that doesn't
	// fit. Outside the map is solid too.
	if (hopbsp::hull_point_contents(hulls_[1], hulls_[1].root, p.origin) == hop_bsp::CONTENTS_SOLID)
		return false;
	player_ = prev_ = p;
	reset_world(player_);
	return true;
}

void start_pose(int32_t eye[3], int & yaw) {
	const walk_script::start_pose s = walk_script::start_of(map_);
	for (int i = 0; i < 3; ++i)
		eye[i] = s.eye[i];
	yaw = s.yaw;
}

int tick(int yaw, int forward, int side, bool jump, bool sprint) {
	const int before = world_->traces;
	tick_with(walk_script::make_command(yaw, forward, side, jump, sprint));
	return world_->traces - before;
}

void eye_between(int32_t a, int32_t eye[3]) {
	for (int i = 0; i < 3; ++i) {
		const int32_t d = player_.origin[i].raw - prev_.origin[i].raw;
		eye[i] = prev_.origin[i].raw + static_cast<int32_t>((static_cast<int64_t>(d) * a) >> 16);
	}
	eye[2] += pmove::eye_above_origin << 16;
}

void origin(int32_t o[3]) {
	for (int i = 0; i < 3; ++i)
		o[i] = player_.origin[i].raw;
}

bool on_ground() { return player_.on_ground; }
bool in_water() { return player_.in_water; }

uint64_t script_hash(int n) {
	walk_script::walk_state w = walk_script::start_at(walk_script::start_of(map_), ground_);
	player_ = w.player;
	reset_world(player_);
	uint64_t h = 0xcbf29ce484222325ull;
	for (int t = 0; t < n; ++t) {
		tick_with(w.bot.step(player_));
		h = walk_script::hash_player(h, player_);
	}
	return h;
}

} // namespace walk
