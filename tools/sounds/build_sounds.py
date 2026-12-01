#!/usr/bin/env python3
"""Builds assets/sounds/*.ogg from free recordings, and assets/sounds/CREDITS.md.

Every recording comes from OpenGameArt under CC0 or CC-BY (no NC, ND or SA),
so it can be bundled in the repo and shipped in releases; CREDITS.md gives the
attribution CC-BY asks for. The table below says where each file came from and
what was done to it, so anyone can rebuild them or swap a source out.

    pip install numpy py7zr
    python3 tools/sounds/build_sounds.py [--cache DIR]

Needs ffmpeg (with libvorbis) on the PATH. Downloads go to the cache (default
build/sound-sources) so a rebuild doesn't fetch them again.

What it makes, all at the engine's 22 050 Hz:
  bed_<biome>.ogg  a biome's ambience: one to three recordings layered, a
                   45 s stereo loop that crossfades its own end into its start,
                   every bed the same loudness (-24 LUFS)
  crowd_*.ogg      the summit fans: a chatter loop, a cheering loop, a roar
  gull_*.ogg       gulls to call now and then on the coast
  ui_*, effort_*, stage_done, obstacle   one-shot game cues, peak -3 dBFS
"""
import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import urllib.parse
import urllib.request
import zipfile

import numpy as np

RATE = 22050
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
OUT = os.path.join(ROOT, "assets", "sounds")
OGA = "https://opengameart.org/sites/default/files/"

# Where the recordings come from. `file` is a download; `member` a file inside it.
PACKS = {
    "jc": dict(
        title="Nature Ambient Pack Vol 1", author="JC Sounds", licence="CC-BY 4.0",
        page="https://opengameart.org/content/jc-sounds-nature-ambient-pack-vol-1",
        file=OGA + "nature_ambient_pack_vol_1_-_mp3.7z"),
    "park": dict(
        title="Park ambiences", author="Thimras", licence="CC0",
        page="https://opengameart.org/content/park-ambiences", file=None),
    "crickets": dict(
        title="Crickets Ambient Noise - loopable", author="Wolfgang_", licence="CC0",
        page="https://opengameart.org/content/crickets-ambient-noise-loopable", file=OGA + "crickets_1.mp3"),
    "cicadas": dict(
        title="cicada sounds", author="syncopika", licence="CC0",
        page="https://opengameart.org/content/cicada-sounds", file=OGA + "082526-cicadasounds2_0.ogg"),
    "birds": dict(
        title="Ambient Bird Sounds", author="isaiah658", licence="CC0",
        page="https://opengameart.org/content/ambient-bird-sounds", file=OGA + "birds-isaiah658_0.ogg"),
    "morning": dict(
        title="AMB Morning Sounds (Perfect Loop)", author="Kresiek The Furry", licence="CC0",
        page="https://opengameart.org/content/amb-morning-sounds-perfect-loop", file=OGA + "amb_morning_0.ogg"),
    "vistula": dict(
        title="Sea and river wave sounds", author="RandomMind", licence="CC0",
        page="https://opengameart.org/content/sea-and-river-wave-sounds", file=OGA + "VistulaShort_0.mp3"),
    "traffic": dict(
        title="High traffic road sounds", author="IgnasD", licence="CC0",
        page="https://opengameart.org/content/high-traffic-road-sounds", file=OGA + "gatve%20Varniu_2.ogg"),
    "crowd": dict(
        title="Free Crowd Cheering Sounds", author="Gregor Quendel", licence="CC-BY 4.0",
        page="https://opengameart.org/content/free-crowd-cheering-sounds",
        file=OGA + "gregor_quendel_-_free_crowd_cheering_sounds_-_mp3.zip"),
    "gulls": dict(
        title="Solo Seagull Sound Effects", author="Rango Mango", licence="CC0",
        page="https://opengameart.org/content/solo-seagull-sound-effects", file=None),
    "kenney": dict(
        title="51 UI sound effects (buttons, switches and clicks)", author="Kenney (www.kenney.nl)", licence="CC0",
        page="https://opengameart.org/content/51-ui-sound-effects-buttons-switches-and-clicks",
        file=OGA + "UI_SFX_Set.zip"),
    "robinlamb": dict(
        title="UI Sound Effects (Button Clicks, User Feedback, Notifications)", author="Robin Lamb", licence="CC0",
        page="https://opengameart.org/content/ui-sound-effects-button-clicks-user-feedback-notifications",
        file=OGA + "ui_wav.zip"),
    "thwack": dict(
        title="Thwack Sounds", author="Jordan Irwin (AntumDeluge)", licence="CC0",
        page="https://opengameart.org/content/thwack-sounds", file=OGA + "thwack-1.0.zip"),
}
LICENCE_URLS = {
    "CC0": "https://creativecommons.org/publicdomain/zero/1.0/",
    "CC-BY 4.0": "https://creativecommons.org/licenses/by/4.0/",
}


