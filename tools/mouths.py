#!/usr/bin/env python3
"""How the soldiers' mouths move as they speak: lines up what each recording says with when it says
it, sound by sound, and writes the shapes a mouth makes for those sounds, for scripts/mouth.gd.

    pip install pocketsphinx numpy      (and ffmpeg)
    python3 tools/mouths.py             writes assets/voices/mouths.json
    python3 tools/mouths.py --check     only says what it heard, and when

The words are the captions' (scripts/story/lines.gd). A recording that strays from its caption, or is
too long a stretch for the aligner, is given in PHRASES instead: where each phrase starts, in seconds
(in the pause before it), and what is said.
"""
import itertools
import json
import re
import subprocess
import sys
from concurrent.futures import ProcessPoolExecutor
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parent.parent
VOICES = ROOT / "assets" / "voices"
RATE = 16000

PHRASES = {
    "bobLine2": [(0, "oh by the way my crossbow was broken on the way here"), (5.0, "so i'm not much good on the way back"),
                 (7.5, "you'd better be ready to use that oar"), (10.0, "let's make a run for it")],
    "jeffLine2": [(0, "we go for it that's what"), (2.2, "that portal has to be closed"),
                  (4.35, "before anything else"), (5.75, "gets through it")],
    "jeffLine3": [(0, "we don't have to"), (1.35, "there's a cellar on"), (2.25, "the north side"),
                  (3.4, "hopefully it's still open"), (5.1, "that"), (5.8, "is our only chance")],
    "jeffLine6": [(0, "fred"), (0.6, "hey fred"), (1.7, "oh"), (2.5, "man"), (3.02, "we lost"), (3.6, "another one"),
                  (4.5, "unbelievable")],
    "jeffLine7": [(0, "oh man"), (0.8, "not again")],
}

# What a mouth does for each sound (ARPAbet, as the aligner's dictionary has it):
# how far the jaw drops, 0 to 1; how the lips are drawn, from -1 pursed to 1 spread; and how firmly the
# shape has to be met: lips that must close do, whatever is said round them, and a tongue's sound (T, N)
# takes the shape of its neighbours.
SHAPES = {
    "AA": (1.00, 0.0, 0.8), "AE": (0.90, 0.5, 0.8), "AH": (0.60, 0.0, 0.6), "AO": (0.80, -0.5, 0.8), "EH": (0.62, 0.4, 0.7),
    "ER": (0.38, -0.4, 0.6), "IH": (0.38, 0.4, 0.6), "IY": (0.26, 0.9, 0.8), "UH": (0.40, -0.6, 0.7), "UW": (0.26, -1.0, 0.9),
    "HH": (0.45, 0.0, 0.1), "W": (0.14, -1.0, 0.9), "Y": (0.22, 0.6, 0.5), "R": (0.26, -0.5, 0.5), "L": (0.36, 0.1, 0.4),
    "M": (0.0, 0.0, 1.0), "B": (0.0, 0.0, 1.0), "P": (0.0, 0.0, 1.0), "F": (0.07, 0.2, 1.0), "V": (0.07, 0.2, 1.0),
    "TH": (0.20, 0.1, 0.6), "DH": (0.20, 0.1, 0.5), "S": (0.10, 0.4, 0.7), "Z": (0.10, 0.4, 0.7),
    "SH": (0.14, -0.6, 0.8), "ZH": (0.14, -0.6, 0.8), "CH": (0.14, -0.6, 0.8), "JH": (0.14, -0.6, 0.8),
    "T": (0.16, 0.1, 0.4), "D": (0.18, 0.1, 0.4), "N": (0.20, 0.1, 0.4), "K": (0.30, 0.1, 0.3), "G": (0.30, 0.1, 0.3), "NG": (0.30, 0.1, 0.3),
    "SIL": (0.0, 0.0, 0.5),
}
# These move as they are said: the shape they start in, and the one they end in.
GLIDES = {"AY": ("AA", "IH"), "AW": ("AA", "UW"), "OW": ("AO", "UW"), "EY": ("EH", "IY"), "OY": ("AO", "IY")}

FPS = 60
LEAD = 0.035  # lips are in place this long before the sound comes


