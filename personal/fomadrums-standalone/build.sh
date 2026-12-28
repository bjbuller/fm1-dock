#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# FOMADRUMS as a firmware of its own, for the FM-1, SMK-37 Pro and SMK-37 Elite: fm1-dock with it built in and started
# first (tools/build.py --first), so what the dock does over USB (kits, songs in a file, updates) works as before.
# build/fomadrums-MODEL-v$VER.fwsc. The FM-1's last: the boards share the build's intermediate files.
set -e
VER=0.1.1
for m in pro elite; do
    ./build.sh --board smk37 --model "$m" --modules fomadrums --first --only
done
./build.sh --modules fomadrums --first --only
mv build/fm1-dock-smk37.fwsc "build/fomadrums-smk37-pro-v$VER.fwsc"
mv build/fm1-dock-smk37-elite.fwsc "build/fomadrums-smk37-elite-v$VER.fwsc"
mv build/fm1-dock.fwsc "build/fomadrums-fm1-v$VER.fwsc"
ls -l build/*.fwsc
# in the job's log too, for a session that cannot fetch the artifact
for f in build/fomadrums-*.fwsc; do echo "PKG-B64-BEGIN $(basename "$f")"; base64 -w 0 "$f"; echo; echo "PKG-B64-END"; done