def jc(name):
    return ("jc", "Nature Ambient Pack Vol 1 - mp3/" + name)


def park(name):
    return ("park", OGA + name)


def gull(name):
    return ("gulls", OGA + urllib.parse.quote(name))


def crowd(n):
    return ("crowd", "Gregor Quendel - Free Crowd Cheering Sounds - MP3/Gregor Quendel - Crowd Cheering Sounds - " + n + ".mp3")


# A layer: (source, start s, gain dB, high-pass Hz). Layers are each set to
# the same loudness first, so the gains are relative to the first layer.
BEDS = {
    "alpine": ([(jc("Water Enviroments/AMB_Nature Pack Vol 1_Water Enviroments_Mountain Stream.mp3"), 0, 0, 0),
                (jc("Forest Enviroments/AMB_Nature Pack Vol 1_Forest Enviroments_Forest Clearing.mp3"), 10, -7, 1200)],
               "a mountain stream, birds in the meadow"),
    "autumn": ([(jc("Forest Enviroments/AMB_Nature Pack Vol 1_Forest Enviroments_Autumn Forest.mp3"), 0, 0, 0),
                (jc("Forest Enviroments/AMB_Nature Pack Vol 1_Forest Enviroments_Forest Day.mp3"), 5, -6, 1200)],
               "wind in the autumn leaves, woodland birds"),
    "canyon": ([(jc("Weather/AMB_Nature Pack Vol 1_Weather_Mountain Peak.mp3"), 0, 0, 0),
                (("crickets", None), 0, -9, 2000)],
               "wind over high rock, crickets"),
    "winter": ([(jc("Weather/AMB_Nature Pack Vol 1_Weather_Winter Wind.mp3"), 0, 0, 0)],
               "a cold winter wind"),
    "coast": ([(jc("Water Enviroments/AMB_Nature Pack Vol 1_Water Enviroments_Ocean Waves.mp3"), 0, 0, 0)],
              "waves on the shore (gulls are added in the game)"),
    "tuscany": ([(jc("Weather/AMB_Nature Pack Vol 1_Weather_Summer Evening.mp3"), 0, 0, 0),
                 (("cicadas", None), 0, -4, 2500)],
                "a warm summer evening, cicadas"),
    "moor": ([(park("park_ambience_wind.wav"), 20, 0, 120),
              (park("park_ambience_birds.wav"), 60, -8, 1000)],
             "open wind, distant birds"),
    "dunes": ([(jc("Weather/AMB_Nature Pack Vol 1_Weather_Desert Wind.mp3"), 0, 0, 0)],
              "a hot gusting desert wind"),
    "volcano": ([(("vistula", None), 30, 0, 0),
                 (jc("Forest Enviroments/AMB_Nature Pack Vol 1_Forest Enviroments_Rainforest Canopy.mp3"), 20, -10, 1500)],
                "surf on the shore, tropical birds inland"),
    "rainforest": ([(jc("Forest Enviroments/AMB_Nature Pack Vol 1_Forest Enviroments_Rainforest Canopy.mp3"), 0, 0, 0)],
                   "the rainforest canopy"),
    "savanna": ([(park("park_ambience_wind.wav"), 120, 0, 120),
                 (("crickets", None), 0, -6, 2000),
                 (("birds", None), 0, -8, 1000)],
                "warm wind in dry grass, insects, birds"),
    "fjord": ([(jc("Water Enviroments/AMB_Nature Pack Vol 1_Water Enviroments_Peaceful Lake .mp3"), 0, 0, 0),
               (jc("Water Enviroments/AMB_Nature Pack Vol 1_Water Enviroments_Waterfall.mp3"), 0, -12, 0)],
              "water lapping at a still lake, a far waterfall"),
    "provence": ([(("cicadas", None), 0, 0, 2500),
                  (("morning", None), 0, -8, 600)],
                 "loud cicadas in the heat, birds"),
    "sakura": ([(park("park_ambience_river.wav"), 30, 0, 0),
                (jc("Forest Enviroments/AMB_Nature Pack Vol 1_Forest Enviroments_Forest Clearing.mp3"), 30, -6, 1200)],
               "a river through the valley, birds in the blossom"),
    "neon": ([(("traffic", None), 0, 0, 0)],
             "city traffic"),
}
BED_SECS, FADE_SECS, BED_LUFS = 45.0, 3.0, -24.0

