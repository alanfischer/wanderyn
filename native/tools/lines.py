#!/usr/bin/env python3
"""scripts/story/lines.gd (the soldiers' lines and the golem's roar, the captions) to C++:
native/wanderyn/lines_gen.h, for the native builds, which have no GDScript. Its const string arrays
and string constants, as they are written there: one string to a line.

    lines.py scripts/story/lines.gd native/wanderyn/lines_gen.h [--check]

--check writes nothing and fails if the header is not what this would write."""
import re
import sys


def cxx(text):
    return '"' + text.replace("\\", "\\\\").replace('"', '\\"') + '"'


def main():
    args = [a for a in sys.argv[1:] if not a.startswith("--")]
    src, out = args
    gd = open(src, encoding="utf-8").read()
    arrays = {m.group(1): re.findall(r'^\s*"((?:[^"\\]|\\.)*)",\s*$', m.group(2), re.M)
              for m in re.finditer(r"^const (\w+): Array\[String\] = \[\n(.*?)^\]", gd, re.M | re.S)}
    consts = dict(re.findall(r'^const (\w+) := "((?:[^"\\]|\\.)*)"$', gd, re.M))
    for name in ("BOB", "JEFF", "FRED"):
        if name not in arrays:
            sys.exit(f"{src}: no {name}")
    h = ["// Made by native/tools/lines.py from scripts/story/lines.gd: edit that, not this.",
         "// What the soldiers' recorded lines say, and the golem's roar: the captions.",
         "#pragma once", "", '#include "story.h"', "", "namespace lines {", ""]
    for name, value in consts.items():
        h.append(f"constexpr const char * {name.lower()} = {cxx(value)};")
    h.append("")
    h.append("// Line n of who's (a soldier), from 1; \"\" for none.")
    h.append("inline const char * text(story::Actor who, int line) {")
    for name in ("BOB", "JEFF", "FRED"):
        h.append(f"\tstatic const char * const {name.lower()}[] = {{")
        h += [f"\t\t{cxx(t)}," for t in arrays[name]]
        h.append("\t};")
    h.append("\tconst char * const * t = who == story::BOB ? bob : who == story::JEFF ? jeff : fred;")
    h.append(f"\tconst int n = who == story::BOB ? {len(arrays['BOB'])} : who == story::JEFF ? "
             f"{len(arrays['JEFF'])} : {len(arrays['FRED'])};")
    h.append('\treturn line >= 1 && line <= n ? t[line - 1] : "";')
    h.append("}")
    h.append("")
    h.append("} // namespace lines")
    text = "\n".join(h) + "\n"
    if "--check" in sys.argv:
        try:
            same = open(out, encoding="utf-8").read() == text
        except OSError:
            same = False
        if not same:
            sys.exit(f"{out} is not what lines.py makes of {src}: run it again")
        return
    open(out, "w", encoding="utf-8").write(text)


if __name__ == "__main__":
    main()
