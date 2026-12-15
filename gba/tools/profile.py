#!/usr/bin/env python3
"""Names a PC profile from mgba_bench --profile: the samples summed by function.

    profile.py ELF PROFILE.txt [top]

Each line of PROFILE.txt is "address samples". Functions come from the ELF's symbols
(arm-none-eabi-nm), demangled and with hop's template arguments shortened.
"""
import bisect
import re
import subprocess
import sys


def symbols(elf):
    out = subprocess.run(["arm-none-eabi-nm", "-C", "-n", "-S", elf], capture_output=True, text=True).stdout
    syms = []
    for line in out.splitlines():
        m = re.match(r"([0-9a-f]{8}) ([0-9a-f]{8}) [tTwW] (.*)", line)
        if m:
            syms.append((int(m.group(1), 16) & ~1, int(m.group(2), 16), m.group(3)))
    syms.sort()
    return syms


def short(name):
    name = name.replace("hop::fixed16", "f16")
    while True:  # drop nested template arguments, innermost first
        n = re.sub(r"<[^<>]*>", "", name)
        if n == name:
            break
        name = n
    return re.sub(r"\(.*\)", "()", name)


def main():
    elf, path = sys.argv[1], sys.argv[2]
    top = int(sys.argv[3]) if len(sys.argv) > 3 else 30
    syms = symbols(elf)
    starts = [s[0] for s in syms]
    by_fn = {}
    total = 0
    for line in open(path):
        addr, n = line.split()
        addr, n = int(addr, 16), int(n)
        total += n
        i = bisect.bisect_right(starts, addr) - 1
        name = "?"
        if i >= 0 and addr < syms[i][0] + max(syms[i][1], 2):
            name = short(syms[i][2])
        by_fn[name] = by_fn.get(name, 0) + n
    print(f"{total} samples")
    for name, n in sorted(by_fn.items(), key=lambda kv: -kv[1])[:top]:
        print(f"{100 * n / total:5.1f}%  {name}")


if __name__ == "__main__":
    main()
