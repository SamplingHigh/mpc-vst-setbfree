# Releasing

Release 0.5.0 is built and packaged with the Open MPC porting kit pinned to:

`open-mpc/mpc-vst-plugins@9e7c0010789d8728f1f6fe3e96d2098a530080a7`

The same revision is present in both `uses:` and `tools_ref:` in
`.github/workflows/release.yml`. The release deliberately does not use
`retire`: the old and new names differ only by case, and the Force's exFAT
volume resolves them to the same folder. The reusable workflow builds the ARMv7 plugin,
runs the host test, validates the package and creates a draft GitHub release.
It also produces the MPC OS 3.10.1 SDK-format folder zip.

The SDK is used unmodified on disk. `tools/force-wrapper.patch` adapts a
build-local copy for touchscreen navigation, Q-Link steps and registration
indicators. The host test also exercises this patched copy. Run both the test
and the ARM build from a clean checkout with all ten wavetable banks.

## GitHub Actions release

Run the **Release VST** workflow with version `0.5.0`. A dry run builds the
artifacts without creating a release; a normal run creates or updates draft tag
`v0.5.0`.

Before publishing the draft:

1. Inspect every generated skin preview.
2. Install the exact ARMv7 artifact on a Force and test audio, every page,
   touchscreen control, Q-Links, Data Wheel, project save and project reload.
3. Confirm `tested.json` records the tested device and firmware.
4. Publish the draft release. Publishing creates tag `v0.5.0`.

The Zig build also produces `build/aarch64/setbfree.so` for Gen2. Check both
architectures with the porting kit's catalog checker. A QEMU test qualifies
the Gen2 binary for experimental distribution only. Add a Gen2 device record
to `tested.json` after testing on physical hardware.

For 0.5.0 the AArch64 zip was added separately to the published tag. The
original SDK zip is ARMv7 only. To reproduce the Gen2 build from the tag,
use the build scripts on main with the pinned SDK and the 0.5.0 DSP sources.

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
