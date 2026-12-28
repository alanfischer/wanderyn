// What an entity of a map's is to Wanderyn: its classname's last word, capitalised, which is also what
// its sprite sheet is called ("wanderyn_item_torch" is a "Torch"). "" for one that isn't Wanderyn's:
// the world, the lights, the player's start.
#pragma once
#include <string.h>

#include "map.h"

class kind {
public:
	explicit kind(const map::entity & e) {
		const char * c = e.get("classname");
		if (strncmp(c, "wanderyn_", 9) != 0)
			return;
		strncpy(word_, strrchr(c, '_') + 1, sizeof word_ - 1);
		if (word_[0] >= 'a' && word_[0] <= 'z')
			word_[0] = static_cast<char>(word_[0] - 'a' + 'A');
	}
	const char * word() const { return word_; }
	bool is(const char * word) const { return strcmp(word_, word) == 0; }

private:
	char word_[12] {};
};
