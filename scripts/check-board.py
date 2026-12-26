#!/usr/bin/env python3
"""Validate the offline T70 Pro G3D1 board description without accessing hardware."""
import argparse
import hashlib
from pathlib import Path
import subprocess

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("dtb", nargs="?", type=Path,
                    default=Path.home() / "out/t70pro-xnu/stock-fdt/effective.dtb")
dtb = parser.parse_args().dtb
if hashlib.sha256(dtb.read_bytes()).hexdigest() != "a3dd45e28ee284f1995374091eca9634f68c88dfddc5ecd27a37cdcc877dd391":
    raise SystemExit("Unexpected DTB. Check the G3D1 firmware revision before proceeding.")


def get(node, key, kind="u"):
    value = subprocess.check_output(["fdtget", "-t", kind, dtb, node, key], text=True).strip()
    return value if kind == "s" else tuple(map(int, value.split()))


bus = "/soc/i2c@11e00000"
panel = bus + "/himax_ts@48"
gpio, = get("/soc/pinctrl", "phandle")
for path, key, expected in [
    ("/", "compatible", "mediatek,MT6789"),
    (bus, "compatible", "mediatek,mt6983-i2c"),
    (bus, "reg", (0, 0x11e00000, 0, 0x1000, 0, 0x10217080, 0, 0x80)),
    (bus, "clock-frequency", (400000,)),
    (panel, "compatible", "himax,hxcommon"),
    (panel, "status", "okay"),
    (panel, "reg", (0x48,)),
    (panel, "interrupt-parent", (gpio,)),
    (panel, "interrupts", (9, 2, 9, 0)),
    (panel, "himax,irq-gpio", (gpio, 9, 0)),
    (panel, "himax,rst-gpio", (gpio, 152, 0)),
    (panel, "himax,panel-coords", (0, 1400, 0, 2240)),
    (panel, "himax,display-coords", (0, 1400, 0, 2240)),
]:
    if get(path, key, "s" if isinstance(expected, str) else "u") != expected:
        raise SystemExit(f"Incorrect {path} {key}")
print("PASS: T70 Pro G3D1 MT6789, I2C 400 kHz / 0x48, IRQ 9, reset 152, panel 1400 x 2240")
