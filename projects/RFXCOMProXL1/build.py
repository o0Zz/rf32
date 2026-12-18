"""Builds the RFXtrx433XL firmware: build/rf32-rfxtrx433xl.hex.

Needs MPLAB XC-DSC (v4.00 or later, C++) and the PIC24F-GA-GB device pack. Default paths:
  XC_DSC_DIR   C:/Microchip/xc-dsc/v4.00
  PIC24_DFP    C:/Microchip/packs/PIC24F-GA-GB_DFP/1.11.479/xc16
Usage: python build.py [clean]
"""

import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
SRC = ROOT / "src"
BUILD = HERE / "build"
NAME = "rf32-rfxtrx433xl"
CPU = "24FJ128GA202"

XC_DSC = Path(os.environ.get("XC_DSC_DIR", "C:/Microchip/xc-dsc/v4.00")) / "bin"
DFP = Path(os.environ.get("PIC24_DFP", "C:/Microchip/packs/PIC24F-GA-GB_DFP/1.11.479/xc16"))

# Library files used on this board: no CC1101, no packet protocol, no flash settings yet.
LIBRARY = [
    "rf32/core/message.cpp",
    "rf32/core/message_json.cpp",
    "rf32/hub.cpp",
    "rf32/radio/pulse_io_radio.cpp",
    "rf32/radio/th71221.cpp",
    "rf32/platform/pic24/pins.cpp",
    "rf32/platform/pic24/pulse_io.cpp",
    "rf32/platform/pic24/system.cpp",
    "rf32/platform/pic24/uart.cpp",
    "rf32/protocols/arc.cpp",
    "rf32/protocols/chacon_dio.cpp",
    "rf32/protocols/digoo_r8h.cpp",
    "rf32/protocols/oregon.cpp",
    "rf32/protocols/pt2262.cpp",
    "rf32/protocols/pulse_distance_sensor.cpp",
    "rf32/protocols/rs8706w.cpp",
    "rf32/protocols/seamaid.cpp",
    "rf32/protocols/somfy_rts.cpp",
    "rf32/core/settings.cpp",
]

COMMON = [f"-mcpu={CPU}", f"-mdfp={DFP}", "-fno-short-double"]
CXXFLAGS = COMMON + [
    "-std=c++17", "-Os", "-ffunction-sections", "-fdata-sections", "-fno-exceptions", "-fno-rtti",
    "-fno-threadsafe-statics", "-mlarge-code", "-Wall", "-Wextra", f"-I{SRC}",
]
LDFLAGS = COMMON + [
    "-T", str(DFP / "support/PIC24F/gld" / f"p{CPU}.gld"),
    f"-Wl,--gc-sections,--heap=0,--stack=1024,-Map={BUILD / (NAME + '.map')},--report-mem",
]


def run(command):
    result = subprocess.run([str(c) for c in command], capture_output=True, text=True)
    output = (result.stdout + result.stderr).strip()
    if output:
        print(output)
    if result.returncode != 0:
        sys.exit(result.returncode)


def main():
    if len(sys.argv) > 1 and sys.argv[1] == "clean":
        shutil.rmtree(BUILD, ignore_errors=True)
        return
    BUILD.mkdir(exist_ok=True)
    sources = [SRC / f for f in LIBRARY] + [HERE / "main.cpp"]
    objects = []
    for source in sources:
        obj = BUILD / (source.stem + ".o")
        print(f"CXX {source.relative_to(ROOT)}")
        run([XC_DSC / "xc-dsc-g++.exe", *CXXFLAGS, "-c", source, "-o", obj])
        objects.append(obj)
    elf = BUILD / (NAME + ".elf")
    print(f"LD  {elf.name}")
    run([XC_DSC / "xc-dsc-g++.exe", *LDFLAGS, *objects, "-o", elf])
    run([XC_DSC / "xc-dsc-bin2hex.exe", elf, f"-mdfp={DFP}"])
    print(f"OK  {elf.with_suffix('.hex')}")


if __name__ == "__main__":
    main()
