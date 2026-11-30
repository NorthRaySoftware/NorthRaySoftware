#!/usr/bin/env python3
# NorthRay Writing Studio: builds the typing sounds (apps/studio/web/sounds/) from open-licensed recordings (0.132).
#
#   python3 -I tools/build-sounds.py <folder with the downloaded packs>
#
# The folder holds, as downloaded from OpenGameArt (each pack's licence checked by hand; see
# apps/studio/licenses/typing-sounds.txt):
#   unicae_games_keyboard_soundpack_1_0.zip     Keyboard Soundpack #1, unicaegames, CC0          -> "soft"
#   eklee-KeyPresses-cc0-opengameart.zip         eklee and qubodup, CC BY 3.0 (the name says cc0;
#                                                 its licence file says CC BY 3.0, which is followed) -> "mechanical"
#   keyboard01_0.ogg, keyboard02_0.ogg           "Mechanical keyboard sound", looneybits, CC BY 3.0 -> "mechanical"
#   typewriter1.wav ... typewriter8.wav          "Typewriter sounds", Cassie-OrbitGames, CC0        -> "typewriter"
#
# Each recording is cut into single key presses (by where the sound starts), trimmed to the press, faded out, freed of
# its DC offset and low rumble, and levelled. The presses are then sorted by how they sound: the lowest and longest go
# to Space and Enter, the sharpest to Backspace, the rest are ordinary keys. Writes 16-bit mono WAV files at 44.1 kHz
# and sounds.json listing each set's files by kind.
import io, json, os, subprocess, sys, tempfile, wave, zipfile

import numpy as np

SRC = sys.argv[1]
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, "apps", "studio", "web", "sounds")
RATE = 44100


def read_wav_bytes(data):
    w = wave.open(io.BytesIO(data))
    n, ch, sw, r = w.getnframes(), w.getnchannels(), w.getsampwidth(), w.getframerate()
    raw = np.frombuffer(w.readframes(n), dtype={1: np.int8, 2: np.int16, 4: np.int32}[sw]).astype(np.float64)
    raw /= float(2 ** (8 * sw - 1))
    if ch > 1:
        raw = raw.reshape(-1, ch).mean(axis=1)
    if r != RATE:   # linear resampling is enough for these short clicks
        t = np.arange(0, len(raw) * RATE / r) * r / RATE
        raw = np.interp(t, np.arange(len(raw)), raw)
    return raw


def read_any(path):
    if path.endswith(".wav"):
        return read_wav_bytes(open(path, "rb").read())
    with tempfile.TemporaryDirectory() as d:
        out = os.path.join(d, "x.wav")
        subprocess.run(["ffmpeg", "-v", "error", "-y", "-i", path, "-ac", "1", "-ar", str(RATE), out], check=True)
        return read_wav_bytes(open(out, "rb").read())


def highpass(x, cut=70.0):
    # a gentle one-pole high-pass, twice: takes off DC and rumble
    a = np.exp(-2 * np.pi * cut / RATE)
    for _ in range(2):
        y = np.zeros_like(x)
        prev_x = prev_y = 0.0
        for i, v in enumerate(x):
            prev_y = a * (prev_y + v - prev_x)
            prev_x = v
            y[i] = prev_y
        x = y
    return x


def envelope(x, ms=3):
    w = max(1, int(RATE * ms / 1000))
    pad = np.pad(np.abs(x), (0, (-len(x)) % w))
    return pad.reshape(-1, w).max(axis=1), w


def presses(x, max_len=0.28, min_gap=0.07, thresh=0.3):
    """Where each press starts in a recording (onsets), and the clip for each."""
    env, w = envelope(x)
    peak = env.max() or 1.0
    out, last = [], -10 ** 9
    for i in range(1, len(env)):
        if env[i] > thresh * peak and env[i - 1] <= 0.6 * env[i] and (i - last) * w > min_gap * RATE:
            start = max(0, i * w - int(0.004 * RATE))
            out.append(start)
            last = i
    clips = []
    for k, s in enumerate(out):
        end = min(len(x), s + int(max_len * RATE))
        if k + 1 < len(out):
            end = min(end, out[k + 1] - int(0.004 * RATE))
        clips.append(x[s:end].copy())
    return clips


def finish(c, gate_db=-46):
    c = c - c.mean()
    peak = np.abs(c).max() or 1.0
    c = c / peak * 0.5  # levelled: every press peaks at -6 dB, the player sets the loudness
    # trim the tail where it has fallen into the noise, then fade
    env, w = envelope(c, 2)
    floor = 10 ** (gate_db / 20) * 0.5
    last = len(env) - 1
    while last > 0 and env[last] < floor:
        last -= 1
    c = c[: min(len(c), (last + 4) * w)]
    fade = min(len(c), int(0.012 * RATE))
    c[-fade:] *= np.linspace(1, 0, fade)
    attack = min(len(c), int(0.0008 * RATE))
    c[:attack] *= np.linspace(0, 1, attack)
    return c


