# SetBfree Organ for MPC OS

A native VST2 port of the [setBfree](https://github.com/pantherb/setBfree)
tonewheel organ engine for standalone Akai MPC devices and Force.
It runs in MPC's plugin host and has a native touchscreen skin.
Version 0.5.3 packages the Force (ARMv7) plugin and the experimental Gen2
build (AArch64) tested under QEMU. Physical Gen2 testing is pending.

![SetBfree Organ running on Akai Force](docs/images/setbfree-organ.png)

SetBfree Organ provides:

- upper and lower drawbars with traditional colour groups, plus 16', 8' and 4'
  pedal controls;
- touchscreen, Data Wheel and Q-Link control, including MPC's page-following
  KNOBS screen;
- a six-page UPPER, LOWER/PEDAL, TONEWHEEL, ORGAN, FX and SETTINGS touchscreen layout;
- percussion, per-manual vibrato/chorus, scanner, swell and manual-level
  controls;
- editable overdrive, reverb, Leslie motor, key-click and leakage parameters;
- switchable 91-wheel no-foldback, 82-wheel/9-note-foldback and
  91-wheel/12-note-foldback tone-generator models;
- switchable sustain-pedal or Leslie-speed pedal operation;
- one-keyboard operation with optional upper/lower or upper/lower/pedal splits;
- VST chunk state for project save and reload.

## 0.5.3 key-click and default consistency

The four key-click controls now update the short attack/release envelope tables
while the engine is running. Release click level now uses the click envelope
model exposed by the port, so attack level, release level and click-length
controls have an audible effect on newly played notes without rebuilding the
tonewheel routing or interrupting held notes.

The key-click envelope refresh flag is synchronized between the control and
audio sides, and the pedal drawbar defaults are consistent across the VST and
MPC module metadata.

## 0.5.2 realtime leakage

The four leakage controls now use smooth runtime gain ramps on held notes.
Changing compartment, transformer, terminal or wiring leakage no longer
rebuilds the tonewheel contact matrix or restarts held notes. The Force
benchmark reports `WARN` with a Q-Link-sweep p99 of 32.1% and a worst block
of 47.6%.

The installers use the current Open MPC templates and declare `"format": "vst2"`
in `plugin.json`.

## Features introduced in 0.5.0

### Drawbar memories

UPPER and LOWER each have **eight independent, rewritable registrations**.
Each slot holds the nine drawbars of that manual. Both manuals start at
slot 3 (`888000000`). Pull a drawbar down for more level (8), or push it
all the way in for silence (0).

- In **LEARN**, set the drawbars and tap a red number to store or overwrite it.
- In **ANIM**, tap a number to recall it. The selected slot has a white outline.
  Each manual has its own **ANIM TIME** from 0 to 1,000 ms (default 250 ms).
  Zero recalls instantly. Tap another slot during a transition to start from
  the current positions, or move a drawbar to take over manually.
- Saving the project stores both banks, recall modes, transition times and
  drawbar positions. Lower slots affect the lower manual only.

### TONEWHEEL

The new third page shapes the generator before the drawbars. Start with
**ORIG SINE**, move **MIXER** towards **WAVETABLE**, and use **PREV/NEXT**
to choose one of 10 banks (453 cycles). **SCAN** continuously blends neighbouring cycles.
The waveform display previews one cycle before drawbar summing.

**H2, H3, H4 and H5** adjust the second through fifth harmonics from
−0.30 to +0.30. At the sine end they add or subtract sine partials. At the
wavetable end they follow the measured amplitude and phase of those partials
in the scanned cycle. A missing partial has little or no effect there.
The mixer blends the two responses. Scanning, changing banks and turning
these four knobs are smoothed while notes are held.

The eight TONEWHEEL Q-Links control H2–H5, MIXER, PREV, SCAN and NEXT
in that order. With the sustain pedal assigned to Leslie speed, the UPPER
rotary selector follows pedal changes.

The release starts with **bw_squ**, scan at zero and the mixer fully
on the sine side. The ten banks cover blends, distortion, basic shapes,
raw waves, saws, rounded saws, sine harmonics, squares, rounded squares
and triangles.

## Screens

![Upper drawbars and performance controls](docs/images/setbfree-organ-01-upper.png)

![Lower and pedal drawbars](docs/images/setbfree-organ-02-lower_pedal.png)

![Tonewheel harmonics, waveform and wavetable scan](docs/images/setbfree-organ-03-tonewheel.png)

![Percussion, scanner and manual controls](docs/images/setbfree-organ-04-organ.png)

![Overdrive and reverb controls](docs/images/setbfree-organ-05-fx.png)

![Leslie, key-click and leakage settings](docs/images/setbfree-organ-06-settings.png)

Every incoming channel-voice message is routed to setBfree's upper-manual MIDI
channel. With split mode disabled, the whole keyboard drives the upper manual.
The two split modes use setBfree's native channel-A key map. MIDI note ranges in
the engine are upper/lower C2-C7 (36-96) and pedal C1-C3 (24-49).

All four leakage controls use smooth gain ramps on held notes. The three
generator models share one bank of wheels and switch between precomputed
contact maps, so changing the foldback also preserves held notes.

## Install

Download the package for the device from the GitHub release and follow its
included `INSTALL.md`:

- [`SetBfree-Organ-0.5.2-mpc-aarch64.zip`](https://github.com/SamplingHigh/mpc-vst-setbfree/releases/download/v0.5.2/SetBfree-Organ-0.5.2-mpc-aarch64.zip):
  experimental **Gen2** build for 64-bit MPC hardware. Open MPC lists this
  installer for MPC OS 3.10 or earlier. Follow the enclosed `INSTALL.md` and
  choose the Synths folder configured on your device. The installer uses SSH
  with root access and stops MPC, so save your project first.
  The ARM64 host test under QEMU covers MIDI, audio rendering, registration
  recall and wavetable navigation. Touch, Q-Links and real-time performance
  still need a physical Gen2 check.
- [`SetBfree-Organ-0.5.2-mpc-armv7.zip`](https://github.com/SamplingHigh/mpc-vst-setbfree/releases/download/v0.5.2/SetBfree-Organ-0.5.2-mpc-armv7.zip): scripted installer for Force and
  first-generation MPCs;
- [`SetBfree-Organ-0.5.2-mpc-sdk.zip`](https://github.com/SamplingHigh/mpc-vst-setbfree/releases/download/v0.5.2/SetBfree-Organ-0.5.2-mpc-sdk.zip): MPC OS 3.10.1 folder format for Force
  and first-generation MPCs. Unzip it and copy the plugin folder into a drive's
  `VST2 Plugins` directory.

The SDK-format package needs no root access on MPC OS 3.10.1. The scripted
ARMv7 installer also supports the earlier `Synths` layout and restarts the MPC
application. Release 0.5.0 preserves the plugin UID and the existing parameter
indices. New controls are appended. Back up projects before upgrading.
The 0.5.2 SDK zip contains the 32-bit plugin only.

**Gen2 test status:** The Live III test mentioned in the generic installer
instructions refers to the installation method. The Gen2 plugin binary
has only been tested under QEMU on AArch64. See the [release guide](RELEASING.md)
for the build and verification steps.

## Build and test

The build uses the public
[mpc-vst-plugins](https://github.com/open-mpc/mpc-vst-plugins) porting kit. Clone
both repositories, check out the tested porting-kit revision, then point
`MPC_VST` at the kit:

```sh
git clone https://github.com/open-mpc/mpc-vst-plugins.git
git -C mpc-vst-plugins checkout f69143e3d64e1c068ddd41d76bf63bda6e2bea8b
git clone https://github.com/SamplingHigh/mpc-vst-setbfree.git
cd mpc-vst-setbfree
MPC_VST=../mpc-vst-plugins ./test.sh
MPC_VST=../mpc-vst-plugins ./build-cross.sh
```

The cross build uses `arm-linux-gnueabihf-gcc`, Python 3 and `patch`.
HTML skin artwork also needs Python, Pillow and Playwright Chromium; set
`HTML_ART_PY` when that Python interpreter is outside the default path.

For a catalog-compatible build without Docker, install Zig and run:

```sh
MPC_VST=../mpc-vst-plugins ZIG=/path/to/zig ./build-zig.sh
```

For layout and artwork changes, `build-skin.sh` regenerates only the skin. On
Windows, `Update-SkinOnForce.bat` builds that skin, uploads only `Plugin Skins`
and restarts the MPC application without replacing the plugin binary. Set
`FORCE_HOST`, pass `-ForceHost` to the PowerShell script, or put the device
address in a local `.force-host` file.

The 0.5.0 ARMv7 binary targets ARM hard-float with glibc 2.31 compatibility.

## Source and licence

This complete port is distributed under **GPL-2.0-or-later**. The full licence
text is in [LICENSE](LICENSE).

The setBfree engine source is vendored under `src/dsp` from upstream commit
[`2f41983b5b535bda9b1b1db38a06da29d50ff557`](https://github.com/pantherb/setBfree/tree/2f41983b5b535bda9b1b1db38a06da29d50ff557).
Its original copyright and GPL notices are preserved. The MPC host adapter,
parameter definitions, skin sources and build scripts are included in this
repository, so the published source corresponds to the released binary. The ten AKWF banks
are from [Adventure Kid Waveforms](https://www.adventurekid.se/akrt/waveforms/adventure-kid-waveforms/)
by Kristoffer Ekstrand. The build packs 453 single cycles directly into the plugin.

See [THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md) and
[`src/VENDORED.md`](src/VENDORED.md) for provenance and the exact vendoring
changes. No Akai plugin code or artwork is included. Akai and MPC are trademarks
of their respective owners; this project is independent and unofficial.
