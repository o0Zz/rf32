"""Prints the firmware version from git: the last vX.Y.Z tag, plus the number of commits since it.

  v1.0.0      on the tagged commit
  v1.0.0+12   12 commits after the tag
  v0.0.0+0    no tag, or no git

Used by projects/esp32/CMakeLists.txt (PROJECT_VER), projects/RFXCOMProXL1/build.py and the CI.
"""

import re
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def version():
    try:
        described = subprocess.run(
            ["git", "describe", "--tags", "--long", "--match", "v[0-9]*"],
            cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
    except (OSError, subprocess.CalledProcessError):
        return "v0.0.0+0"
    match = re.fullmatch(r"(v\d+\.\d+\.\d+)-(\d+)-g[0-9a-f]+", described)
    if not match:
        return "v0.0.0+0"
    tag, commits = match.group(1), int(match.group(2))
    return tag if commits == 0 else f"{tag}+{commits}"


if __name__ == "__main__":
    sys.stdout.write(version() + "\n")