# Loops for the crowd, and one-shots: (source, start, length, fade out, notes).
LOOPS = {
    "crowd_chatter": ((crowd("10 - Ambience"), 0, 30), "the crowd at the summit, talking"),
    "crowd_cheer": ((crowd("07 - Soft cheering and chatter"), 0, 30), "the crowd cheering"),
}
SHOTS = {
    "cheer": ((crowd("03 - Strong cheering - I"), 0.0, 9.0, 4.0), "a roar as the rider reaches the summit"),
    "gull_1": ((gull("Seagull Ambient 1.wav"), 0, 0, 0), "a gull"),
    "gull_2": ((gull("Seagull Ambient 3.wav"), 0, 0, 0), "a gull"),
    "gull_3": ((gull("Seagull Ambient 5.wav"), 0, 0, 0), "a gull"),
    "ui_move": ((("kenney", "rollover2.wav"), 0, 0, 0), "menu cursor move"),
    "ui_toggle": ((("kenney", "click2.wav"), 0, 0, 0), "a value changed"),
    "ui_select": ((("kenney", "click3.wav"), 0, 0, 0), "select"),
    "ui_back": ((("kenney", "switch30.wav"), 0, 0, 0), "back"),
    "effort_start": ((("robinlamb", "ui_wav/Ding.wav"), 0, 0, 0), "an effort starts"),
    "effort_end": ((("robinlamb", "ui_wav/ding_deep.wav"), 0, 0, 0), "an effort ends: recover"),
    "stage_done": ((("robinlamb", "ui_wav/chimes.wav"), 0, 0, 0), "on to the next stage"),
}
# Both wheels over a root or a log: two knocks 0.16 s apart, the back one softer.
OBSTACLE = [(("thwack", "PCM/thwack-02.wav"), 0.0, 0), (("thwack", "PCM/thwack-03.wav"), 0.16, -3)]


def run(cmd, **kw):
    return subprocess.run(cmd, check=True, capture_output=True, **kw)


