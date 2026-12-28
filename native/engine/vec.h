// A place or a way as a game's scripts see it: what Godot's Vector3 is in the C++ tools/gdsub.py
// makes of them (Host::vec), for a host whose floats are thousandths of a metre. Held in Q16 map
// units; a unit vector is a metre long. Integer only, so every build agrees bit for bit.
#pragma once
#include <stdint.h>

#include "space.h"

namespace space {

struct vec {
	int32_t x = 0, y = 0, z = 0;

	static vec of(const int32_t * v) { return { v[0], v[1], v[2] }; }
	void onto(int32_t v[3]) const { v[0] = x, v[1] = y, v[2] = z; }

	vec operator+(const vec & b) const { return { x + b.x, y + b.y, z + b.z }; }
	vec operator-(const vec & b) const { return { x - b.x, y - b.y, z - b.z }; }
	vec operator-() const { return { -x, -y, -z }; }
	// Times k thousandths.
	vec operator*(int32_t k) const { return { scaled(x, k), scaled(y, k), scaled(z, k) }; }

	// Thousandths of a metre, rounded down.
	int32_t length() const { return static_cast<int32_t>(space::length(x, y, z) * 1000 / metre); }
	int32_t distance_to(const vec & b) const {
		const int32_t p[3] = { x, y, z }, q[3] = { b.x, b.y, b.z };
		return static_cast<int32_t>(space::distance(p, q, false) * 1000 / metre);
	}

private:
	static int32_t scaled(int32_t v, int32_t k) { return static_cast<int32_t>(int64_t(v) * k / 1000); }
};

} // namespace space
