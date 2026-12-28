#!/usr/bin/env python3
"""A resource pack (native/engine/resources.h describes it): the assets a build reads from a file
beside it, such as the calculator's Wanderyn.res next to its add-in.

    resources.py NAME=BLOB... [--big-endian] -o OUT

Each entry is named NAME (up to 15 characters) and holds BLOB as it is: write the blobs in the
pack's byte order. Its kind is the blob's own first word, its magic (sprites.py's "SPR2").
"""
import argparse
import struct
import sys

MAGIC = 0x57525331  # "WRS1"
VERSION = 1


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("entries", nargs="+", metavar="NAME=BLOB")
    ap.add_argument("--big-endian", action="store_true")
    ap.add_argument("-o", "--output", required=True)
    args = ap.parse_args()
    out = ">" if args.big_endian else "<"

    blobs = []
    for e in args.entries:
        name, _, path = e.partition("=")
        if not path or len(name.encode("latin1")) > 15:
            sys.exit(f"{e}: expected NAME=BLOB, NAME up to 15 characters")
        data = open(path, "rb").read()
        blobs.append((name, struct.unpack(out + "I", data[:4])[0], data))

    at = 12 + 28 * len(blobs)
    index, body = struct.pack(out + "III", MAGIC, VERSION, len(blobs)), b""
    for name, kind, data in blobs:
        pad = -(at + len(body)) % 4
        body += bytes(pad)
        index += struct.pack(out + "16sIII", name.encode("latin1"), kind, at + len(body), len(data))
        body += data
    open(args.output, "wb").write(index + body)
    print(f"{args.output}: {len(blobs)} entries, {len(index) + len(body)} bytes")


if __name__ == "__main__":
    main()
