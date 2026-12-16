#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-only
# The recordings kit.txt names, from the two CC0 libraries they come from, into kit/ (needs git and ffmpeg), then the
# bank: modules/fomadrums/kit/fetch.sh && python3 modules/fomadrums/fomakit.py modules/fomadrums/kit/kit.txt modules/fomadrums/fomakit.bin
#   Virtuosity Drums (Versilian Studios / Karoryfer, CC0-1.0): sticks, the "mid" mics   github.com/sfzinstruments/virtuosity_drums
#   Swirly Drums (Karoryfer Samples, CC0-1.0): brushes, the snare's top and bottom mics  github.com/sfzinstruments/karoryfer.swirly-drums
set -e
here=$(cd "$(dirname "$0")" && pwd)
tmp=$(mktemp -d)
git clone -q --filter=blob:none --no-checkout https://github.com/sfzinstruments/virtuosity_drums "$tmp/vd"
git clone -q --filter=blob:none --no-checkout https://github.com/sfzinstruments/karoryfer.swirly-drums "$tmp/sw"
for f in kick/mid_kick_snon_vl3_rr1 snare/mid_snare_center_vl28 snare/mid_snare_crossstick_vl12 htom/mid_htom_center_vl12 \
         ltom/mid_ltom_center_vl12 hh/mid_hh_open_vl3_rr1 hh/mid_hh_closed_vl3_rr1 ride/mid_ride_ride_vl2_rr1 \
         crash/mid_crash_crash_vl3_rr1 flatride/mid_flatride_crash_vl3; do
    git -C "$tmp/vd" show "HEAD:Samples/mid/$f.flac" > "$tmp/x.flac"
    ffmpeg -v error -y -i "$tmp/x.flac" -ac 1 -c:a pcm_s24le "$here/$(basename $f).wav"
done
for f in snare_hit_vl5_rr1_top snare_hit_vl5_rr1_btm snare_hit_vl12_rr1_top snare_hit_vl12_rr1_btm; do
    git -C "$tmp/sw" show "HEAD:Samples/snare_main/$f.wav" > "$here/$f.wav"
done
rm -rf "$tmp"
echo "kit/: $(ls "$here"/*.wav | wc -l) recordings"
