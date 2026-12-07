#!/bin/sh
# Build the self-contained BananaOS Store/Ports zip.
# Runtime libraries are staged in store/runtime (release inputs, not committed).
set -eu
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
APP_DIR=$(CDPATH= cd -- "$SELF_DIR/.." && pwd)
VERSION=$(tr -d '[:space:]' < "$SELF_DIR/VERSION")
BIN="${QMUNANA_BIN:-$APP_DIR/build/qmunana-store-aarch64}"
ASSETS="${QMUNANA_ASSETS:-$APP_DIR/assets}"
RUNTIME="${QMUNANA_RUNTIME:-$SELF_DIR/runtime}"
OUT="${QMUNANA_OUT:-$APP_DIR/dist}"
STAGE="$OUT/pkg"
APP="$STAGE/Qmunana"

[ -x "$BIN" ] || { echo "missing binary: $BIN (run make store-bin)" >&2; exit 1; }
[ -d "$ASSETS" ] || { echo "missing assets: $ASSETS" >&2; exit 1; }
[ -d "$RUNTIME/mpv/lib" ] || { echo "missing runtime/mpv/lib (see store/README.md)" >&2; exit 1; }
[ -d "$RUNTIME/ass-libs" ] || { echo "missing runtime/ass-libs (see store/README.md)" >&2; exit 1; }
[ -d "$RUNTIME/stubs" ] || { echo "missing runtime/stubs (see store/README.md)" >&2; exit 1; }

rm -rf "$STAGE"
mkdir -p "$APP/bin" "$APP/lib/mpv" "$APP/lib/ass" "$APP/lib/stubs" "$APP/data" "$APP/cache"
cp "$BIN" "$APP/bin/qmunana"
chmod +x "$APP/bin/qmunana"
cp -a "$ASSETS/." "$APP/assets/"
cp -a "$RUNTIME/mpv/lib/." "$APP/lib/mpv/"
cp -a "$RUNTIME/ass-libs/." "$APP/lib/ass/"
cp -a "$RUNTIME/stubs/." "$APP/lib/stubs/"
cp "$SELF_DIR/launch.sh" "$APP/launch.sh"
cp "$SELF_DIR/VERSION" "$APP/VERSION"
cp "$APP_DIR/THIRD_PARTY_NOTICES.md" "$APP/THIRD_PARTY_NOTICES.md"
cp "$SELF_DIR/Qmunana.sh" "$STAGE/Qmunana.sh"
chmod +x "$APP/launch.sh" "$STAGE/Qmunana.sh"
mkdir -p "$OUT"
ZIP="$OUT/Qmunana-$VERSION-aarch64.zip"
rm -f "$ZIP"
(cd "$STAGE" && zip -qr "$ZIP" Qmunana.sh Qmunana)
echo "$ZIP"
