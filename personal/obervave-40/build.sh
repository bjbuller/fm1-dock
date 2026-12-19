#!/bin/sh
# OBERVAVE 4.0 test build (Brandon's fork, not for upstream): modules/obervave with JieLi's toolchain, against the
# catalog's docs/modules/obervave.dock (3.0.1); then the default packages (CS-1, Scintilla, OberVave built in) for
# the SMK-37 Elite and the FM-1, to see they still fit. The .dock kept as the run's artifact and printed (base64).
set -e
mkdir -p build/obervave
python3 tools/hbmod.py modules/obervave
cp build/modules/obervave.dock build/obervave/obervave-4.0-test.dock
f=build/obervave/obervave-4.0-test.dock
echo "== new"; python3 tools/hbmod.py --info "$f"; echo "$f: $(wc -c < "$f") B"
echo "== catalog (3.0.1)"; python3 tools/hbmod.py --info docs/modules/obervave.dock; echo "$(wc -c < docs/modules/obervave.dock) B"
echo "OBV-B64-BEGIN"; base64 -w 0 "$f"; echo; echo "OBV-B64-END"
echo "== default package, SMK-37 Elite"; ./build.sh --board smk37 --model elite --no-package 2>&1 | tail -15 || echo "PACKAGE-ELITE FAILED"
echo "== default package, FM-1"; ./build.sh --no-package 2>&1 | tail -15 || echo "PACKAGE-FM1 FAILED"
cp build/modules/obervave.dock build/obervave/obervave-4.0-test.dock
echo '== CPU in fm1-emu'; sh personal/obervave-40/emu.sh
