#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Test builds of HB_PAD_RGB (any color on the SMK-37's pads) on upstream main 859f94a (v1.2.0): empty Pro and Elite hosts and
# the PADRGB test module (modules/padrgb). CI: pad-rgb.yml.
set -e
./build.sh --board smk37 --model pro --modules none --release 1.2.0-padrgb-empty
./build.sh --board smk37 --model elite --modules none --release 1.2.0-padrgb-empty
ls -l build/*.fwsc build/modules/padrgb.dock
for f in build/fm1-dock*smk37*.fwsc build/modules/padrgb.dock; do echo "PKG-B64-BEGIN $(basename "$f")"; base64 -w 0 "$f"; echo; echo "PKG-B64-END"; done
