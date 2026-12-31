"""Builds the RFXtrx433XL firmware.

  python build.py           build/rf32-rfxtrx433xl.hex: RFXtrx protocol on the USB port (Home Assistant...)
  python build.py console   build/console/rf32-rfxtrx433xl-console.hex: text console, for the bring-up
  python build.py clean

Needs MPLAB XC-DSC (v4.00 or later, C++) and the PIC24F-GA-GB device pack. Default paths (Windows / Linux):
  XC_DSC_DIR   C:/Microchip/xc-dsc/v4.00                          /opt/microchip/xc-dsc/v4.00
  PIC24_DFP    C:/Microchip/packs/PIC24F-GA-GB_DFP/1.11.479/xc16  /opt/microchip/packs/PIC24F-GA-GB_DFP/1.11.479/xc16
"""

import os
import shutil
import subprocess
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT / "tools"))
from version import version  # noqa: E402
SRC = ROOT / "src"
BUILD = HERE / "build"
NAME = "rf32-rfxtrx433xl"
CPU = "24FJ128GA202"

MICROCHIP = "C:/Microchip" if os.name == "nt" else "/opt/microchip"
EXE = ".exe" if os.name == "nt" else ""
XC_DSC = Path(os.environ.get("XC_DSC_DIR", f"{MICROCHIP}/xc-dsc/v4.00")) / "bin"
DFP = Path(os.environ.get("PIC24_DFP", f"{MICROCHIP}/packs/PIC24F-GA-GB_DFP/1.11.479/xc16"))

# Library files used on this board: no CC1101, no packet protocol.
LIBRARY = [
    "rf32/core/message.cpp",
    "rf32/core/message_json.cpp",
    "rf32/bridge/rfxtrx.cpp",
    "rf32/hub.cpp",
    "rf32/radio/pulse_io_radio.cpp",
    "rf32/radio/th71221.cpp",
    "rf32/platform/pic24/pins.cpp",
    "rf32/platform/pic24/program_flash.cpp",
    "rf32/platform/pic24/pulse_io.cpp",
    "rf32/platform/pic24/system.cpp",
    "rf32/platform/pic24/uart.cpp",
    "rf32/protocols/ambient_f007th.cpp",
    "rf32/protocols/arc.cpp",
    "rf32/protocols/blyss.cpp",
    "rf32/protocols/byron_sx.cpp",
    "rf32/protocols/chacon_dio.cpp",
    "rf32/protocols/chacon_emw200.cpp",
    "rf32/protocols/dooya.cpp",
    "rf32/protocols/elro_ab400d.cpp",
    "rf32/protocols/energenie5.cpp",
    "rf32/protocols/energenie_ener002.cpp",
    "rf32/protocols/fine_offset_wh2.cpp",
    "rf32/protocols/hideki.cpp",
    "rf32/protocols/homeeasy_eu.cpp",
    "rf32/protocols/kambrook.cpp",
    "rf32/protocols/impuls.cpp",
    "rf32/protocols/lacrosse_tx.cpp",
    "rf32/protocols/lacrosse_tx141.cpp",
    "rf32/protocols/lightwave_rf.cpp",
    "rf32/protocols/livolo.cpp",
    "rf32/protocols/maverick_et73x.cpp",
    "rf32/protocols/nexus.cpp",
    "rf32/protocols/oregon.cpp",
    "rf32/protocols/oregon_v1.cpp",
    "rf32/protocols/pt2262.cpp",
    "rf32/protocols/pulse_distance_sensor.cpp",
    "rf32/protocols/pulse_width_sensor.cpp",
    "rf32/protocols/rising_sun.cpp",
    "rf32/protocols/rs8706w.cpp",
    "rf32/protocols/seamaid.cpp",
    "rf32/protocols/select_plus.cpp",
    "rf32/protocols/somfy_rts.cpp",
    "rf32/protocols/wt450.cpp",
    "rf32/protocols/x10.cpp",
    "rf32/protocols/x10_security.cpp",
    "rf32/core/settings.cpp",
]

COMMON = [f"-mcpu={CPU}", f"-mdfp={DFP}", "-fno-short-double"]
CXXFLAGS = COMMON + [
    "-std=c++17", "-Os", "-ffunction-sections", "-fdata-sections", "-fno-exceptions", "-fno-rtti",
    "-fno-threadsafe-statics", "-mlarge-code", "-Wall", "-Wextra", f"-I{SRC}",
]


def ldflags(build, name):
    return COMMON + [
        "-T", str(DFP / "support/PIC24F/gld" / f"p{CPU}.gld"),
        f"-Wl,--gc-sections,--heap=0,--stack=1024,-Map={build / (name + '.map')},--report-mem",
    ]


def run(command):
    result = subprocess.run([str(c) for c in command], capture_output=True, text=True)
    output = (result.stdout + result.stderr).strip()
    if output:
        print(output)
    if result.returncode != 0:
        sys.exit(result.returncode)


def main():
    argument = sys.argv[1] if len(sys.argv) > 1 else ""
    if argument == "clean":
        shutil.rmtree(BUILD, ignore_errors=True)
        return
    if argument not in ("", "console"):
        sys.exit(__doc__)
    console = argument == "console"
    build = BUILD / "console" if console else BUILD
    name = NAME + "-console" if console else NAME
    defines = [f"-I{build}"] + (["-DRF32_TEXT_CONSOLE"] if console else [])
    build.mkdir(parents=True, exist_ok=True)
    # A header rather than -DRF32_VERSION="...": the compiler driver drops the quotes on Windows
    (build / "rf32_version.h").write_text(f'#define RF32_VERSION "{version()}"\n')
    print(f"rf32 {version()}")
    sources = [SRC / f for f in LIBRARY] + [HERE / "main.cpp"]
    objects = []
    for source in sources:
        obj = build / (source.stem + ".o")
        print(f"CXX {source.relative_to(ROOT)}")
        run([XC_DSC / f"xc-dsc-g++{EXE}", *CXXFLAGS, *defines, "-c", source, "-o", obj])
        objects.append(obj)
    elf = build / (name + ".elf")
    print(f"LD  {elf.name}")
    run([XC_DSC / f"xc-dsc-g++{EXE}", *ldflags(build, name), *objects, "-o", elf])
    run([XC_DSC / f"xc-dsc-bin2hex{EXE}", elf, f"-mdfp={DFP}"])
    print(f"OK  {elf.with_suffix('.hex')}")


if __name__ == "__main__":
    main()
