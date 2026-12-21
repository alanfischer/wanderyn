#!/usr/bin/env python3
"""Writes random story scenarios (native/tests/story/*.scenario's format) for ./run.sh to play through
every build of the story, which must all say the same.

    story_fuzz.py out_dir [count] [seed]

Every position is on an eighth-of-a-metre grid within 60 m of the origin, so its distances
squared are exact in a float, a double and Q16 alike: a soldier exactly 4 m off is exactly 4 m
off in every build, and the story's strict "nearer than" agrees about it."""
import os
import random
import sys

ACTORS = ["PLAYER", "BOB", "JEFF", "FRED"]
POINTS = ["BOB_1", "BOB_2", "BOB_3", "JEFF_1", "JEFF_2", "JEFF_3", "JEFF_4", "FRED_1", "FRED_2",
          "FRED_3", "LOAD_LEVEL_2", "PORTAL"]
# Where a scenario may start: any step, from the title to the credits.
STEPS = ["NONE", "TITLE_SCREEN", "CONTROLS_SCREEN", "BOB_WAIT_FOR_PLAYER_1", "BOB_TALK_TO_PLAYER_1",
         "BOB_WALK_TO_POINT_1", "BOB_TALK_TO_PLAYER_2", "BOB_WALK_TO_POINT_2", "BOB_WALK_TO_POINT_3",
         "JEFF_WAIT_FOR_PLAYER_1", "JEFF_TALK_TO_PLAYER_1", "FRED_TALK_TO_PLAYER_1",
         "JEFF_TALK_TO_PLAYER_2", "FRED_TALK_TO_PLAYER_2", "JEFF_TALK_TO_PLAYER_3",
         "FRED_TALK_TO_PLAYER_3", "JEFF_TALK_TO_PLAYER_4", "JEFF_FRED_WALK_TO_POINT_1",
         "JEFF_TALK_TO_PLAYER_5", "JEFF_WAIT_FOR_WEAPON", "JEFF_FRED_WALK_TO_POINT_2",
         "JEFF_FRED_WALK_TO_POINT_3", "JEFF_WALK_TO_POINT_4", "WAIT_FOR_CELLAR", "LEVEL_2",
         "GOLEM_ROAR", "GOLEM_BATTLE", "GOLEM_DEAD", "CREDITS_SCREEN_1", "CREDITS_DONE"]
# Offsets either side of the story's distances (4, 2, 1.25 and 2's half-talk), and on them.
NEAR = [0, 0.5, 1, 1.125, 1.25, 1.375, 1.875, 2, 2.125, 3.875, 4, 4.125, 6]


def grid(v):
    return max(-60.0, min(60.0, round(v * 8) / 8))


def scenario(rng):
    lines = []
    where = {}

    def place(word, name, x, y, z):
        x, y, z = grid(x), grid(y), grid(z)
        where[name] = (x, y, z)
        lines.append(f"{word} {name} {x:g} {y:g} {z:g}")

    def spot():
        return rng.uniform(-50, 50), rng.choice([0, 0, 0, 1, -2]), rng.uniform(-50, 50)

    def near(of):
        x, y, z = where.get(of) or spot()
        d = rng.choice(NEAR) * rng.choice([1, -1])
        if rng.random() < 0.5:
            return x + d, y + rng.choice([0, 0, 1, 2]), z
        return x, y + rng.choice([0, 0, 1]), z + d

    for p in POINTS:
        if rng.random() < 0.9:
            place("point", p, *spot())
    lines.append(f"step {rng.choice(['BOB_WAIT_FOR_PLAYER_1'] * len(STEPS) + STEPS)}")
    for a in ACTORS:
        if a == "PLAYER" or rng.random() < 0.85:
            place("here", a, *spot())
    golem = [0, 0, 0]
    for _ in range(rng.randint(20, 120)):
        r = rng.random()
        if r < 0.45:
            a = rng.choice(ACTORS)
            place("here", a, *near(rng.choice(POINTS + ACTORS)))
        elif r < 0.6:
            lines.append(f"{rng.choice(['speaking', 'silent', 'silent'])} {rng.choice(ACTORS[1:])}")
        elif r < 0.65:
            lines.append(f"voice {rng.choice([0, 0, 1])}")
        elif r < 0.68:
            lines.append(f"sword {rng.choice([0, 1])}")
        elif r < 0.72:
            golem[rng.randrange(3)] ^= 1
            lines.append("golem %d %d %d" % tuple(golem))
        elif r < 0.74:
            lines.append(f"gone {rng.choice(ACTORS[1:])}")
        elif r < 0.76:
            p = rng.choice(POINTS)
            lines.append(f"nopoint {p}")
            where.pop(p, None)
        elif r < 0.78:
            place("point", rng.choice(POINTS), *spot())
        lines.append("think")
    return "\n".join(lines) + "\n"


def main():
    out = sys.argv[1]
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 200
    seed = int(sys.argv[3]) if len(sys.argv) > 3 else 1
    os.makedirs(out, exist_ok=True)
    for i in range(count):
        with open(os.path.join(out, f"fuzz_{i:03d}.scenario"), "w") as f:
            f.write(scenario(random.Random(seed * 100003 + i)))


main()
