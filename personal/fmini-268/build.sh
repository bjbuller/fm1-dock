#!/bin/sh
# FMINI-1 2.6.8 test build (Brandon's fork, not for upstream): modules/fmini with JieLi's toolchain, against the
# catalog's docs/modules/fmini.dock (2.5.13); the .dock kept as the run's "packages" artifact and printed (base64).
set -e
mkdir -p build/fmini
python3 tools/hbmod.py modules/fmini
cp build/modules/fmini.dock build/fmini/fmini-2.6.8-test.dock
f=build/fmini/fmini-2.6.8-test.dock
echo "== new"; python3 tools/hbmod.py --info "$f"; echo "$f: $(wc -c < "$f") B"
echo "== catalog (2.5.13)"; python3 tools/hbmod.py --info docs/modules/fmini.dock; echo "$(wc -c < docs/modules/fmini.dock) B"
echo "FMINI-B64-BEGIN"; base64 -w 0 "$f"; echo; echo "FMINI-B64-END"
