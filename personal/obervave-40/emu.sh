#!/bin/sh
# OBERVAVE CPU in fm1-emu (Brandon's fork, not for upstream): the FM-1 package (CS-1, Scintilla, OberVave built in),
# an eight-note chord on a few programs, at the FM-1's 240 MHz and the SMK-37's 360; 3.0.1 (upstream main) beside it.
set +e
sudo apt-get update -qq >/dev/null 2>&1; sudo apt-get install -y -qq libasound2-dev >/dev/null 2>&1; git clone -q --depth 1 https://github.com/joakimeriksson/fm1-emu "$HOME/work/fm1-emu" && (cd "$HOME/work/fm1-emu" && cargo build -q --release -p fm1-live -p fm1-emu 2>&1 | tail -5)
ls -la "$HOME/work/fm1-emu/target/release/" | grep fm1
git fetch -q https://github.com/joakimeriksson/fm1-dock main && git worktree add -q /tmp/old FETCH_HEAD
(cd /tmp/old && ./build.sh --no-package 2>&1 | grep -E "slot|app ")
python3 personal/obervave-40/emu_cpu.py build/fm1-dock_xip.bin /tmp/old/build/fm1-dock_xip.bin
