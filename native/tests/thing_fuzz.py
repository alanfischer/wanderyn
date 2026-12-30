#!/usr/bin/env python3
"""Random weapon and bolt scenarios, for ./run.sh: people come and go, hide and die at random, and the GDScript and C++
scripts must do the same about it.

    thing_fuzz.py out_dir count seed

No sum of the steps comes within a millisecond of the scripts' times (0.483, 0.725, 1 and 5 s), nor any distance so
near their reaches (1.6 and 0.8 m; 1.5 m exactly is the same to both) that the C++, which counts
in whole thousandths, and Godot's floats could differ. So places are a quarter of a metre apart, and a weapon's OFF
out of line with them.
"""
import os
import random
import sys

STEPS = [0.105, 0.301, 0.749]
OFF = 0.05
PEOPLE = ["Player", "Ann", "Ben", "Cat", "Dan"]


def someone(who, where):
    return f"someone {who} {'PLAYER' if who == 'Player' else 'DARKLING'} {where}"


def at(rng, reach):
    return " ".join(f"{rng.randint(-reach, reach) * 0.25:.2f}" for _ in range(3))


def weapon_at(rng):
    x, y, z = (rng.randint(-3, 3) * 0.25 for _ in range(3))
    return f"{x + OFF:.2f} {y:.2f} {z:.2f}"


def crowd(rng, lines):
    who = rng.choice(PEOPLE)
    r = rng.random()
    if r < 0.7:
        lines.append(someone(who, at(rng, 7)))
    else:
        lines.append(f"{rng.choice(['alive', 'open'])} {who} {rng.choice('001')}")


def start(rng):
    return [someone(who, at(rng, 5)) for who in PEOPLE]


def weapon(rng):
    lines = [f"weapon {rng.choice(['OAR', 'SWORD', 'CROSSBOW'])}", f"at {weapon_at(rng)}"] + start(rng)
    held = False
    for _ in range(rng.randint(20, 80)):
        r = rng.random()
        if r < 0.4:
            crowd(rng, lines)
        elif r < 0.5:
            lines.append("let_go 0 0 -1" if held else "take Player")
            held = not held
        elif r < 0.6:
            lines.append(f"at {weapon_at(rng)}")
        else:
            lines.append(rng.choice(["use", f"tick {rng.choice(STEPS)}"]))
    return lines


def bolt(rng):
    lines = ["bolt"] + start(rng)
    for _ in range(rng.randint(2, 8)):
        lines.append(f"fire {at(rng, 40)} {at(rng, 4)} Player")
        for _ in range(rng.randint(0, 9)):
            crowd(rng, lines)
            lines.append(f"tick {rng.choice(STEPS)}")
        lines.append(f"at {at(rng, 5)}")
        lines += [f"met {rng.choice(PEOPLE[1:] + ['nobody'])}"] * rng.choice([0, 1, 1, 2])
    return lines


def main():
    out, count, seed = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
    rng = random.Random(seed)
    for n in range(count):
        make = [weapon, bolt][n % 2]
        with open(os.path.join(out, f"random{n:03d}.scenario"), "w") as f:
            f.write("\n".join([f"# random {make.__name__} {n}"] + make(rng)) + "\n")


if __name__ == "__main__":
    main()
