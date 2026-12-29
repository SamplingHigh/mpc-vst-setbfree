# Source for the binary release

Release 0.5.1 repackages the published 0.5.0 binaries and skins unchanged.
The installer templates and VST2 metadata generator come from Open MPC
commit f69143e3d64e1c068ddd41d76bf63bda6e2bea8b. See RELEASING.md at tag v0.5.1
for packaging instructions. The corresponding plugin source is at:

<https://github.com/SamplingHigh/mpc-vst-setbfree/tree/v0.5.0>

The generic MPC VST2 wrapper compiled into the plugin and the skin-generation
tools are in the public Open MPC `mpc-vst-plugins` repository. For the published
0.5.0 packages, use commit
`9e7c0010789d8728f1f6fe3e96d2098a530080a7`:

<https://github.com/open-mpc/mpc-vst-plugins/tree/9e7c0010789d8728f1f6fe3e96d2098a530080a7>

The build applies `tools/force-wrapper.patch` to a local wrapper copy.
For AArch64, also apply the Gen2 build changes from commit a7d9013. The
reproduction commands are in `RELEASING.md`.

The port and combined binary are licensed under GPL-2.0-or-later. See
`LICENSE`, `THIRD_PARTY_NOTICES.md`, and `src/VENDORED.md`.
