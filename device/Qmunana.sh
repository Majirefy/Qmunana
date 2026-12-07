#!/bin/sh
# Development Ports entry for Qmunana. The Store uses store/launch.sh instead.
cd /data/qqtest || exit 1
export QMUNANA_DATA=/data/qqtest/data
export QQ_STATE_DIR=/data/qqtest
export LD_LIBRARY_PATH=/data/bili-test/prebuilt/mpv/lib:/data/bili-test/ass-libs:/data/bili-test/stubs:${LD_LIBRARY_PATH:-}
./build/qmunana-aarch64 --qq --assets assets "$@" >> /data/qqtest/run.log 2>&1
rc=$?
# SIGKILL/power loss left a note: put BananaOS's lid sleep back anyway.
./build/qmunana-aarch64 --lid-restore-only >> /data/qqtest/run.log 2>&1
exit $rc
