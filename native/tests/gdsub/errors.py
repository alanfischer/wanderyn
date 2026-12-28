#!/usr/bin/env python3
"""gdsub.py on scripts outside its subset: each must fail, naming the line and what is wrong.
../run.sh runs it."""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
GDSUB = os.path.join(HERE, "..", "..", "tools", "gdsub.py")

HOST = '''extends RefCounted
func say(who: int, line: int) -> void:
	pass
func near(metres: float) -> bool:
	return false
'''

# (the script after its extends line, the line that is wrong, what the error must say)
CASES = [
    ("func run() -> void:\n\tvar v := Vector3.ONE\n", 3, "Vector3.ONE is not in the subset"),
    ("func run() -> void:\n\tvar v := Vector3(1, 0.0, 0.0)\n", 3, "three floats"),
    ("func run(v: Vector3) -> void:\n\tvar h := v.w\n", 3, "a Vector3's w is not in the subset"),
    ("func run(v: Vector3) -> void:\n\tv.y = 1.0\n", 3, ""),
    ("func run(v: Vector3) -> void:\n\tvar w := v * 2\n", 3, "write the int as a float"),
    ("func run(v: Vector3) -> void:\n\tvar w := v * v\n", 3, "no * for Vector3 and Vector3"),
    ("func run(v: Vector3) -> void:\n\tvar w := v.cross(v)\n", 3, "cross() is not in the subset"),
    ("func run(v: Vector3) -> void:\n\tvar d := v.distance_to(1.0)\n", 3, "takes a Vector3, not float"),
    ("func run(v: Vector3) -> void:\n\tif v == v:\n\t\tpass\n", 3, "can't compare Vector3"),
    ("func run() -> void:\n\tvar q := Basis.IDENTITY\n", 3, "Basis isn't declared"),
    ("func run(x) -> void:\n\tpass\n", 2, "give x a type"),
    ("func run() -> void:\n\tvar a := [1, 2]\n", 3, "'[' is not in the subset"),
    ("func run() -> void:\n\tawait say(1, 2)\n", 3, "'await' is not in the subset"),
    ("const A := 1.5\nconst B := A * A\n", 3, "a float * a float is not in the subset yet"),
    ("enum A { X, Y }\nenum B { Y, Z }\n", 3, "would be the same name in C++"),
    ("func run() -> void:\n\tshout(1)\n", 3, "shout() isn't a function of the script or its host"),
    ('func run() -> void:\n\tsay(1, "two")\n', 3, "strings are not in the subset"),
    ("signal hit\n", 2, "'signal' is not in the subset"),
    ("func run() -> void:\n\tsay(1, true)\n", 3, "say()'s line is int, not bool"),
    ("func run() -> void:\n\tif near(2):\n\t\tpass\n", 3, "near()'s metres is float, not int"),
    ("func run(x: int) -> void:\n\tmatch x:\n\t\tvar y:\n\t\t\tpass\n", 4, "binding patterns are not in the subset"),
    ("func run() -> void:\n\tvar d := {}\n", 3, "'{' is not in the subset"),
    ("func run() -> void:\n\tvar x: int = 1\n\tx = 1.5\n", 4, "x is int, not float"),
    ("func f() -> int:\n\treturn true\n", 3, "return a int, not a bool"),
    ("var hp := 10:\n\tset(v):\n\t\thp = v\n", 2, "setters and getters"),
    ("func run() -> void:\n\tif 1:\n\t\tpass\n", 3, "a condition must be a bool"),
    ("func run() -> void:\n\tfor x in [1, 2]:\n\t\tpass\n", 3, "for goes over a range() only"),
]


def main():
    failed = 0
    with tempfile.TemporaryDirectory() as d:
        with open(os.path.join(d, "host.gd"), "w") as f:
            f.write(HOST)
        for body, line, want in CASES:
            script = os.path.join(d, "script.gd")
            with open(script, "w") as f:
                f.write('extends "host.gd"\n' + body)
            r = subprocess.run([sys.executable, GDSUB, script, os.path.join(d, "out.h"), "--namespace", "t"],
                               capture_output=True, text=True)
            where = f"script.gd:{line}:"
            if r.returncode == 0 or want not in r.stderr or where not in r.stderr:
                failed += 1
                print(f"FAIL: {body!r}\n  wanted {where} ... {want}\n  got: {r.stderr.strip() or 'no error'}")
        with open(os.path.join(d, "plain.gd"), "w") as f:
            f.write("extends RefCounted\nfunc run() -> void:\n\tpass\n")
        r = subprocess.run([sys.executable, GDSUB, os.path.join(d, "plain.gd"), os.path.join(d, "out.h"),
                            "--namespace", "t"], capture_output=True, text=True)
        if r.returncode == 0 or "extend the host by its path" not in r.stderr:
            failed += 1
            print(f"FAIL: a script with no host\n  got: {r.stderr.strip() or 'no error'}")
    if failed:
        sys.exit(f"gdsub errors: {failed} of {len(CASES) + 1} wrong")
    print(f"gdsub errors: {len(CASES) + 1} scripts outside the subset, each refused where it steps out")


main()