def recording(name):
    out = subprocess.run(["ffmpeg", "-v", "error", "-i", str(VOICES / f"{name}.ogg"), "-ac", "1", "-ar", str(RATE), "-f", "s16le", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(out, "<i2")


def said():
    """Each recording's name and its phrases, [(start, words)]."""
    text = (ROOT / "scripts/story/lines.gd").read_text()
    for who in ("BOB", "JEFF", "FRED"):
        block = re.search(rf"const {who}: Array\[String\] = \[\n(.*?)\n\]", text, re.S)[1]
        for n, line in enumerate(re.findall(r'"(.*)"', block), 1):
            name = f"{who.lower()}Line{n}"
            yield name, PHRASES.get(name, [(0, " ".join(re.findall(r"[a-z']+", line.lower())))])


def align(sound, text):
    """[(word, [(phone, start, end)])], in seconds."""
    from pocketsphinx import Decoder
    words = text.split()
    quiet = np.random.default_rng(1)
    # No one setting lines up every phrase, so each has the first that places all its words and their sounds.
    for pad, silprob, cmn, beam in itertools.product((0, 0.15, 0.4, 0.8), (0.005, 1e-6, 1e-12), ("batch", "live"), (1e-60, 1e-100)):
        room = quiet.normal(0, 3, int(RATE * pad)).astype("<i2")
        raw = np.concatenate([room, sound, room]).tobytes()
        d = Decoder(samprate=RATE, loglevel="FATAL", lm=None, cmn=cmn, beam=beam, wbeam=beam, pbeam=beam, silprob=silprob, maxhmmpf=-1)
        for w in words:
            assert d.lookup_word(w), f"no pronunciation for {w}"
        try:
            d.set_align_text(text)
            for again in range(2):
                d.start_utt()
                d.process_raw(raw, full_utt=True)
                d.end_utt()
                if again:
                    break
                if not d.hyp() or [re.sub(r"\(\d+\)", "", s.word) for s in d.seg() if s.word[0] != "<"] != words:
                    raise RuntimeError
                d.set_alignment()
        except RuntimeError:
            continue
        lined = [(w.name, [(p.name, p.start / 100 - pad, (p.start + p.duration) / 100 - pad) for p in w]) for w in d.get_alignment()]
        if all(-0.05 < p[1] < len(sound) / RATE - 0.02 for w, phones in lined if w[0] != "<" for p in phones):
            return lined  # and none of it said in the quiet put round it
    raise RuntimeError(f"could not line up: {text}")


def heard(item):
    name, phrases = item
    sound = recording(name)
    ends = [int(at * RATE) for at, _ in phrases[1:]] + [len(sound)]
    words = []
    for (at, text), end in zip(phrases, ends):
        try:
            lined = align(sound[int(at * RATE):end], text)
        except RuntimeError as failed:
            print(name, failed)
            continue
        for word, phones in lined:
            words.append((word, [(p, max(a, 0) + at, max(b, 0) + at) for p, a, b in phones]))
    return name, len(sound) / RATE, loudness(sound), words


def loudness(sound):
    """How loud it is, FPS times a second, 0 to 1 against its own loudest."""
    step = RATE / FPS
    x = sound.astype(float)
    level = np.array([np.sqrt(np.mean(x[max(0, int((i - 0.5) * step)):int((i + 1.5) * step)] ** 2)) for i in range(int(len(x) / step))])
    return np.clip(level / np.percentile(level, 95), 0, 1)


def mouth(length, loud, words):
    """(jaw, lips), FPS times a second."""
    spans = []
    for _, phones in words:
        for p, a, b in phones:
            p = re.sub(r"\d", "", p)
            p = p if p in SHAPES or p in GLIDES else "SIL"
            if p in GLIDES:
                m = a + (b - a) * 0.55
                spans += [(GLIDES[p][0], a, m), (GLIDES[p][1], m, b)]
            elif b > a:
                spans.append((p, a, b))
    t = np.arange(int(length * FPS) + 1) / FPS + LEAD
    pull, jaw, lips = np.zeros(len(t)) + 1e-6, np.zeros(len(t)), np.zeros(len(t))
    for p, a, b in spans:
        drop, draw, firm = SHAPES[p]
        # Each sound pulls at the mouth from a little before it to a little after, most in its middle.
        near = np.exp(-0.5 * (np.maximum(np.abs(t - (a + b) / 2) - (b - a) / 4, 0) / max(0.028, (b - a) / 4)) ** 2)
        w = near * (0.1 + firm) ** 2
        if p != "SIL":  # what is said louder is said with the mouth wider
            i, j = int(a * FPS), max(int(b * FPS), int(a * FPS) + 1)
            drop *= 0.7 + 0.45 * float(np.max(loud[i:j], initial=0.0))
        pull, jaw, lips = pull + w, jaw + w * drop, lips + w * draw
    jaw, lips = jaw / pull, lips / pull
    # Lips that must meet do, for a frame at least.
    for p, a, b in spans:
        if p in "MBP" or p in "FV":
            shut = SHAPES[p][0]
            away = np.maximum(np.abs(t - (a + b) / 2) - max((b - a) / 2 - 0.02, 0.012), 0)
            jaw = np.minimum(jaw, shut + away / 0.05)
    return np.clip(jaw, 0, 1), np.clip(lips, -1, 1)


def main():
    lines = {}
    with ProcessPoolExecutor(6) as pool:
        for name, length, loud, words in pool.map(heard, said()):
            print(name, " ".join(f"{w}@{p[0][1]:.2f}" for w, p in words if w[0] != "<"))
            jaw, lips = mouth(length, loud, words)
            lines[name] = {"jaw": [round(float(v) * 100) for v in jaw], "lips": [round(float(v) * 100) for v in lips]}
    if "--check" not in sys.argv:
        rows = ",\n".join(f'"{n}": {json.dumps(v, separators=(",", ":"))}' for n, v in lines.items())
        (VOICES / "mouths.json").write_text(f'{{"fps": {FPS},\n"lines": {{\n{rows}\n}}}}\n')


if __name__ == "__main__":
    main()
