# SPDX-License-Identifier: GPL-3.0-or-later
"""Replay input timestamps in V1Emu and the pinned BrickEmuPy core."""
import importlib
import json
from pathlib import Path
import subprocess
import sys
import types
import xml.etree.ElementTree as ET

here = Path(__file__).resolve().parent
brick, rom = (Path(value).resolve() for value in sys.argv[1:])
cores = types.ModuleType("cores")
cores.__path__ = [str(brick / "cores")]
sys.modules["cores"] = cores
E0C6200 = importlib.import_module("cores.E0C6200").E0C6200
profile = json.loads((brick / "assets/DigimonV2J.brick").read_text())
profile["mask_options"]["rom_path"] = str(rom)

class DisconnectedToy:
    def register_pin_device(self, device):
        pass

    def emit_port(self, *args):
        pass

    def emit_audio(self, *args):
        pass

core = E0C6200(profile["mask_options"], profile["clock"], DisconnectedToy())
core.pin_handler("P2", 1, 1)  # Disconnected open-drain contact idles high.

face = ET.parse(brick / "assets/DigimonV2J.svg")
columns = {}
for element in face.iter():
    name = element.get("id", "")
    if name.startswith("col_"):
        columns[int(name[4:])] = [
            tuple(map(int, child.get("id").split("_"))) for child in element
        ]
pixels = [columns[x][15-y] for y in range(16) for x in range(32)]
icons = [(137, 3), (155, 3), (157, 3), (159, 3),
         (22, 0), (20, 0), (18, 0), (0, 0)]

def segments(vram, addresses):
    return "".join(str((vram[index] >> bit) & 1) for index, bit in addresses)

events = (here / "events.txt").read_text()
native = subprocess.run([here / "probe", rom], input=events, text=True,
                        capture_output=True, check=True)
sys.stderr.write(native.stderr)
cycles = 0
held = 0
print("time_us native_pc brick_pc native_clock brick_clock native_mode brick_mode dot_diffs icon_diffs")
for event, row in zip(events.splitlines(), native.stdout.splitlines(), strict=True):
    time, keys = map(int, event.split())
    while cycles * 1_000_000 < time * profile["clock"]:
        cycles += core.clock()
    state = core.examine()
    vram = core.get_VRAM()
    clock = "".join(f"{n:x}" for n in state["RAM0"][0x1A:0x20])
    mode = "".join(f"{n:x}" for n in state["RAM0"][9:11])
    _, pc, _, _, nclock, nmode, nicons, ndots = row.split()
    dots = sum(a != b for a, b in zip(ndots, segments(vram, pixels), strict=True))
    inds = sum(a != b for a, b in zip(nicons, segments(vram, icons), strict=True))
    print(time, pc, f"{core.pc():04x}", nclock, clock, nmode, mode, dots, inds)
    for mask in (1, 2, 4):
        if (held ^ keys) & mask:
            core.pin_handler("K0", mask, 0 if keys & mask else -1)
    held = keys
