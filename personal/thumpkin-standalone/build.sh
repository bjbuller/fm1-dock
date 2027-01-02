#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# THUMPKIN as a firmware of its own, for the FM-1, SMK-37 Pro and SMK-37 Elite: fm1-dock with it built in and started
# first (tools/build.py --first), so what the dock does over USB (kits, songs in a file, updates) works as before.
# build/thumpkin-MODEL-v$VER.fwsc. The FM-1's last: the boards share the build's intermediate files.
set -e
VER=0.1.4
for m in pro elite; do
    ./build.sh --board smk37 --model "$m" --modules thumpkin --first --only
done
./build.sh --modules thumpkin --first --only
mv build/fm1-dock-smk37.fwsc "build/thumpkin-smk37-pro-v$VER.fwsc"
mv build/fm1-dock-smk37-elite.fwsc "build/thumpkin-smk37-elite-v$VER.fwsc"
mv build/fm1-dock.fwsc "build/thumpkin-fm1-v$VER.fwsc"
ls -l build/*.fwsc
# in the job's log too, for a session that cannot fetch the artifact
for f in build/thumpkin-*.fwsc; do echo "PKG-B64-BEGIN $(basename "$f")"; base64 -w 0 "$f"; echo; echo "PKG-B64-END"; done
# v0.1.4: module 19, the patched sleeve
