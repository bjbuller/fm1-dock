#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Brandon's personal BARK EP "slim" dock (not for upstream): Aaron Reichow's bark-ep at a pinned commit, built as is
# (the baseline, for its size) and with bark-slim.patch (DRV_SLIM: the OHCD and BHLUE drive TYPEs left out, their
# presets moved to TSH8 / FDRV; REV_SLIM: the INFINITE reverb left out, it plays as HALL). Run from fm1-dock's root with JIELI_TOOLCHAIN set (CI: .github/workflows/bark-slim.yml).
set -e
BARK_REPO=https://github.com/areichow/bark-ep
BARK_REV=2368164be1a6cc22e1b6762af070071bc7463018
ROOM=249856                     # 244 KiB: what is left of the SMK-37's 288 KiB Area 1 beside BLUETOOTH (44 KiB)
W=build/bark-src
rm -rf "$W"; mkdir -p build/modules build/bark
git clone -q "$BARK_REPO" "$W"
git -C "$W" checkout -q "$BARK_REV"
python3 tools/hbmod.py "$W/dock"
cp build/modules/dock.dock build/bark/bark-ep-baseline.dock
git -C "$W" apply "$PWD/personal/bark-slim/bark-slim.patch"
python3 tools/hbmod.py "$W/dock"
cp build/modules/dock.dock build/bark/bark-ep-slim.dock
for f in build/bark/*.dock; do
    python3 tools/hbmod.py --info "$f"
    sz=$(wc -c < "$f"); need=$(( (sz + 4095) / 4096 * 4 ))
    echo "$f: $sz B, a $need KiB slot ($(( ROOM - sz )) B under 244 KiB)"
done
# the slim .dock in the log as well (base64 between markers), for a session that cannot fetch the artifact
echo "BARK-SLIM-B64-BEGIN"; base64 -w 0 build/bark/bark-ep-slim.dock; echo; echo "BARK-SLIM-B64-END"
