// The PC tools' file reading, one copy for all of them: the native renderers, the walk check, the
// map tools and the calculator's simulator.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

#include <vector>

namespace host {

// The whole of path. Exits, saying why, if it can't be read.
inline std::vector<uint8_t> read_file(const char * path) {
	FILE * f = fopen(path, "rb");
	if (!f) {
		perror(path);
		exit(1);
	}
	std::vector<uint8_t> v;
	uint8_t buf[65536];
	size_t n;
	while ((n = fread(buf, 1, sizeof buf, f)) > 0)
		v.insert(v.end(), buf, buf + n);
	fclose(f);
	return v;
}

} // namespace host
