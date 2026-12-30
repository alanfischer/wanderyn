#!/usr/bin/env python3
"""Random creature scenarios, for ./run.sh: who is where, what the creature senses and what is done to it change
at random, and the GDScript and C++ must do the same with it. A darkling's, the golem's and a
soldier's take turns. What the
lines mean is in creature_trace.cpp.

    creature_fuzz.py out_dir count seed

Places are a quarter of a metre apart: no distance is then within a millimetre of one the scripts compare it with
but not equal to it, where the C++ (whole millimetres) and Godot (floats) could differ. Ticks are whole multiples of
7 ms, or of 11 ms for the golem: no sum of them comes to a time the scripts wait for, which a float sum could land a
hair either side of.
"""
import os
import random
import sys

DARKLING_TICKS = ["0.021", "0.035", "0.049", "0.105", "0.301"]
GOLEM_TICKS = ["0.022", "0.033", "0.055", "0.110", "0.297"]
PEOPLE = [("Player", "PLAYER"), ("Bob", "SOLDIER"), ("Jeff", "SOLDIER"), ("imp", "DARKLING"), ("giant", "GOLEM")]


def scenario(rng, creature):
    golem = creature == "golem"
    reach = 14 if golem else 7

    def place(up=1.0):
        far = rng.choice([1.0, 2.5, reach])
        return " ".join(f"{round(rng.uniform(-r, r) * 4) / 4:.2f}" for r in (far, up, far))
    lines = [f"creature {creature}", f"at {place()}"]
    people = [p for p in PEOPLE if rng.random() < 0.8]
    for name, kind in people:
        lines.append(f"someone {name} {kind} {place()}")
    lines.append("random " + " ".join(rng.choice(["-1.0", "-0.5", "0.25", "0.75", "1.0"]) for _ in range(5)))
    if creature == "darkling":
        lines.append(f"first {rng.choice(['nobody', 'Player', 'Bob'])}")
        lines.append("start " + rng.choice(["sky", "sky", "ground"]))
    elif golem:
        lines.append("start")
    names = [name for name, _ in people] or ["nobody"]
    for _ in range(rng.randint(20, 120)):
        if creature == "soldier" and rng.random() < 0.15:
            lines.append(rng.choice([f"walk_to {place()}", "talk", "sense speaking 1", "sense speaking 0"]))
        for _ in range(rng.randint(0, 3)):
            r = rng.random()
            if r < 0.25 and people:
                lines.append("someone %s %s %s" % (*rng.choice(people), place()))
            elif r < 0.30 and people:
                lines.append(f"alive {rng.choice(names)} {rng.choice('011')}")
            elif r < 0.38 and people:
                lines.append(f"attacking {rng.choice(names)} {rng.choice('01')}")
            elif r < 0.46 and people:
                lines.append("touching " + " ".join(rng.sample(names, rng.choice([0, 0, 1, min(2, len(names))]))))
            elif r < 0.56:
                lines.append(f"at {place(rng.choice([1.0, 10.0]))}")
            elif r < 0.60:
                lines.append(f"facing {rng.choice(['0 0 1', '1 0 0', '-0.6 0 0.8', '0.8 0 -0.6'])}")
            elif r < 0.70:
                lines.append(f"floor {rng.choice('01')}")
            elif r < 0.80:
                lines.append(f"sense time {rng.choice(['0.0', '0.25', '0.5', '0.75'])}")
            else:
                lines.append(f"sense {rng.choice(['wall', 'sees', 'over', 'over'])} {rng.choice('01')}")
        lines.append("tick " + rng.choice(GOLEM_TICKS if golem else DARKLING_TICKS))
        if rng.random() < 0.06:
            lines.append(f"hit {rng.choice(['0.125', '0.25', '0.5', '1.0', '5.0'])} {rng.choice(names + ['nobody'])}")
    return lines


def main():
    out, count, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    rng = random.Random(seed)
    for n in range(count):
        with open(os.path.join(out, f"creature{n:03d}.scenario"), "w") as f:
            f.write("\n".join([f"# random {n}"] + scenario(rng, ["darkling", "golem", "soldier"][n % 3])) + "\n")


if __name__ == "__main__":
    main()
