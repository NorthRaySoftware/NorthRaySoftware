#!/usr/bin/env python3
# NorthRay Writing Studio: a screenshot of every page in Wine, for layout checks (0.129).
#
#   python3 -I tools/wine-survey.py <out folder> [--size 1366x768] [--dark] [--zoom 1.5] [--only name,name]
#
# Each stop starts build/windows' WritingStudio.exe on a fresh Xvfb screen of that size, in its own Wine prefix,
# with the invented demo library (studio_seed_demo) and a settings.json whose "lastPlace" is the page to show: the
# app's own "reopen where you left off" takes it there. One PNG per stop. Wine has no WebView2, so Writing's text and
# Preview's pages show their notes; everything the app draws itself is real.
#
# Wine is run with a clean environment: this container's malloc settings crash it on start.
import argparse, json, os, shutil, sqlite3, subprocess, sys, time

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
EXE = os.path.join(ROOT, "build", "windows", "apps", "studio", "WritingStudio.exe")
SEED = os.path.join(ROOT, "build", "native", "studio_seed_demo")

ap = argparse.ArgumentParser()
ap.add_argument("out")
ap.add_argument("--size", default="1366x768")
ap.add_argument("--dark", action="store_true")
ap.add_argument("--zoom", type=float, default=1.0)
ap.add_argument("--only", default="")
ap.add_argument("--prep", default="", help="a Python file run with db (the demo library), B (the book) and chap (its first chapter) before the app opens")
ap.add_argument("--display", default="97")
ap.add_argument("--wait", type=float, default=9.0)
ap.add_argument("--clip", default="", help="a text file put on the clipboard before the app opens")
ap.add_argument("--type", default="", help="text typed after the clicks, before the keys (a file dialog's name box)")
ap.add_argument("--steps", default="", help="after everything else, steps split by | : click:x,y  drag:x1,y1,x2,y2  type:text  key:name  wait:seconds  shot:name")
ap.add_argument("--keys", default="", help="keys pressed after the clicks (xdotool names, space between), e.g. ctrl+v")
ap.add_argument("--click", default="", help="x,y[;x,y...]: clicks after the page opens, before the screenshot")
a = ap.parse_args()
W, H = (int(x) for x in a.size.split("x"))
os.makedirs(a.out, exist_ok=True)
PFX = f"/tmp/nr-wine-{a.display}"
DISP = ":" + a.display
ENV = {"HOME": "/root", "PATH": "/usr/bin:/bin", "WINEPREFIX": PFX, "WINEDEBUG": "-all", "DISPLAY": DISP,
       "NORTHRAY_ACCESSIBILITY_DUMP": "Z:\\tmp\\nr-a11y.txt", "NORTHRAY_TEST_SAVE_DIR": "Z:\\tmp\\nr-saved"}


def run(cmd, **kw):
    return subprocess.run(cmd, env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, **kw)


