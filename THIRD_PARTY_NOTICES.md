# Third-party notices

## setBfree

- Upstream project: <https://github.com/pantherb/setBfree>
- Vendored commit: `2f41983b5b535bda9b1b1db38a06da29d50ff557`
- Vendored location: `src/dsp`
- Licence: GNU General Public License, version 2 or any later version

The original copyright and licence notices in the vendored files are retained.
JACK/ALSA standalone entry points that the MPC plugin does not use were omitted;
the local tonewheel DSP changes, omissions and the MPC
adapter boundary are documented in [`src/VENDORED.md`](src/VENDORED.md).

## MPC porting kit

The build and skin generation use the MIT-licensed
[Open MPC porting kit](https://github.com/open-mpc/mpc-vst-plugins)
porting kit. The generic VST2 wrapper from that project is compiled into the
plugin. Release 0.5.0 uses Open MPC commit
`9e7c0010789d8728f1f6fe3e96d2098a530080a7`. Releases 0.1.11 and 0.1.12 used
the earlier `setbfree-drawbar-support` work at commit
`66eca176028b5fd63622dd7769451d5e28eb11a1`.

The ARM build patches the wrapper for Force button presses, Q-Link steps
and registration indicators. See `tools/force-wrapper.patch`.

MIT License

Copyright (c) 2026 sd88me

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.

Third-party files in this repository keep their own licences and are not
relicensed by this file: tools/vendor/ (each folder has its own LICENSE),
tools/html_art/fonts/ (SIL Open Font License, see OFL.txt), and any file whose
header names another licence. Plugins listed in the catalog are separate
projects with their own licences.

## Adventure Kid Waveforms

The ten `bw_*` banks use 453 single cycles from Kristoffer Ekstrand's
[AKWF collection](https://www.adventurekid.se/akrt/waveforms/adventure-kid-waveforms/),
dedicated to the public domain by the author. The packer resamples each
cycle to 2048 points for the tone generator.
