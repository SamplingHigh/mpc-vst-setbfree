# Releasing

The release workflow pins the Open MPC porting kit to:

`open-mpc/mpc-vst-plugins@f69143e3d64e1c068ddd41d76bf63bda6e2bea8b`

The same revision is present in both `uses:` and `tools_ref:` in
`.github/workflows/release.yml`. The release deliberately does not use
`retire`: the old and new names differ only by case, and the Force's exFAT
volume resolves them to the same folder. The reusable workflow runs the host
test, packages ARMv7 and AArch64 separately and combines both builds in the
MPC OS 3.10.1+ SDK zip.

Start with a dry run. Download the artifacts into `dist/` and check each
installer with the pinned kit. The smoke test uses a temporary folder.

```sh
for zip in dist/*-mpc-armv7.zip dist/*-mpc-aarch64.zip; do
  python3 "$MPC_VST/tools/catalog_check.py" --catalog "$zip" || exit 1
  python3 "$MPC_VST/tools/install_smoke.py" "$zip" || exit 1
done
```

Expect zero warnings for both installers. Verify that the SDK folder's
`plugin.json` declares `"format": "vst2"` and names both `file32` and `file64`.

The SDK is used unmodified on disk. `tools/force-wrapper.patch` adapts a
build-local copy for touchscreen navigation, Q-Link steps and registration
indicators. The host test also exercises this patched copy. Run both the test
and the ARM build from a clean checkout with all ten wavetable banks.

## GitHub Actions release

Run **Release VST** with a new, unpublished version matching the plugin
metadata. A dry run only builds artifacts. A normal run creates or updates
the draft release for that version.

Before publishing the draft:

1. Inspect every generated skin preview.
2. Install the exact ARMv7 artifact on a Force and test audio, every page,
   touchscreen control, Q-Links, Data Wheel, project save and project reload.
3. Confirm `tested.json` records the tested device and firmware.
4. Publish the draft release to create the corresponding version tag.

The Zig build also produces `build/aarch64/setbfree.so` for Gen2. Check both
architectures with the porting kit's catalog checker. A QEMU test qualifies
the Gen2 binary for experimental distribution only. Add a Gen2 device record
to `tested.json` after testing on physical hardware.

## 0.5.3 key-click and metadata consistency release

The release contains the runtime key-click envelope refresh and atomic control
flag, plus the corrected pedal drawbar defaults in `module.json`. It keeps the
0.5.2 realtime leakage behavior and benchmark result.

## 0.5.2 realtime leakage release

The Force Gen1 benchmark for this release is `WARN`, with a Q-Link-sweep p99
of 32.1% and a worst block of 47.6%. The catalog maps this result to its
medium CPU label. The release includes the realtime leakage ramps and the
shared tonewheel-cycle optimization.

## 0.5.1 packaging-only release

Use the verified 0.5.0 ARMv7 and AArch64 installer zips as inputs. For each
architecture, extract its own `portable/<skin>/` folder. Keep the original
`setbfree.so`, `Plugin Skins/` and `version.xml`. Use the original plugin
list entry, license extras and plugin ID. Run the pinned `tools/release.py`
with `--version 0.5.1` for both architectures, passing `--bench bench.txt` only
for ARMv7. Use `tools/sdk_zip.py` with the ARMv7 installer only because the
two original skins use different generated resource names. Compare every
binary and skin file against the original before publishing. The normal
workflow rebuilds the plugin, so use this procedure for 0.5.1 only.

## Reproduce the published 0.5.0 packages

Use the original Open MPC kit revision `9e7c0010789d8728f1f6fe3e96d2098a530080a7`
for 0.5.0. The AArch64 zip was added separately to the published tag. The
original SDK zip is ARMv7 only. To reproduce the separate Gen2 build, start
with a fresh clone and use the exact build scripts from commit `a7d9013`:

```sh
git switch --detach v0.5.0
git restore --source=a7d9013 -- build-cross.sh build-zig.sh vst.json
```

Run the Zig build below with the original 0.5.0 porting kit. It produces
`build/setbfree.so` (ARMv7) and `build/aarch64/setbfree.so` (Gen2).
For published v0.5.0, keep the ARMv7 and SDK assets intact. The catalog
detects `SetBfree-Organ-0.5.0-mpc-aarch64.zip` beside the ARMv7 asset.
Verify that both manifests have the same version, plugin ID and UID.

For Gen2, load the packaged binary in an AArch64 VST host under QEMU and
check MIDI, audio output, drawbar recall, bank wrap and scan endpoints.
Record the emulated result in the release notes. The generic installer
template includes a Live III test claim. Review that wording separately
from the plugin's own hardware results before publishing.

## Reproduce locally

From Linux or WSL with Zig 0.17.0 and ARM binutils installed:

```sh
MPC_VST=/path/to/mpc-vst-plugins \
ZIG=/path/to/zig \
./build-zig.sh

MPC_VST=/path/to/mpc-vst-plugins ./test.sh
```

The ARMv7 binary's highest required GLIBC symbol must remain no newer than the
catalog rules allow. Keep the existing `params.lock` prefix and append new keys at the end.
