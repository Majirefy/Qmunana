#!/bin/sh
# BananaOS Store launcher for Qmunana.
SELF_DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
cd "$SELF_DIR" || exit 1

# Some firmware releases park the panels low before handing over to a Store app.
if [ -f /run/banana/panel-off ]; then
  BL=$(cat /run/banana/panel-off 2>/dev/null)
  if [ -n "$BL" ] && [ -w "$BL/bl_power" ]; then
    echo 0 > "$BL/bl_power" 2>/dev/null
    rm -f /run/banana/panel-off
  fi
fi

mkdir -p data cache
export QMUNANA_DATA="$SELF_DIR/data"
export QQ_STATE_DIR="$SELF_DIR/data"
export LD_LIBRARY_PATH="$SELF_DIR/lib/mpv:$SELF_DIR/lib/ass:$SELF_DIR/lib/stubs:${LD_LIBRARY_PATH:-}"
export SDL_KMSDRM_FIRST="${SDL_KMSDRM_FIRST:-DSI-2}"
exec "$SELF_DIR/bin/qmunana" --qq --assets "$SELF_DIR/assets" "$@" >> "$SELF_DIR/qmunana.log" 2>&1
