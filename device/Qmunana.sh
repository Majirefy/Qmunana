#!/bin/sh
# BananaOS Ports entry for the top-screen prototype.
# The menu releases DRM, run-port sets SDL_KMSDRM_FIRST=DSI-2; SDL takes DSI-2.
cd /data/qqtest || exit 1
export QMUNANA_DATA=/data/qqtest/data
export QQ_STATE_DIR=/data/qqtest
# Test build: libmpv/FFmpeg lives in the Bilinana dev bundle.  The Store build will ship its own.
export LD_LIBRARY_PATH=/data/bili-test/prebuilt/mpv/lib:/data/bili-test/ass-libs:/data/bili-test/stubs:${LD_LIBRARY_PATH:-}
[ -f /data/qqtest/url.txt ] && export QQ_AUDIO_URL="$(cat /data/qqtest/url.txt)"
[ -f /data/qqtest/testsong ] && export QQ_TEST_SONG="$(cat /data/qqtest/testsong)"
[ -f /data/qqtest/bottomcapture ] && export QQ_BOTTOM_CAPTURE=1
QQ_ARGS=
[ -f /data/qqtest/qqmode ] && QQ_ARGS="$QQ_ARGS --qq"
[ -f /data/qqtest/loginmode ] && QQ_ARGS="$QQ_ARGS --login"
[ -f /data/qqtest/lidcycle ] && QQ_ARGS="$QQ_ARGS --lid-cycle"
[ -f /data/qqtest/liked ] && QQ_ARGS="$QQ_ARGS --liked"
[ -f /data/qqtest/songidx ] && QQ_ARGS="$QQ_ARGS --song $(cat /data/qqtest/songidx)"
[ -f /data/qqtest/daily ] && QQ_ARGS="$QQ_ARGS --daily"
[ -f /data/qqtest/tab3 ] && QQ_ARGS="$QQ_ARGS --tab3"
[ -f /data/qqtest/tab4 ] && QQ_ARGS="$QQ_ARGS --tab4"
[ -f /data/qqtest/loggedout ] && QQ_ARGS="$QQ_ARGS --loggedout"
[ -f /data/qqtest/logoutconfirm ] && QQ_ARGS="$QQ_ARGS --logout-confirm"
[ -f /data/qqtest/autonext ] && QQ_ARGS="$QQ_ARGS --autonext"
./build/qmunana-aarch64 --assets assets $QQ_ARGS >> /data/qqtest/run.log 2>&1
rc=$?
# SIGKILL/Power loss left a note: put BananaOS's lid sleep back anyway.
./build/qmunana-aarch64 --lid-restore-only >> /data/qqtest/run.log 2>&1
exit $rc
