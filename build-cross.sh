#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-2.0-or-later
# Docker-free build for the workspace's Debian/Ubuntu armhf cross-toolchain.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
python3 "$here/tools/pack_tonewheel.py"
MPC_VST="${MPC_VST:-$here/../../working/research/mpc-vst-plugins}"
if [ -z "${HTML_ART_PY:-}" ]; then
  if [ -x "$HOME/force-runtime/.venv-html-art/bin/python3" ]; then
    HTML_ART_PY="$HOME/force-runtime/.venv-html-art/bin/python3"
  else
    HTML_ART_PY=python3
  fi
fi
cc="${ARM_CC:-arm-linux-gnueabihf-gcc}"
strip="${ARM_STRIP:-arm-linux-gnueabihf-strip}"

command -v "$cc" >/dev/null || { echo "missing $cc" >&2; exit 1; }
mkdir -p "$here/build"

# Generate params, browser-rendered artwork, skin and plugin-list entry.  The
# tiny LF-only launcher also works from a Windows checkout where html_art.py's
# shebang may have CRLF line endings.
cat >"$here/build/html_art_runner" <<EOF
#!/usr/bin/env bash
exec "$HTML_ART_PY" "$MPC_VST/tools/html_art.py" "\$@"
EOF
chmod +x "$here/build/html_art_runner"
SHADOW_ART="$here/build/html_art_runner" python3 "$MPC_VST/tools/gen_vst.py" "$here/vst.json"

cd "$here"
patch --batch -o build/vst2_wrap.c "$MPC_VST/wrapper/vst2_wrap.c" < tools/force-wrapper.patch
sources=(
  src/setbfree_engine.c
  src/dsp/src/midi.c src/dsp/src/cfgParser.c src/dsp/src/program.c
  src/dsp/src/vibrato.c src/dsp/src/state.c src/dsp/src/tonegen.c
  src/dsp/src/pgmParser.c src/dsp/src/memstream.c src/dsp/src/midnam.c
  src/dsp/b_whirl/eqcomp.c src/dsp/b_whirl/whirl.c
  src/dsp/b_overdrive/overdrive.c src/dsp/b_reverb/reverb.c
  build/vst2_wrap.c
)
common=(
  -O2 -Wall -Wextra -Wno-unused-parameter -fPIC -shared
  -fvisibility=hidden -std=gnu11 -DLV2SYNTH -DHAVE_MEMSTREAM
  -I"$here/build" -I"$MPC_VST/wrapper" -Isrc/dsp/src -Isrc/dsp/b_overdrive
  -Isrc/dsp/b_reverb -Isrc/dsp/b_whirl
  "${sources[@]}" -lm -Wl,--no-undefined
)
"$cc" "${common[@]}" -o build/setbfree.so
"$strip" build/setbfree.so
# A shared Zig cache can retain an older params.h from another port using
# relative -Ibuild. Reject a wrapper that lacks the last skin binding.
last_key=$(tail -n1 params.lock | tr -d '\r')
grep -aFq "$last_key" build/setbfree.so || { echo "Stale VST parameter table: missing $last_key" >&2; exit 1; }

echo "-- exported --"
arm-linux-gnueabihf-readelf --dyn-syms -W build/setbfree.so | \
  awk '$5 == "GLOBAL" && $7 != "UND" {print $8}'
echo "-- needed --"
arm-linux-gnueabihf-readelf -d build/setbfree.so | grep NEEDED || true
echo "-- highest glibc --"
arm-linux-gnueabihf-readelf -V build/setbfree.so | \
  grep -o 'GLIBC_[0-9.]*' | sort -uV | tail -1
md5sum build/setbfree.so

if [[ -n "${ARM64_ZIG:-}" ]]; then
  mkdir -p build/aarch64
  so64=build/aarch64/setbfree.so
  "$ARM64_ZIG" cc -target aarch64-linux-gnu.2.31 -s "${common[@]}" -pthread -o "$so64"
  grep -aFq "$last_key" "$so64"
  readelf -h "$so64" | grep 'Machine:.*AArch64'
  readelf -W --dyn-syms "$so64" | grep 'GLOBAL.*VSTPluginMain$'
fi
