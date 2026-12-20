#!/usr/bin/env python3
"""Random darkling scenarios, for ./run.sh: what the darkling sees changes at random between
thinks, and the GDScript and C++ brains must do the same with it.

    darkling_fuzz.py out_dir count seed

Distances and times are whole thousandths, as the C++ brain holds them. The thinks' steps are
whole multiples of 7 ms: a roll timed to end on exactly its three seconds could still differ (a
float sum of steps may land a hair either side of 3), and no sum of these comes to 3 s.
"""
import os
import random
import sys


def main():
    out, count, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    rng = random.Random(seed)
    for n in range(count):
        lines = [f"# random darkling {n}", "start " + rng.choice(["sky", "ground"])]
        for _ in range(rng.randint(20, 120)):
            for _ in range(rng.randint(0, 3)):
                key = rng.choice(["target", "sees", "ground", "rolled", "over",
                                  "distance", "from_spawn", "height", "time"])
                if key in ("target", "sees", "ground", "rolled", "over"):
                    value = rng.choice(["0", "1", "1"])
                elif key in ("distance", "from_spawn"):
                    value = f"{rng.choice([rng.uniform(0, 8), 1.5, 1.75, 2.0, 5.5]):.3f}"
                elif key == "height":
                    value = f"{rng.choice([rng.uniform(-1, 11), 0.5]):.3f}"
                else:
                    value = f"{rng.choice([rng.uniform(0, 1), 0.5]):.3f}"
                lines.append(f"sense {key} {value}")
            lines.append("think " + rng.choice(["0.021", "0.035", "0.049", "0.105"]))
            if rng.random() < 0.1:
                lines.append("attacking")
        with open(os.path.join(out, f"darkling{n:03d}.scenario"), "w") as f:
            f.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    main()
