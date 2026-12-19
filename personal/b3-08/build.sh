#!/bin/sh
# B3 ORGAN 0.8 test build (branch b3-0.8): modules/b3 with JieLi's toolchain, its size against the SMK-37's 128 KiB
# Area 2, the .dock kept as the run's "packages" artifact and printed in the log (base64). Not for upstream.
set -e
ROOM=131072
mkdir -p build/b3
python3 tools/hbmod.py modules/b3
cp build/modules/b3.dock build/b3/b3organ-0.8-test.dock
f=build/b3/b3organ-0.8-test.dock
python3 tools/hbmod.py --info "$f"
sz=$(wc -c < "$f"); need=$(( (sz + 4095) / 4096 * 4 ))
echo "$f: $sz B, a $need KiB slot ($(( ROOM - sz )) B under 128 KiB)"
echo "B3-B64-BEGIN"; base64 -w 0 "$f"; echo; echo "B3-B64-END"
