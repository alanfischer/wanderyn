#!/usr/bin/env python3
"""A recording for the GBA's resource pack (native/src/resources.h's sound): any file ffmpeg
reads, as signed 8-bit samples, one channel, at RATE a second (10512 by default: sound_gba.h's),
then silence. Eight bits leave little room between loud and soft, so the recording is first
compressed a little and brought up to just under full scale: its quiet passages keep more than
a few levels.

    sound.py IN -o OUT [--rate RATE]

Little-endian: the header (magic "SND1", the rate, the samples' count), the samples, then 2048
zero samples, so that the GBA's DMA, reading on a little past the end, plays nothing.
"""
import argparse
import re
import struct
import subprocess
import sys

MAGIC = 0x31444E53  # "SND1"
TAIL = 2048


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input")
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--rate", type=int, default=10512)
    args = ap.parse_args()
    squeeze = "acompressor=threshold=0.1:ratio=3:attack=20:release=300:makeup=2"
    try:
        # The loudest it is once compressed, then that brought to -1 dB.
        probe = subprocess.run(["ffmpeg", "-hide_banner", "-i", args.input, "-ac", "1", "-af", f"{squeeze},volumedetect",
                                "-f", "null", "-"], check=True, capture_output=True, text=True).stderr
        peak = float(re.search(r"max_volume: (-?[0-9.]+) dB", probe).group(1))
        samples = subprocess.run(
            ["ffmpeg", "-v", "error", "-i", args.input, "-ac", "1",
             "-af", f"{squeeze},volume={-1 - peak}dB,aresample={args.rate}:dither_method=triangular",
             "-f", "s8", "-acodec", "pcm_s8", "-"],
            check=True, capture_output=True).stdout
    except (OSError, subprocess.CalledProcessError, AttributeError) as e:
        sys.exit(f"{args.input}: ffmpeg failed: {e}")
    samples += bytes(-len(samples) % 4)  # the DMA reads words
    with open(args.output, "wb") as f:
        f.write(struct.pack("<III", MAGIC, args.rate, len(samples)))
        f.write(samples)
        f.write(bytes(TAIL))
    print(f"{args.output}: {len(samples) / args.rate:.1f} s, {len(samples) + TAIL + 12} bytes")


if __name__ == "__main__":
    main()
