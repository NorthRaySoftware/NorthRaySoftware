#!/usr/bin/env bash
# Builds the NorthRay installers with NSIS:
#   NorthRayLauncher-Setup, WritingStudio-Setup, NorthRayBrowser-Setup, NorthRayFiles-Setup, NorthRayCapture-Setup, NorthRayGlyph-Setup,
#   NorthRayConlang-Setup, NorthRayDrawing-Setup
# then writes catalogue.json (version, size and SHA-256 of each; what NorthRay
# Launcher reads to install and update) and copies everything into the website.
#   tools/build-windows.sh && tools/make-installers.sh
set -euo pipefail
cd "$(dirname "$0")/.."
ROOT=$(pwd)
VERSION=$(tr -d '[:space:]' < VERSION)
# NorthRay Browser has its own version numbers.
BROWSER_VERSION=$(tr -d '[:space:]' < apps/browser/VERSION)
FILES_VERSION=$(tr -d '[:space:]' < apps/files/VERSION)
CAPTURE_VERSION=$(tr -d '[:space:]' < apps/capture/VERSION)
GLYPH_VERSION=$(tr -d '[:space:]' < apps/glyph/VERSION)
CONLANG_VERSION=$(tr -d '[:space:]' < apps/conlang/VERSION)
DRAWING_VERSION=$(tr -d '[:space:]' < apps/drawing/VERSION)
DEVELOPER=$(node -e "process.stdout.write(require('./shared/metadata/brand/identity.json').developer)")
BUILD=build/windows/launcher
OUT=build/installers
rm -rf "$OUT" && mkdir -p "$OUT/stage/launcher"

# NorthRay Launcher on its own: the executable and its metadata, no apps.
cp "$BUILD/NorthRayLauncher.exe" "$OUT/stage/launcher/"
cp -r "$BUILD/data" "$OUT/stage/launcher/"

makensis -V2 -DDEVELOPER="$DEVELOPER" -DAPP_VERSION="$VERSION" -DSRC_DIR="$ROOT/$OUT/stage/launcher" \
  -DICON="$ROOT/launcher/resources/northray-launcher.ico" -DART="$ROOT/installer/art/launcher.bmp" \
  -DOUT_FILE="$ROOT/$OUT/NorthRayLauncher-Setup-$VERSION.exe" installer/launcher.nsi

app() {  # id name exe icon file-stem [extra makensis flags]; APP_VER overrides the suite's version
  local v=${APP_VER:-$VERSION}
  makensis -V2 ${6:-} -DDEVELOPER="$DEVELOPER" -DAPP_ID="$1" -DAPP_NAME="$2" -DAPP_EXE="$3" -DAPP_VERSION="$v" \
    -DSRC_DIR="$ROOT/$BUILD/packages/$1" -DICON="$ROOT/$4" -DART="$ROOT/installer/art/$1.bmp" \
    -DOUT_FILE="$ROOT/$OUT/$5-Setup-$v.exe" installer/app.nsi
}
app writing-studio "NorthRay Writing Studio" WritingStudio.exe apps/studio/resources/writing-studio.ico WritingStudio
APP_VER=$BROWSER_VERSION app browser "NorthRay Browser" NorthRayBrowser.exe apps/browser/resources/northray-browser.ico NorthRayBrowser
APP_VER=$FILES_VERSION app files "NorthRay Files" NorthRayFiles.exe apps/files/resources/northray-files.ico NorthRayFiles
APP_VER=$CAPTURE_VERSION app capture "NorthRay Capture" NorthRayCapture.exe apps/capture/resources/northray-capture.ico NorthRayCapture
APP_VER=$GLYPH_VERSION app glyph "NorthRay Glyph" NorthRayGlyph.exe apps/glyph/resources/northray-glyph.ico NorthRayGlyph
APP_VER=$CONLANG_VERSION app conlang "NorthRay Conlang" NorthRayConlang.exe apps/conlang/resources/northray-conlang.ico NorthRayConlang
APP_VER=$DRAWING_VERSION app drawing "NorthRay Drawing" NorthRayDrawing.exe apps/drawing/resources/northray-drawing.ico NorthRayDrawing
rm -rf "$OUT/stage"

node - "$OUT" "$VERSION" "$BROWSER_VERSION" "$FILES_VERSION" "$CAPTURE_VERSION" "$GLYPH_VERSION" "$CONLANG_VERSION" "$DRAWING_VERSION" <<'JS'
const fs = require('fs'), crypto = require('crypto'), path = require('path');
const [dir, suiteVersion, browserVersion, filesVersion, captureVersion, glyphVersion, conlangVersion, drawingVersion] = process.argv.slice(2);
const items = [
  ['launcher', 'NorthRay Launcher', 'NorthRayLauncher', suiteVersion],
  ['writing-studio', 'NorthRay Writing Studio', 'WritingStudio', suiteVersion],
  ['browser', 'NorthRay Browser', 'NorthRayBrowser', browserVersion],
  ['files', 'NorthRay Files', 'NorthRayFiles', filesVersion],
  ['capture', 'NorthRay Capture', 'NorthRayCapture', captureVersion],
  ['glyph', 'NorthRay Glyph', 'NorthRayGlyph', glyphVersion],
  ['conlang', 'NorthRay Conlang', 'NorthRayConlang', conlangVersion],
  ['drawing', 'NorthRay Drawing', 'NorthRayDrawing', drawingVersion],
].map(([id, name, stem, version]) => {
  const file = `${stem}-Setup-${version}.exe`;
  const buf = fs.readFileSync(path.join(dir, file));
  return { id, name, version, file, url: `downloads/${file}`, size: buf.length,
           sha256: crypto.createHash('sha256').update(buf).digest('hex') };
});
const builtUtc = new Date().toISOString().replace(/\.\d+Z$/, 'Z');
// catalogue.json: what NorthRay Launcher reads. URLs are relative to it.
fs.writeFileSync(path.join(dir, 'catalogue.json'),
  JSON.stringify({ format: 'northray-catalogue', formatVersion: 1, generatedUtc: builtUtc, apps: items }, null, 2) + '\n');
// releases.json: the same, for the website's download page.
fs.writeFileSync(path.join(dir, 'releases.json'), JSON.stringify({ version: suiteVersion, builtUtc, installers: items }, null, 2) + '\n');
JS

# Hand them to the website: installers under downloads/, the catalogue at the root.
mkdir -p website/public/downloads website/src/generated
rm -f website/public/downloads/*.exe
cp "$OUT"/*.exe website/public/downloads/
cp "$OUT/catalogue.json" website/public/catalogue.json
cp "$OUT/releases.json" website/src/generated/releases.json
ls -l "$OUT"
