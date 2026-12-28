extends RefCounted
## What the soldiers' recorded lines say, and the golem's roar: the captions shown while each
## plays, in Godot (scripts/story_manager.gd's) and on the native builds (native/wanderyn/cast.h's,
## through native/wanderyn/lines_gen.h, which native/tools/lines.py makes of this file: edit this,
## not that). The game has only the recordings, so these were written down from them by
## speech-to-text (faster-whisper) and checked by ear. Line n is item n - 1.

const BOB: Array[String] = [
	"Now that was an incredible storm. It's pretty hard to believe that you're the only survivor. Well, we still take any help we can get. The others are all back at the outpost, so we had better hurry. You can follow me.",
	"Oh, by the way, my crossbow was broken on the way here, so I'm not much good on the way back. You'd better be ready to use that oar. Let's make a run for it.",
	"Look out! Here they come!",
]

const JEFF: Array[String] = [
	"Just you, huh? Well, at least someone made it back.",
	"We go for it, that's what. That portal has to be closed before anything else gets through it.",
	"We don't have to. There's a cellar on the north side. Hopefully it's still open. That is our only chance.",
	"Well okay then, we've got a sword back in the shack over there. Grab it and follow us.",
	"Will you come with us or not? Man, you better hurry up.",
	"Hey, Fred! Oh man, we lost another one. Unbelievable.",
	"Oh man, not again!",
]

const FRED: Array[String] = [
	"Huh, so now what?",
	"That castle's locked up tight. We can't just walk in.",
	"You're the boss.",
	"Incoming!",
]

const GOLEM_ROAR := "ROAR!"


## Line n of the soldier named who ("Bob", "Jeff" or "Fred"), or "".
static func text(who: String, line: int) -> String:
	var lines: Array[String] = BOB if who == "Bob" else JEFF if who == "Jeff" else FRED if who == "Fred" else []
	return lines[line - 1] if line >= 1 and line <= lines.size() else ""
