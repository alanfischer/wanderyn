// The C++ host of sample.gd (sample_host.gd's twin), and a run of it: prints what it said, a
// line each, as run_sample.gd does in Godot. ../run.sh builds it on gdsub.py's sample_gen.h.
#include <stdint.h>
#include <stdio.h>

struct vec3 { // single precision, as Godot's Vector3 is
	float x = 0, y = 0, z = 0;
	vec3 operator+(const vec3 & b) const { return { x + b.x, y + b.y, z + b.z }; }
	vec3 operator-(const vec3 & b) const { return { x - b.x, y - b.y, z - b.z }; }
	vec3 operator-() const { return { -x, -y, -z }; }
	vec3 operator*(double k) const {
		const float f = static_cast<float>(k);
		return { x * f, y * f, z * f };
	}
	static constexpr vec3 make(double x, double y, double z) { return { float(x), float(y), float(z) }; }
	double get_x() const { return x; }
	double get_y() const { return y; }
	double get_z() const { return z; }
	double length() const { return __builtin_sqrtf(x * x + y * y + z * z); }
	double distance_to(const vec3 & b) const { return (*this - b).length(); }
};

struct host {
	using real = double;
	using vec = vec3;
	static constexpr real lit(double x) { return x; }

	void out(int32_t x) { printf("%d\n", x); }
	void out_real(real x) { printf("%.4f\n", x); }
	void out_vec(vec v) { printf("%.4f %.4f %.4f\n", v.x, v.y, v.z); }
	vec corner(int32_t k) { return { k * 0.5f, 4.0f - k, k * k * 0.25f }; }
	void out_bool(bool b) { printf("%s\n", b ? "true" : "false"); }
};

#include "sample_gen.h"

int main() {
	sample::Sample<host> s;
	s.run();
	return 0;
}
