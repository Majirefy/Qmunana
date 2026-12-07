#!/bin/sh
# Package the current version and, when `gh` is available, create/upload the GitHub release.
set -eu
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
APP_DIR=$(CDPATH= cd -- "$SELF_DIR/.." && pwd)
VERSION=$(tr -d '[:space:]' < "$SELF_DIR/VERSION")
cd "$APP_DIR"
make store-bin
ZIP=$("$SELF_DIR/package.sh" | tail -n 1)
"$SELF_DIR/validate.sh" "$ZIP"
TAG="v$VERSION"
if command -v gh >/dev/null 2>&1; then
  gh release create "$TAG" "$ZIP" \
    --repo Majirefy/Qmunana \
    --title "Qmunana $VERSION" \
    --notes-file CHANGELOG.md
else
  cat <<MSG
Package ready: $ZIP
Create the GitHub release and upload it:
  tag:   $TAG
  asset: $(basename "$ZIP")
The Store catalog reads release tag v<version> + Qmunana-<version>-aarch64.zip.
MSG
fi
