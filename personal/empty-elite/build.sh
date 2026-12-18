#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Brandon's empty SMK-37 Elite package (only the sine; synths added from the page) from joakimeriksson/fm1-dock main
# as merged into this branch (999d5fa: 1.1.3 + B3 universal #206 + the pedal jack #207). CI: empty-elite.yml.
set -e
./build.sh --board smk37 --model elite --modules none --release 1.1.3-main-empty
ls -l build/*.fwsc
for f in build/fm1-dock*elite*.fwsc; do echo "PKG-B64-BEGIN $(basename "$f")"; base64 -w 0 "$f"; echo; echo "PKG-B64-END"; done
