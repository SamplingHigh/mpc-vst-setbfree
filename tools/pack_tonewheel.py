# SPDX-License-Identifier: GPL-2.0-or-later
"""Pack the published AKWF cycles for an MPC build. Run from the port root."""
import json
import math
import os
import struct
import wave
from pathlib import Path

os.chdir(Path(__file__).resolve().parents[1])
root = Path("assets")
tables = sorted((p for p in (root / "WAVETABLES").iterdir() if p.is_dir() and p.name.startswith("bw_")),
                key=lambda p: p.name.upper())
groups = [sorted(d.glob("*.wav"), key=lambda p: p.name.upper()) for d in tables]
if [len(group) for group in groups] != [73, 45, 4, 36, 50, 52, 16, 100, 52, 25]:
    raise ValueError("Expected 453 AKWF cycles across 10 banks")

# Fixed indices are part of the project format. Never silently shift a saved sound.
table_names = [p.name for p in tables]
manifest = json.loads(Path("params.json").read_text(encoding="utf-8-sig"))
options = {p["key"]: p.get("options") for p in manifest["params"]}
if options["tw_table"] != table_names:
    raise ValueError("WAV folders differ from the parameter list. Check the order before packing.")

size = 2048


def cycle(path):
    with wave.open(str(path), "rb") as wav:
        count = wav.getnframes()
        width = wav.getsampwidth()
        channels = wav.getnchannels()
        if not 2 <= count <= 2048 or not 1 <= width <= 4:
            raise ValueError(f"{path}: expected one PCM cycle")
        data = wav.readframes(count)
    if len(data) != count * channels * width:
        raise ValueError(f"{path}: short read")
    values = []
    for pos in range(0, len(data), width * channels):
        total = 0
        for c in range(channels):
            k = pos + c * width
            total += data[k] - 128 if width == 1 else int.from_bytes(data[k:k+width], "little", signed=True)
        values.append(total / (channels * (1 << (width * 8 - 1))))
    for i in range(size):
        j, r = divmod(i * count, size)
        yield values[j] + (values[(j+1) % count] - values[j]) * (r / size)

out = Path("build")
out.mkdir(exist_ok=True)
stamp = out / "tonewheel_data.h"
binary = out / "tonewheel.bin"
files = [p for group in groups for p in group]
expected_bytes = len(files) * size * 2
if stamp.exists() and binary.exists() and binary.stat().st_size == expected_bytes:
    if all(p.stat().st_mtime_ns < stamp.stat().st_mtime_ns for p in
           [Path(__file__), Path("params.json"), *tables, *files]):
        print(f"Using {len(groups)} tables, {len(files)} cycles")
        raise SystemExit(0)
offsets = [0]
pcm = struct.Struct(f"<{size}h")
def encode(samples):
    return pcm.pack(*(max(-32768, min(32767, round(x * 32768))) for x in samples))

# Replace the previous file only once every frame has been validated.
profiles = []
basis = [[trig(2 * math.pi * h * j / size) for j in range(size)]
         for h in range(1, 6) for trig in (math.cos, math.sin)]
with (out / "tonewheel.bin.tmp").open("wb") as stream:
    for frames in groups:
        for path in frames:
            data = encode(cycle(path))
            stream.write(data)
            samples = pcm.unpack(data)
            # Raw projections are linear in the scan position. Normalize
            # only after blending so phase cancellation is preserved.
            coeffs = [sum(x * y for x, y in zip(samples, row)) / (size * 16384)
                      for row in basis]
            profiles.append("    {" + ", ".join(f"{v:.16e}" for v in coeffs) + "},")
        offsets.append(offsets[-1] + len(frames))
(out / "tonewheel.bin.tmp").replace(out / "tonewheel.bin")
stamp.write_text(f"""
#define TW_LENGTH {size}
#define TW_TABLES {len(groups)}
static const unsigned tw_first[] = {{{', '.join(map(str,offsets))}}};
extern const int16_t tw_pcm[{offsets[-1]}][TW_LENGTH];
static const double tw_profile[][10] = {{
{chr(10).join(profiles)}
}};
__asm__(".pushsection .rodata\\n.balign 16\\n.hidden tw_pcm\\ntw_pcm:\\n"
        ".incbin \\"build/tonewheel.bin\\"\\n.popsection\\n");
""")
print(f"{len(groups)} tables, {offsets[-1]} cycles")