xvfb = subprocess.Popen(["Xvfb", DISP, "-screen", "0", f"{W}x{H}x24"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
if not os.path.isdir(PFX + "/drive_c"):
    run(["wine", "wineboot", "-u"], timeout=300)
user = PFX + "/drive_c/users/root"
lib = user + "/Documents/NorthRay Demo"
shutil.rmtree(lib, ignore_errors=True)
subprocess.run([SEED, lib], stdout=subprocess.DEVNULL, check=True)
state = user + "/AppData/Local/NorthRay/Writing Studio"
os.makedirs(state, exist_ok=True)
# The interface size, as cjui keeps it (%LOCALAPPDATA%\NorthRay\interface.ini, per window class).
with open(user + "/AppData/Local/NorthRay/interface.ini", "w") as f:
    f.write(f"[Zoom]\r\nNorthRayWritingStudio={a.zoom:g}\r\n")

db = sqlite3.connect(lib + "/library.db")
book = {t: i for i, t in db.execute("select id, title from books")}
B = book.get("The Last Light at Harrow Point") or next(iter(book.values()))
world = db.execute("select id from worlds").fetchone()[0]
ent = {n: i for i, n in db.execute("select id, name from entries")}
chap = db.execute("select id from nodes where book_id=? and kind='chapter' order by sort_order", (B,)).fetchone()[0]
ser = (db.execute("select id from series order by sort_order").fetchone() or [""])[0]
if a.prep:
    exec(open(a.prep).read(), {"db": db, "B": B, "chap": chap, "json": json})
    db.commit()
db.close()

# Workspace numbers as the app keeps them (enum class Workspace).
LIBRARY, WRITING, TYPESET, PREVIEW, PUBLISH, WORLD, PLAN, REVIEW = 0, 1, 3, 4, 5, 6, 7, 8
STOPS = [
    ("library-worlds", {"ws": LIBRARY, "view": 0}),
    ("library-allbooks", {"ws": LIBRARY, "view": 1}),
    ("library-world", {"ws": LIBRARY, "view": 2, "id": world}),
    ("library-series", {"ws": LIBRARY, "view": 3, "id": ser}),
    ("library-book", {"ws": LIBRARY, "view": 6, "id": B}),
    ("library-book-settings", {"ws": LIBRARY, "view": 6, "id": B, "tab": 1}),
    ("library-book-editions", {"ws": LIBRARY, "view": 6, "id": B, "tab": 2}),
    ("library-artwork", {"ws": LIBRARY, "view": 8}),
    ("library-authors", {"ws": LIBRARY, "view": 10}),
    ("settings", {"ws": LIBRARY, "view": 7}),
    ("writing", {"ws": WRITING, "book": B, "node": chap}),
    ("plan-corkboard", {"ws": PLAN, "book": B, "view": 0}),
    ("plan-timeline", {"ws": PLAN, "book": B, "view": 1}),
    ("plan-structure", {"ws": PLAN, "book": B, "view": 2}),
    ("plan-threads", {"ws": PLAN, "book": B, "view": 3}),
    ("plan-chapter-page", {"ws": PLAN, "book": B, "view": 0, "page": chap}),
    ("bible-cards", {"ws": WORLD, "world": world}),
    ("bible-characters", {"ws": WORLD, "world": world, "kind": "character"}),
    ("bible-entry-character", {"ws": WORLD, "world": world, "entry": ent.get("Isla Merrow", "")}),
    ("bible-entry-place", {"ws": WORLD, "world": world, "entry": ent.get("Harrow Point", "")}),
    ("bible-checks", {"ws": WORLD, "world": world, "page": "checks"}),
    ("bible-glossary", {"ws": WORLD, "world": world, "page": "glossary"}),
    ("bible-languages", {"ws": WORLD, "world": world, "page": "languages"}),
    ("bible-calendar", {"ws": WORLD, "world": world, "page": "calendar"}),
    ("bible-relations", {"ws": WORLD, "world": world, "page": "relations"}),
    ("bible-fonts", {"ws": WORLD, "world": world, "page": "fonts"}),
    ("bible-share", {"ws": WORLD, "world": world, "page": "share"}),
    ("bible-names", {"ws": WORLD, "world": world, "page": "names"}),
    ("bible-family", {"ws": WORLD, "world": world, "page": "family", "familyRoot": ent.get("Tomas Reed", "")}),
] + [(f"review-{i}-{n}", {"ws": REVIEW, "book": B, "section": i}) for i, n in enumerate(
    ["changes", "snapshots", "names", "goals", "comments", "quotes", "revision", "setups", "find", "charts", "editor", "inner"])] + [
    ("typesetting", {"ws": TYPESET, "book": B}),
    ("preview", {"ws": PREVIEW, "book": B}),
    ("publishing", {"ws": PUBLISH, "book": B}),
    ("submission", {"ws": PUBLISH, "book": B, "submission": True}),
]
only = set(x for x in a.only.split(",") if x)
libwin = "C:\\users\\root\\Documents\\NorthRay Demo"
shots = []
for name, place in STOPS:
    if only and name not in only:
        continue
    settings = {"libraryFolder": libwin, "theme": 2 if a.dark else 1, "lastPlace": place, "lastBook": B, "window": {"maximized": True},
                }
    with open(state + "/settings.json", "w") as f:
        json.dump(settings, f)
    # Inside a Wine virtual desktop the size of the screen: Windows' own window management, so a maximised window
    # sits as it would on a real PC.
    if a.clip:
        subprocess.run(["xclip", "-selection", "clipboard", "-i", a.clip], env=ENV)
    app = subprocess.Popen(["wine", "explorer", f"/desktop=survey,{W}x{H}", EXE], env=ENV, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
    time.sleep(a.wait)
    wid = subprocess.run(["xdotool", "search", "--name", "Writing Studio"], env=ENV, capture_output=True, text=True).stdout.split()
    if not wid:
        time.sleep(2)
    for pt in [p for p in a.click.split(";") if p]:
        x, y = pt.split(",")
        subprocess.run(["xdotool", "mousemove", x, y, "click", "1"], env=ENV)
        time.sleep(1.2)
    if a.type:
        time.sleep(2)
        subprocess.run(["xdotool", "type", "--delay", "40", a.type], env=ENV)
        time.sleep(0.5)
    for k in [k for k in a.keys.split(" ") if k]:
        subprocess.run(["xdotool", "key", k], env=ENV)
        time.sleep(1.5)
    for step in [x for x in a.steps.split("|") if x]:
        kind, _, arg = step.partition(":")
        if kind == "click":
            x, y = arg.split(",")
            subprocess.run(["xdotool", "mousemove", x, y, "click", "1"], env=ENV)
            time.sleep(1.5)
        elif kind == "drag":   # drag:x1,y1,x2,y2 with the left button, in small moves (0.184)
            x1, y1, x2, y2 = (int(v) for v in arg.split(","))
            subprocess.run(["xdotool", "mousemove", str(x1), str(y1), "mousedown", "1"], env=ENV)
            for i in range(1, 11):
                subprocess.run(["xdotool", "mousemove", str(x1 + (x2 - x1) * i // 10), str(y1 + (y2 - y1) * i // 10)], env=ENV)
                time.sleep(0.05)
            subprocess.run(["xdotool", "mouseup", "1"], env=ENV)
            time.sleep(1.5)
        elif kind == "scroll":   # scroll:x,y,n (n < 0 up)
            x, y, n = arg.split(",")
            subprocess.run(["xdotool", "mousemove", x, y], env=ENV)
            for _ in range(abs(int(n))):
                subprocess.run(["xdotool", "click", "5" if int(n) > 0 else "4"], env=ENV)
                time.sleep(0.05)
            time.sleep(1.0)
        elif kind == "type":
            time.sleep(1.5)
            subprocess.run(["xdotool", "type", "--delay", "40", arg], env=ENV)
        elif kind == "key":
            subprocess.run(["xdotool", "key", arg], env=ENV)
            time.sleep(1.5)
        elif kind == "wait":
            time.sleep(float(arg))
        elif kind == "names":   # names:tag: copy what the Studio gives screen readers (NORTHRAY_ACCESSIBILITY_DUMP), 0.187
            time.sleep(1.0)
            if os.path.exists("/tmp/nr-a11y.txt"):
                shutil.copy("/tmp/nr-a11y.txt", os.path.join(a.out, f"{name}-{arg}.txt"))
        elif kind == "uia":   # uia:name: list what a screen reader finds (a UI Automation client built to /tmp/uiac/client.exe), 0.187
            try:
                subprocess.run(["wine", "explorer", f"/desktop=survey,{W}x{H}", "Z:\\tmp\\uiac\\client.exe"], env=ENV, timeout=90,
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
            except subprocess.TimeoutExpired:
                pass
            if os.path.exists("/tmp/uiac/out.txt"):
                shutil.copy("/tmp/uiac/out.txt", os.path.join(a.out, f"{name}-{arg}.txt"))
        elif kind == "shot":
            subprocess.run(["import", "-window", "root", os.path.join(a.out, arg + ".png")], env=ENV)
    path = os.path.join(a.out, name + ".png")
    subprocess.run(["import", "-window", "root", path], env=ENV)
    shots.append(path)
    print(path, flush=True)
    app.kill()
    run(["wineserver", "-k"])
    time.sleep(0.5)
xvfb.kill()
