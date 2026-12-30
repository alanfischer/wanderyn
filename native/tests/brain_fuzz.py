#!/usr/bin/env python3
"""Random brain scenarios, for ./run.sh: what each brain senses and is told changes at random, and the GDScript
and C++ brains must do the same with it. A pickup's, a weapon's and a crossbow's bolt take turns.

    brain_fuzz.py out_dir count seed

Distances, amounts and times are whole thousandths, as the C++ brains hold them. Steps are
whole multiples of 7 ms. A time worn down to exactly its end could still differ (a float sum of
steps lands a hair either side of it), and no sum of these steps comes to the brains' times
(1 s, 2 s, 30 s), which 7 ms doesn't divide.
"""
import os
import random
import sys

STEPS = ["0.021", "0.035", "0.049", "0.105", "0.301"]


def pickup(rng):
    lines = []
    for _ in range(rng.randint(10, 60)):
        r = rng.random()
        if r < 0.1:
            lines.append(f"sense {rng.choice(['alive', 'takes'])} {rng.choice(['0', '1', '1'])}")
        elif r < 0.15:
            lines.append(f"sense respawn {rng.choice(['0.0', '0.0', '2.0', '30.0'])}")
        else:
            lines.append(rng.choice(["touched", "touched", "dropped", "taken", "think " + rng.choice(STEPS)]))
    return lines


def weapon(rng):
    return [rng.choice(["use", "use", "finished"]) for _ in range(rng.randint(10, 60))]


def crossbow(rng):
    # Places a quarter of a metre apart: none is within a millimetre of the splash's 0.8 m but not
    # in it, where the C++ (whole millimetres) and Godot (floats) could differ.
    def at(reach):
        return " ".join(f"{rng.randint(-reach, reach) * 0.25:.2f}" for _ in range(3))
    lines = []
    for _ in range(rng.randint(2, 6)):
        lines.append(f"fire {at(40)} {at(4)}")
        lines += ["think " + rng.choice(STEPS[-2:]) for _ in range(rng.choice([0, 3, 10, 60]))]
        if rng.random() < 0.8:
            lines.append("nobody")
            lines += [f"target {at(4)} {rng.choice('0111')} {rng.choice('0001')}" for _ in range(rng.randint(0, 6))]
        lines += [f"met {at(3)}"] * rng.choice([0, 1, 1, 2])
    return lines


BRAINS = [pickup, weapon, crossbow]


def main():
    out, count, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    rng = random.Random(seed)
    for n in range(count):
        make = BRAINS[n % len(BRAINS)]
        lines = [f"# random {make.__name__} {n}", f"brain {make.__name__}"] + make(rng)
        with open(os.path.join(out, f"random{n:03d}.scenario"), "w") as f:
            f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
