#!/usr/bin/env python3
"""Whether traces say the same, but for their numbers, each within NEAR of the other: the C++ counts in whole
thousandths, Godot in floats.

    near.py want_dir got_dir     every .trace, the same ones in both; exits 1 if any differs, or there are none
"""
import os
import re
import sys

NEAR = 0.02  # metres, or metres a second of a rock's 25
NUMBER = re.compile(r"-?\d+\.\d+")


def same(a, b):
    return NUMBER.sub("#", a) == NUMBER.sub("#", b) and all(
        abs(float(x) - float(y)) <= NEAR for x, y in zip(NUMBER.findall(a), NUMBER.findall(b)))


def main():
    want_dir, got_dir = sys.argv[1:3]
    fails = 0
    names, others = (sorted(n for n in os.listdir(d) if n.endswith(".trace")) for d in (want_dir, got_dir))
    if not names or names != others:
        print(f"FAIL: {len(names)} traces wanted, {len(others)} got")
        sys.exit(1)
    for name in names:
        want, got = (open(os.path.join(d, name)).read().split("\n") for d in (want_dir, got_dir))
        line = next((i for i, (a, b) in enumerate(zip(want, got)) if not same(a, b)), None)
        if line is None and len(want) == len(got):
            continue
        fails += 1
        if fails <= 5:
            print(f"FAIL: {name}, line {min(len(want), len(got)) if line is None else line + 1}")
            if line is not None:
                print(f"  want {want[line]}\n  got  {got[line]}")
    if fails:
        print(f"{fails} differ")
    sys.exit(1 if fails else 0)


if __name__ == "__main__":
    main()
