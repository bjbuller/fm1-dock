#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# BARK BYTE: Brandon's personal slim build of Aaron Reichow's BARK EP as an fm1-dock module (not for upstream).
# BARK EP at a pinned commit is built as is (the baseline, for its size) and with bark-byte.patch: DRV_SLIM (the OHCD
# and BHLUE drive TYPEs left out, their presets moved to TSH8 / FDRV), REV_SLIM (the INFINITE reverb left out, it
# plays as HALL) and BARK_BYTE (the module and screen name). Run from fm1-dock's root with JIELI_TOOLCHAIN set
# (CI: .github/workflows/bark-byte.yml).
set -e
BARK_REPO=https://github.com/areichow/bark-ep
BARK_REV=2368164be1a6cc22e1b6762af070071bc7463018
VER=0.1.5                       # build number N in bark-byte-v0.1.N.dock (1 slim, 2 Bite, 3 controls, 4 Byte, 5 SMK labels)
ROOM=249856                     # 244 KiB: what is left of the SMK-37's 288 KiB Area 1 beside BLUETOOTH (44 KiB)
W=build/bark-src
rm -rf "$W"; mkdir -p build/modules build/bark
git clone -q "$BARK_REPO" "$W"
git -C "$W" checkout -q "$BARK_REV"
python3 tools/hbmod.py "$W/dock"
cp build/modules/dock.dock build/bark/bark-ep-baseline.dock
git -C "$W" apply "$PWD/personal/bark-byte/bark-byte.patch"
python3 tools/hbmod.py "$W/dock"
cp build/modules/dock.dock build/bark/bark-byte-v$VER.dock
for f in build/bark/*.dock; do
    python3 tools/hbmod.py --info "$f"
    sz=$(wc -c < "$f"); need=$(( (sz + 4095) / 4096 * 4 ))
    echo "$f: $sz B, a $need KiB slot ($(( ROOM - sz )) B under 244 KiB)"
done
# the .dock in the log as well (base64 between markers), for a session that cannot fetch the artifact
echo "BARK-BYTE-B64-BEGIN"; base64 -w 0 build/bark/bark-byte-v$VER.dock; echo; echo "BARK-BYTE-B64-END"
