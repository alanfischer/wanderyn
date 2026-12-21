// The walk's check on a PC (walk.h): the scripted player on a map for 1200 ticks, and the hash of
// the player after each, as a WALK_HASH line. gba/'s `make check` holds the GBA's against it.
//
//   walk_hash NAME MAP.bin HULLS.bin
#include <stdio.h>
#include <vector>

#include "host_file.h"
#include "walk.h"

int main(int argc, char ** argv) {
	if (argc < 4) {
		fprintf(stderr, "usage: %s NAME MAP.bin HULLS.bin\n", argv[0]);
		return 2;
	}
	std::vector<uint8_t> map = host::read_file(argv[2]), hulls = host::read_file(argv[3]);
	if (!walk::init(map.data(), hulls.data())) {
		fprintf(stderr, "%s: hull blob rejected\n", argv[3]);
		return 1;
	}
	printf("WALK_HASH %s %016llx\n", argv[1], static_cast<unsigned long long>(walk::script_hash(1200)));
	return 0;
}
