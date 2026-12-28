#!/usr/bin/env python3
"""A recording for the GBA's resource pack (extern/lite-godot/src/resources.h's sound): any file ffmpeg
reads, as signed 8-bit samples, one channel, at RATE a second (10512 by default: sound_gba.h's),
then silence. The GBA plays them at its full volume, on a tiny speaker, so what is loud is up to
the samples: the bass the speaker can't play goes, soft and loud are brought together, and the
whole is turned up into a limiter till what isn't silence is LOUDNESS on average.

    sound.py IN -o OUT [--rate RATE] [--loudness DB]

Little-endian: the header (magic "SND1", the rate, the samples' count), the samples, then 2048
zero samples, so that the GBA's DMA, reading on a little past the end, plays nothing.
"""
import argparse
import struct
import subprocess
import sys

import numpy as np

MAGIC = 0x31444E53  # "SND1"
TAIL = 2048


def loudness(x, rate):
    """The mean level in dB (0: full scale) of the 50 ms blocks within 20 dB of the loudest."""
    n = rate // 20
    x = np.pad(x, (0, -len(x) % n)).reshape(-1, n)
    power = (x ** 2).mean(axis=1)
    if not power.max():
        sys.exit("silent")
    return 10 * np.log10(power[power >= power.max() / 100].mean())


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("input")
    ap.add_argument("-o", "--output", required=True)
    ap.add_argument("--rate", type=int, default=10512)
    ap.add_argument("--loudness", type=float, default=-9)
    args = ap.parse_args()

    def ffmpeg(source, filters, data=None):  # its output, as floats' bytes
        return subprocess.run(["ffmpeg", "-v", "error", *source, "-ac", "1", "-af", filters, "-f", "f32le", "-"],
                              check=True, capture_output=True, **({"input": data} if data else {"stdin": subprocess.DEVNULL})).stdout

    def turned_up(gain):
        return ffmpeg(["-f", "f32le", "-ar", str(args.rate), "-ac", "1", "-i", "-"],
                      f"volume={gain}dB,alimiter=limit=0.95:attack=2:release=50:level=false", even)

    try:
        even = x = ffmpeg(["-i", args.input], "highpass=f=200,acompressor=threshold=0.06:ratio=4:attack=5:release=150,"
                                              f"aresample={args.rate}")
        gain = 0
        for _ in range(5):  # the limiter takes some of each gain back
            gain += min(12 if gain else 40, args.loudness - loudness(np.frombuffer(x, np.float32), args.rate))
            x = turned_up(gain)
        x = np.frombuffer(x, np.float32)
    except (OSError, subprocess.CalledProcessError) as e:
        sys.exit(f"{args.input}: ffmpeg failed: {e}")
    # Triangular dither, the same each time, so that a rebuild is the same bytes.
    rng = np.random.default_rng(0)
    x = x * 127 + rng.random(len(x)) - rng.random(len(x))
    samples = np.clip(np.round(x), -127, 127).astype(np.int8).tobytes()
    samples += bytes(-len(samples) % 4)  # the DMA reads words
    with open(args.output, "wb") as f:
        f.write(struct.pack("<III", MAGIC, args.rate, len(samples)))
        f.write(samples)
        f.write(bytes(TAIL))
    print(f"{args.output}: {len(samples) / args.rate:.1f} s, {len(samples) + TAIL + 12} bytes, "
          f"{loudness(np.frombuffer(samples, np.int8) / 128, args.rate):.1f} dB")


if __name__ == "__main__":
    main()