class Sources:
    def __init__(self, cache):
        self.cache = cache
        os.makedirs(cache, exist_ok=True)

    def fetch(self, url):
        path = os.path.join(self.cache, urllib.parse.unquote(url.rsplit("/", 1)[1]))
        if not os.path.exists(path):
            print("  downloading", url)
            req = urllib.request.Request(url, headers={"User-Agent": "cycle-trainer sound build"})
            with urllib.request.urlopen(req, timeout=120) as r, open(path + ".part", "wb") as f:
                shutil.copyfileobj(r, f)
            os.replace(path + ".part", path)
        return path

    def path(self, src):
        pack, member = src
        info = PACKS[pack]
        if info["file"] is None:  # a page of single files: member is the URL
            return self.fetch(member)
        got = self.fetch(info["file"])
        if member is None:
            return got
        out = os.path.join(self.cache, pack, member)
        if not os.path.exists(out):
            os.makedirs(os.path.join(self.cache, pack), exist_ok=True)
            if got.endswith(".zip"):
                with zipfile.ZipFile(got) as z:
                    z.extract(member, os.path.join(self.cache, pack))
            else:
                import py7zr
                with py7zr.SevenZipFile(got) as z:
                    z.extract(path=os.path.join(self.cache, pack), targets=[member])
        return out

    def load(self, src, start=0.0, secs=None):
        """Stereo float32 at RATE, shape (n, 2). A mono recording is made
        stereo from itself 7 s apart, so the two sides aren't the same."""
        p = self.path(src)
        cmd = ["ffmpeg", "-nostdin", "-v", "error", "-i", p, "-af", "aresample=resampler=soxr", "-ar", str(RATE), "-f", "f32le", "-"]
        info = json.loads(run(["ffprobe", "-v", "error", "-show_entries", "stream=channels", "-of", "json", p]).stdout)
        ch = info["streams"][0]["channels"]
        raw = np.frombuffer(run(cmd).stdout, dtype=np.float32).reshape(-1, ch)
        if ch == 1:
            m = raw[:, 0]
            off = min(7 * RATE, len(m) // 3)
            x = np.stack([m, np.roll(m, -off)], axis=1)
        else:
            x = raw[:, :2]
        a = int(start * RATE)
        x = x[a:] if secs is None else x[a:a + int(secs * RATE)]
        return np.ascontiguousarray(x, dtype=np.float32)


def highpass_fft(x, hz):
    """A brick-ish high-pass in the frequency domain with a soft shoulder."""
    if hz <= 0:
        return x
    X = np.fft.rfft(x, axis=0)
    f = np.fft.rfftfreq(len(x), 1 / RATE)
    g = np.clip((f - hz * 0.5) / (hz * 0.5), 0, 1) ** 2
    return np.fft.irfft(X * g[:, None], n=len(x), axis=0).astype(np.float32)


def loudness(x):
    """Integrated loudness (LUFS) by ffmpeg's EBU R128 meter."""
    with tempfile.NamedTemporaryFile(suffix=".f32") as t:
        t.write(np.ascontiguousarray(x, dtype=np.float32).tobytes())
        t.flush()
        r = subprocess.run(["ffmpeg", "-nostdin", "-hide_banner", "-nostats", "-f", "f32le", "-ar", str(RATE), "-ac", "2",
                            "-i", t.name, "-af", "ebur128", "-f", "null", "-"], capture_output=True, text=True)
    lines = [l for l in r.stderr.splitlines() if l.strip().startswith("I:")]
    return float(lines[-1].split()[1])


def gain_to(x, lufs):
    return x * np.float32(10 ** ((lufs - loudness(x)) / 20))


def tile(x, n):
    """`x` repeated to n frames, each join crossfaded over a second."""
    if len(x) >= n:
        return x[:n]
    f = min(RATE, len(x) // 4)
    loop = seamless(x, len(x) - f, f / RATE)
    reps = int(np.ceil(n / len(loop)))
    return np.tile(loop, (reps, 1))[:n]


def seamless(x, n, fade):
    """n frames of x that loop: the `fade` seconds after them are crossfaded
    (equal power) over the start, so the end runs on into the start."""
    f = int(fade * RATE)
    assert len(x) >= n + f, "recording too short for the loop"
    out = x[:n].copy()
    t = (np.arange(f, dtype=np.float32) + 0.5) / f
    fin, fout = np.sin(t * np.pi / 2)[:, None], np.cos(t * np.pi / 2)[:, None]
    out[:f] = x[:f] * fin + x[n:n + f] * fout
    return out


def limit(x, ceiling=0.89):
    """Keep peaks under the ceiling with a soft knee, rather than clipping."""
    p = float(np.abs(x).max())
    if p <= ceiling:
        return x
    k = 0.7 * ceiling
    s = np.sign(x)
    a = np.abs(x)
    over = a > k
    a[over] = k + (ceiling - k) * np.tanh((a[over] - k) / (ceiling - k))
    return s * a


def write_ogg(name, x, quality):
    path = os.path.join(OUT, name + ".ogg")
    with tempfile.NamedTemporaryFile(suffix=".f32") as t:
        t.write(np.ascontiguousarray(x, dtype=np.float32).tobytes())
        t.flush()
        run(["ffmpeg", "-nostdin", "-v", "error", "-y", "-f", "f32le", "-ar", str(RATE), "-ac", "2", "-i", t.name,
             "-c:a", "libvorbis", "-q:a", str(quality), "-map_metadata", "-1", path])
    return path


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cache", default=os.path.join(ROOT, "build", "sound-sources"))
    ap.add_argument("--only", help="build just this one (e.g. bed_alpine)")
    args = ap.parse_args()
    src = Sources(args.cache)
    os.makedirs(OUT, exist_ok=True)
    made = []  # (file, what, [(pack, member)], changes)

    def want(name):
        return not args.only or args.only == name

    n = int(BED_SECS * RATE)
    for biome, (layers, what) in BEDS.items():
        name = "bed_" + biome
        if not want(name):
            continue
        print(name)
        mix = np.zeros((n + int(FADE_SECS * RATE), 2), dtype=np.float32)
        used = []
        for i, (s, start, db, hp) in enumerate(layers):
            x = src.load(s, start)
            x = tile(x, len(mix))
            x = highpass_fft(x, hp)
            x = gain_to(x, -24.0) * np.float32(10 ** (db / 20))
            mix += x
            used.append(s)
        bed = seamless(mix, n, FADE_SECS)
        bed = limit(gain_to(bed, BED_LUFS))
        write_ogg(name, bed, 2)
        made.append((name + ".ogg", what, used, "layered, looped (45 s, 3 s crossfade), -24 LUFS, 22.05 kHz"))

    for name, ((s, start, secs), what) in LOOPS.items():
        if not want(name):
            continue
        print(name)
        x = src.load(s, start)
        x = seamless(x, int(secs * RATE), 2.0)
        x = limit(gain_to(x, BED_LUFS))
        write_ogg(name, x, 2)
        made.append((name + ".ogg", what, [s], "looped (2 s crossfade), -24 LUFS, 22.05 kHz"))

    for name, ((s, start, secs, fade), what) in SHOTS.items():
        if not want(name):
            continue
        print(name)
        x = src.load(s, start, secs or None)
        # Trim silence off the ends.
        a = np.abs(x).max(axis=1)
        on = np.where(a > 0.01 * a.max())[0]
        x = x[max(0, on[0] - 32):on[-1] + int(0.05 * RATE)].copy()
        if fade:
            f = int(fade * RATE)
            x[-f:] *= np.linspace(1, 0, f, dtype=np.float32)[:, None] ** 2
        x = x * np.float32(0.707 / np.abs(x).max())
        write_ogg(name, x, 3)
        made.append((name + ".ogg", what, [s], "trimmed, peak -3 dBFS, 22.05 kHz" + (", faded out" if fade else "")))

    if want("obstacle"):
        print("obstacle")
        parts = [(src.load(s), t, db) for s, t, db in OBSTACLE]
        length = max(int(t * RATE) + len(x) for x, t, _ in parts)
        x = np.zeros((length, 2), dtype=np.float32)
        for p, t, db in parts:
            p = p / np.abs(p).max() * np.float32(10 ** (db / 20))
            x[int(t * RATE):int(t * RATE) + len(p)] += p
        x = x * np.float32(0.707 / np.abs(x).max())
        write_ogg("obstacle", x, 3)
        made.append(("obstacle.ogg", "both wheels knocking over a root", [s for s, _, _ in OBSTACLE],
                     "two knocks layered 0.16 s apart, peak -3 dBFS, 22.05 kHz"))

    if not args.only:
        write_credits(made)


def write_credits(made):
    lines = [
        "# Sound credits",
        "",
        "The game's recorded sounds, and where they came from. Every one is free to",
        "bundle and ship: CC0 (no conditions) or CC-BY 4.0 (credit the author, as",
        "here). None are non-commercial, no-derivatives or share-alike. They were cut,",
        "layered, looped and levelled by `tools/sounds/build_sounds.py`, which",
        "rebuilds them from the sources below. Anything not listed is made in code",
        "(`src/synth.cpp`).",
        "",
        "## Sources",
        "",
        "| Source | Author | Licence |",
        "|---|---|---|",
    ]
    packs = []
    for _, _, used, _ in made:
        for pack, _ in used:
            if pack not in packs:
                packs.append(pack)
    for p in packs:
        i = PACKS[p]
        lines.append(f"| [{i['title']}]({i['page']}) | {i['author']} | [{i['licence']}]({LICENCE_URLS[i['licence']]}) |")
    lines += ["", "## Files", "", "| File | What | From | Changes |", "|---|---|---|---|"]
    for f, what, used, changes in made:
        froms = []
        for pack, member in used:
            m = member.rsplit("/", 1)[-1] if member else PACKS[pack]["file"].rsplit("/", 1)[-1]
            froms.append(f"{PACKS[pack]['author']}, {urllib.parse.unquote(m)} ({PACKS[pack]['licence']})")
        lines.append(f"| `{f}` | {what} | {'; '.join(froms)} | {changes} |")
    with open(os.path.join(OUT, "CREDITS.md"), "w") as fh:
        fh.write("\n".join(lines) + "\n")


if __name__ == "__main__":
    sys.exit(main())
