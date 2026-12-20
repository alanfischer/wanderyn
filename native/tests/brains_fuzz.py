#!/usr/bin/env python3
"""Random scenarios of the small shared brains (scripts/brains/), for ./run.sh: the GDScript
and C++ brains must do the same with them.

    brains_fuzz.py out_dir count seed

Steps are whole multiples of 7 ms and amounts whole thousandths. A cooldown or respawn worn down
to exactly nothing could still differ (a float sum of steps lands a hair either side of it), and
no sum of these steps comes to the brains' times (0.5 s, 1 s, 2 s, 30 s), which 7 ms doesn't
divide.
"""
import os
import random
import sys

STEPS = ["0.021", "0.035", "0.049", "0.105", "0.301"]


def main():
    out, count, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    rng = random.Random(seed)
    for n in range(count):
        kind = ["pickup", "weapon", "health"][n % 3]
        lines = [f"# random {kind} {n}", f"brain {kind}"]
        if kind == "health":
            lines.append(f"sense health {rng.choice(['1.0', '2.0', '40.0', '0.5'])}")
        for _ in range(rng.randint(10, 60)):
            if kind == "pickup":
                r = rng.random()
                if r < 0.1:
                    lines.append(f"sense {rng.choice(['alive', 'takes'])} {rng.choice(['0', '1', '1'])}")
                elif r < 0.15:
                    lines.append(f"sense respawn {rng.choice(['0.0', '0.0', '2.0', '30.0'])}")
                else:
                    lines.append(rng.choice(["touched", "touched", "dropped", "taken", "think " + rng.choice(STEPS)]))
            elif kind == "weapon":
                lines.append(rng.choice(["use", "use", "finished"]))
            else:
                lines.append(rng.choice([f"hurt {rng.choice(['1.0', '2.0', '0.25', '5.0'])}", "think " + rng.choice(STEPS)]))
        with open(os.path.join(out, f"brains{n:03d}.scenario"), "w") as f:
            f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
