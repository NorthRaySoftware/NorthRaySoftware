#!/usr/bin/env bash
# Puts Capture's free music collection (build/music, from tools/make-music.py) on the repository's `music` branch, where
# Capture reads it as plain files (raw.githubusercontent.com; ncap::music::kMusicBase). Kept apart from the website so
# the GitHub Pages site stays small.
#   tools/publish-music.sh /path/to/northraysoftware-clone [--push]
set -euo pipefail
cd "$(dirname "$0")/.."
REPO=${1:?usage: tools/publish-music.sh <repo-clone> [--push]}
[ -d "$REPO/.git" ] || { echo "$REPO isn't a git clone"; exit 1; }
[ -f build/music/music.json ] || { echo "Build the music first (python3 tools/make-music.py --cache ... --out build/music)"; exit 1; }
WT="$REPO-music"
if [ ! -d "$WT/.git" ] && [ ! -f "$WT/.git" ]; then
  if git -C "$REPO" fetch -q origin music 2>/dev/null; then
    git -C "$REPO" worktree add -q -B music "$WT" FETCH_HEAD
  else
    git -C "$REPO" worktree add -q --detach "$WT"
    git -C "$WT" checkout -q --orphan music
    git -C "$WT" rm -rq --cached . 2>/dev/null || true
  fi
fi
find "$WT" -mindepth 1 -maxdepth 1 ! -name .git -exec rm -rf {} +
cp -a build/music/. "$WT/"
cat > "$WT/README.md" <<'TXT'
# NorthRay Capture: free music for streams

The tracks NorthRay Capture downloads from Sources › Free music for streams, with their catalogue (`music.json`: each
track's licence, source, credit, size and SHA-256). Every track is CC0 or CC BY 4.0; the CC BY ones need their credit
shown (each track's `credit` in `music.json`; Capture writes them all to a credits file). This branch holds only the music; the website is on `main`.
TXT
git -C "$WT" add -A
if git -C "$WT" diff --cached --quiet; then echo "Nothing changed."; exit 0; fi
MSG="Free music: $(python3 -c 'import json;c=json.load(open("build/music/music.json"));print(len(c["tracks"]),"tracks, catalogue version",c["version"])')"
[ -n "${COMMIT_TRAILER:-}" ] && MSG="$MSG

$COMMIT_TRAILER"
git -C "$WT" commit -q -m "$MSG"
echo "Committed: $(git -C "$WT" log -1 --format=%s)"
if [ "${2:-}" = "--push" ]; then git -C "$WT" -c push.negotiate=true push origin music; fi
