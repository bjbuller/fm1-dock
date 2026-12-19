#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# Brandon's SMK-37 Pro packages from joakimeriksson/fm1-dock main 2358f4f (newest; no v1.1.4 tag exists yet):
# 1.1.3 + B3 universal (#206) + the pedal jack as sustain/expression (#207) + B3 v5 (#212) + VARIA 0.3.0 (#208).
# The empty dock (only the sine) and the normal SMK-37 package (CS-1, Scintilla, OberVave, PROPHET). CI: pro-main.yml.
set -e
./build.sh --board smk37 --model pro --modules none --release 1.1.3-main-empty
./build.sh --board smk37 --model pro --release 1.1.3-main
ls -l build/*.fwsc
for f in build/fm1-dock*smk37*.fwsc; do echo "PKG-B64-BEGIN $(basename "$f")"; base64 -w 0 "$f"; echo; echo "PKG-B64-END"; done
