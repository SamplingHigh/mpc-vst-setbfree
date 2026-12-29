#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
python3 "$here/tools/pack_tonewheel.py"
MPC_VST="${MPC_VST:-$here/../../working/research/mpc-vst-plugins}"
"$MPC_VST/tools/test_port.sh" "$here/vst.json" "$@"
if [ "${1:-}" = aarch64 ] || ! command -v gcc >/dev/null; then exit 0; fi
sdk="$(cd "$MPC_VST" && pwd)"
cd "$here"
flags=(-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -Ibuild -I"$sdk/wrapper")
patch --batch -o build/vst2_wrap.c "$sdk/wrapper/vst2_wrap.c" < tools/force-wrapper.patch
gcc "${flags[@]}" -std=gnu11 -c build/vst2_wrap.c -o build/force_wrap.o
gcc "${flags[@]}" build/host_host_test.c.o build/force_wrap.o build/host_src_*.o -lm -pthread -o build/force-host
./build/force-host
gcc "${flags[@]}" tests/upper.c build/host_src_*.o -lm -pthread -o build/registration-test
./build/registration-test
objects=()
for f in build/host_src_*.o; do
  [[ "$f" == *tonegen.c.o ]] || objects+=("$f")
done
gcc "${flags[@]}" -Isrc/dsp/src -Isrc/dsp/b_overdrive -Isrc/dsp/b_whirl -Isrc/dsp/b_reverb \
  -DLV2SYNTH -DHAVE_MEMSTREAM tests/tonewheel-smoothing.c "${objects[@]}" -lm -pthread -o build/morph-test
./build/morph-test
gcc "${flags[@]}" -Isrc/dsp/src -Isrc/dsp/b_overdrive -Isrc/dsp/b_whirl -Isrc/dsp/b_reverb \
  -DLV2SYNTH -DHAVE_MEMSTREAM tests/leakage-smoothing.c "${objects[@]}" -lm -pthread -o build/leakage-test
./build/leakage-test