def features(c):
    spec = np.abs(np.fft.rfft(c * np.hanning(len(c)), n=8192))
    f = np.fft.rfftfreq(8192, 1 / RATE)
    centroid = float((spec * f).sum() / (spec.sum() or 1))
    low = float(spec[f < 400].sum() / (spec.sum() or 1))
    env, w = envelope(c, 2)
    above = np.where(env > 0.1 * env.max())[0]
    length = float((above[-1] - above[0]) * w / RATE) if len(above) else 0.0
    return centroid, low, length


def assign(clips, n_space=3, n_enter=3, n_back=3):
    """Sorts a set's presses into kinds: deepest and longest for Space and Enter, sharpest for Backspace."""
    feats = [features(c) for c in clips]
    order_deep = sorted(range(len(clips)), key=lambda i: (feats[i][0] - 3000 * feats[i][1] - 4000 * feats[i][2]))
    space = order_deep[:n_space]
    enter = order_deep[n_space:n_space + n_enter]
    rest = [i for i in range(len(clips)) if i not in space and i not in enter]
    back = sorted(rest, key=lambda i: -feats[i][0])[:n_back]
    letters = [i for i in rest if i not in back]
    return {"letter": letters, "space": space, "enter": enter, "backspace": back}, feats


def write(set_name, clips, kinds, pitch):
    folder = os.path.join(OUT, set_name)
    os.makedirs(folder, exist_ok=True)
    for f in os.listdir(folder):
        if f.endswith(".wav"):
            os.remove(os.path.join(folder, f))
    manifest = {}
    for kind, idxs in kinds.items():
        names = []
        for n, i in enumerate(idxs, 1):
            c = clips[i]
            if pitch.get(kind, 1.0) != 1.0:   # a big key sits a little lower
                r = pitch[kind]
                t = np.arange(0, len(c) / r) * r
                c = np.interp(t, np.arange(len(c)), c)
            name = f"{kind}-{n:02d}.wav"
            pcm = (np.clip(c, -1, 1) * 32767).astype("<i2").tobytes()
            with wave.open(os.path.join(folder, name), "wb") as w:
                w.setnchannels(1)
                w.setsampwidth(2)
                w.setframerate(RATE)
                w.writeframes(pcm)
            names.append(f"sounds/{set_name}/{name}")
        manifest[kind] = names
    return manifest


def main():
    sets = {}
    # Soft keyboard: Keyboard Soundpack #1's single keys (one press each).
    z = zipfile.ZipFile(os.path.join(SRC, "unicae_games_keyboard_soundpack_1_0.zip"))
    soft = []
    for i in sorted(z.namelist()):
        if i.startswith("Single Keys/") and i.endswith(".wav"):
            x = highpass(read_wav_bytes(z.read(i)))
            p = presses(x, max_len=0.22)
            if p:
                soft.append(finish(p[0]))
    kinds, feats = assign(soft, 4, 4, 4)
    sets["soft"] = write("soft", soft, kinds, {"space": 0.93, "enter": 0.95})
    print("soft", {k: len(v) for k, v in kinds.items()})

    # Mechanical: eklee's old keyboard (each a press and its release), and looneybits' typing cut into presses.
    z = zipfile.ZipFile(os.path.join(SRC, "eklee-KeyPresses-cc0-opengameart.zip"))
    mech = []
    for i in sorted(z.namelist()):
        if "/wav44100/" in i and "KeyPressOld" in i and i.endswith(".wav"):
            x = highpass(read_wav_bytes(z.read(i)))
            p = presses(x, max_len=0.3, min_gap=0.15)
            if p:
                mech.append(finish(p[0]))
    for f in ("keyboard01_0.ogg", "keyboard02_0.ogg"):
        path = os.path.join(SRC, f)
        if os.path.exists(path):
            for c in presses(highpass(read_any(path)), max_len=0.2, min_gap=0.06, thresh=0.35):
                if len(c) > int(0.03 * RATE):
                    mech.append(finish(c))
    kinds, feats = assign(mech, 2, 2, 2)
    sets["mechanical"] = write("mechanical", mech, kinds, {"space": 0.92, "enter": 0.94})
    print("mechanical", {k: len(v) for k, v in kinds.items()})

    # Typewriter: the phone recordings, each strike on its own; their hiss is gated off by the trim.
    tw = []
    for n in range(1, 9):
        path = os.path.join(SRC, f"typewriter{n}.wav")
        if not os.path.exists(path):
            continue
        for c in presses(highpass(read_any(path), 90), max_len=0.22, min_gap=0.08, thresh=0.3):
            if len(c) > int(0.03 * RATE):
                tw.append(finish(c, gate_db=-30))
    kinds, feats = assign(tw, 2, 0, 2)
    kinds["enter"] = []   # Enter is the carriage return, made in code (no free recording was found)
    sets["typewriter"] = write("typewriter", tw, kinds, {"space": 0.9})
    print("typewriter", {k: len(v) for k, v in kinds.items()})

    with open(os.path.join(OUT, "sounds.json"), "w") as f:
        json.dump(sets, f, indent=1)


main()
