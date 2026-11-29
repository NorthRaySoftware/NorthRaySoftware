#!/usr/bin/env python3
"""Builds NorthRay Capture's free music collection (0.25) from tools/music/tracks.json.

  python3 tools/make-music.py --cache /path/to/downloads [--out build/music]

Each track is encoded as MP3 (128 kbps stereo, 44.1 kHz) with its title, artist (a CC BY track's credit in it, so a
Now playing overlay shows it), album, genre (its mood) and a comment naming its licence and source. Writes music.json
(the catalogue Capture reads: sizes, SHA-256, licences, credits) and CREDITS.txt. publish-site.sh puts build/music on the
NorthRay site.
"""
import argparse, hashlib, json, os, re, subprocess, sys

KEVIN_SOURCE = "incompetech.com (Kevin MacLeod)"
CC_BY = "https://creativecommons.org/licenses/by/4.0/"
CC0 = "https://creativecommons.org/publicdomain/zero/1.0/"
PD = "https://creativecommons.org/publicdomain/mark/1.0/"

def safe(name):
    name = re.sub(r"[^A-Za-z0-9 .,()'&_-]+", "", name).strip()
    return re.sub(r"\s+", " ", name)

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--cache", required=True)
    ap.add_argument("--out", default="build/music")
    ap.add_argument("--tracks", default="tools/music/tracks.json")
    a = ap.parse_args()
    spec = json.load(open(a.tracks))
    os.makedirs(a.out, exist_ok=True)
    tracks, missing = [], []
    for t in spec["tracks"]:
        raw = os.path.join(a.cache, t["raw"])
        if not os.path.exists(raw):
            missing.append(t["title"])
            continue
        if t.get("kevin"):
            t = dict(t, author="Kevin MacLeod", licence="CC BY 4.0", source=KEVIN_SOURCE,
                     sourceUrl="https://incompetech.com/music/royalty-free/music.html")
            t["credit"] = '"%s" Kevin MacLeod (incompetech.com)\r\nLicensed under Creative Commons: By Attribution 4.0 License\r\n%s' % (t["title"], CC_BY)
            artist = "Kevin MacLeod (incompetech.com) · CC BY 4.0"
        else:
            artist = t["author"]
            t.setdefault("credit", "")
        lic_url = {"CC BY 4.0": CC_BY, "CC0": CC0, "Public domain": PD}[t["licence"]]
        file = safe("%s - %s" % (t["author"].split(",")[0], t["title"]))[:110] + ".mp3"
        out = os.path.join(a.out, file)
        comment = "%s. %s %s" % (t["licence"], t["source"], t["sourceUrl"])
        if not os.path.exists(out):
            cmd = ["ffmpeg", "-loglevel", "error", "-y", "-i", raw, "-vn", "-map_metadata", "-1", "-ac", "2", "-ar", "44100",
                   "-codec:a", "libmp3lame", "-b:a", "128k", "-id3v2_version", "3",
                   "-metadata", "title=" + t["title"], "-metadata", "artist=" + artist, "-metadata", "album=NorthRay free music",
                   "-metadata", "genre=" + t["mood"], "-metadata", "comment=" + comment, "-metadata", "copyright=" + t["licence"], out]
            subprocess.run(cmd, check=True)
        data = open(out, "rb").read()
        secs = float(subprocess.run(["ffprobe", "-v", "error", "-show_entries", "format=duration", "-of", "csv=p=0", out],
                                    capture_output=True, text=True).stdout.strip() or 0)
        tracks.append({"file": file, "title": t["title"], "artist": artist, "mood": t["mood"], "licence": t["licence"],
                       "licenceUrl": lic_url, "author": t["author"], "source": t["source"], "sourceUrl": t["sourceUrl"],
                       "credit": t["credit"], "size": len(data), "sha256": hashlib.sha256(data).hexdigest(), "seconds": round(secs)})
    cat = {"format": "northray-music", "version": spec["version"], "name": spec["name"], "tracks": tracks}
    json.dump(cat, open(os.path.join(a.out, "music.json"), "w"), indent=1, ensure_ascii=False)
    total = sum(t["size"] for t in tracks)
    print("%d tracks, %.1f MB, %d minutes" % (len(tracks), total / 1e6, sum(t["seconds"] for t in tracks) / 60))
    if missing:
        print("Missing (not downloaded yet): " + ", ".join(missing))
        sys.exit(2)

main()
