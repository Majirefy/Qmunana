#!/bin/sh
# Basic BananaOS Store package validation without the rocknixds-store binary.
set -eu
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
ZIP=${1:-}
[ -n "$ZIP" ] && [ -f "$ZIP" ] || { echo "usage: $0 <Qmunana-x.y.z-aarch64.zip>" >&2; exit 2; }
python3 - "$ZIP" "$SELF_DIR/catalog-entry.json" "$SELF_DIR/../VERSION" <<'PY'
import json, os, sys, zipfile
z = zipfile.ZipFile(sys.argv[1])
names = set(z.namelist())
app = json.load(open(sys.argv[2]))
must = ["Qmunana/launch.sh", "Qmunana/bin/qmunana", "Qmunana/VERSION",
        "Qmunana/assets/icon-256.png", "Qmunana/lib/mpv/libmpv.so.2",
        "Qmunana/lib/ass/libass.so.9", "Qmunana/data/.keep", "Qmunana/cache/.keep"]
# The zip command omits empty dirs, so accept keep files if present.
must = [n for n in must if not n.endswith('.keep') or n in names]
missing = [n for n in must if n not in names]
if missing:
    raise SystemExit("missing: " + ", ".join(missing))
ver = z.read("Qmunana/VERSION").decode().strip()
if ver != open(sys.argv[3]).read().strip():
    raise SystemExit("VERSION mismatch: %s" % ver)
icon = os.path.join(os.path.dirname(sys.argv[2]), app["icon"])
if not os.path.isfile(icon):
    raise SystemExit("missing catalog icon: " + icon)
print("ok: %s (%s), %d entries" % (sys.argv[1], ver, len(names)))
PY
