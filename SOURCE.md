# Source for the binary release

The complete corresponding source for release 0.5.0 is the `v0.5.0` tag:

<https://github.com/SamplingHigh/mpc-vst-setbfree/tree/v0.5.0>

The generic MPC VST2 wrapper compiled into the plugin and the skin-generation
tools are in the public Open MPC `mpc-vst-plugins` repository. The build and
release workflow are pinned to commit
`9e7c0010789d8728f1f6fe3e96d2098a530080a7`:

<https://github.com/open-mpc/mpc-vst-plugins/tree/9e7c0010789d8728f1f6fe3e96d2098a530080a7>

The build applies `tools/force-wrapper.patch` to a local wrapper copy.
Release 0.5.0 targets ARMv7 first-generation MPC devices and Force. Its
reproduction commands are in `RELEASING.md`.

The port and combined binary are licensed under GPL-2.0-or-later. See
`LICENSE`, `THIRD_PARTY_NOTICES.md`, and `src/VENDORED.md`.
