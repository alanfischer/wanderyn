// Made by native/tools/lines.py from scripts/story/lines.gd: edit that, not this.
// What the soldiers' recorded lines say, and the golem's roar: the captions.
#pragma once

#include "story.h"

namespace lines {

constexpr const char * golem_roar = "ROAR!";

// Line n of who's (a soldier), from 1; "" for none.
inline const char * text(story::Actor who, int line) {
	static const char * const bob[] = {
		"Now that was an incredible storm. It's pretty hard to believe that you're the only survivor. Well, we still take any help we can get. The others are all back at the outpost, so we had better hurry. You can follow me.",
		"Oh, by the way, my crossbow was broken on the way here, so I'm not much good on the way back. You'd better be ready to use that oar. Let's make a run for it.",
		"Look out! Here they come!",
	};
	static const char * const jeff[] = {
		"Just you, huh? Well, at least someone made it back.",
		"We go for it, that's what. That portal has to be closed before anything else gets through it.",
		"We don't have to. There's a cellar on the north side. Hopefully it's still open. That is our only chance.",
		"Well okay then, we've got a sword back in the shack over there. Grab it and follow us.",
		"Will you come with us or not? Man, you better hurry up.",
		"Hey, Fred! Oh man, we lost another one. Unbelievable.",
		"Oh man, not again!",
	};
	static const char * const fred[] = {
		"Huh, so now what?",
		"That castle's locked up tight. We can't just walk in.",
		"You're the boss.",
		"Incoming!",
	};
	const char * const * t = who == story::BOB ? bob : who == story::JEFF ? jeff : fred;
	const int n = who == story::BOB ? 3 : who == story::JEFF ? 7 : 4;
	return line >= 1 && line <= n ? t[line - 1] : "";
}

} // namespace lines
