#!/usr/bin/env python3
"""A PC profile from mgba_bench --profile, by inlined function and by source line.

    profile_lines.py ELF PROFILE.txt [top]

Needs the ELF built with -g. Each sample is charged to every function on its inline
stack (so a share counts the time spent inside a function, however it was inlined),
and to the innermost source line.
"""
import subprocess
import sys
import re


def short(name):
    name = name.replace("hop::fixed16", "f16").replace("(anonymous namespace)::", "")
    while True:
        n = re.sub(r"<[^<>]*>", "", name)
        if n == name:
            break
        name = n
    return re.sub(r"\(.*\)", "()", name)


def main():
    elf, path = sys.argv[1], sys.argv[2]
    top = int(sys.argv[3]) if len(sys.argv) > 3 else 40
    samples = []
    for line in open(path):
        a, n = line.split()
        samples.append((int(a, 16), int(n)))
    total = sum(n for _, n in samples)
    inp = "".join(f"0x{a:x}\n0x0\n" for a, _ in samples)  # 0x0 marks the end of each stack
    out = subprocess.run(["arm-none-eabi-addr2line", "-e", elf, "-i", "-f", "-C"], input=inp,
                         capture_output=True, text=True).stdout.splitlines()
    stacks, cur = [], []
    i = 0
    while i < len(out):
        fn, loc = out[i], out[i + 1]
        i += 2
        if fn == "??" and loc.startswith("??:") and cur is not None and stacks is not None:
            # the 0x0 marker resolves to ??; it ends the current address's stack
            stacks.append(cur)
            cur = []
            continue
        cur.append((short(fn), re.sub(r".*/", "", loc.split(" ")[0])))
    by_fn, by_line = {}, {}
    for (a, n), st in zip(samples, stacks):
        seen = set()
        for fn, _ in st:
            if fn not in seen:
                by_fn[fn] = by_fn.get(fn, 0) + n
                seen.add(fn)
        if st:
            key = st[0][1] + "  " + st[0][0]
            by_line[key] = by_line.get(key, 0) + n
    print(f"{total} samples\n-- inclusive, by function (inlined included)")
    for k, n in sorted(by_fn.items(), key=lambda kv: -kv[1])[:top]:
        print(f"{100 * n / total:5.1f}%  {k}")
    print("-- by source line")
    for k, n in sorted(by_line.items(), key=lambda kv: -kv[1])[:top]:
        print(f"{100 * n / total:5.1f}%  {k}")


if __name__ == "__main__":
    main()
