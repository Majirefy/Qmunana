#!/bin/sh
# Ports fallback entry: the zip can also be unpacked under /data/roms/ports.
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec "$SELF_DIR/Qmunana/launch.sh" "$@"
