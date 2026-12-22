"""Compile the ESP32 sketch's navigation paths on the host without flashing a device."""

import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory

tests = Path(__file__).resolve().parent
sketch = (tests.parent / "firmware/ForInes/ForInes.ino").read_text()


def section(start, end):
    first = sketch.index(start)
    return sketch[first:sketch.index(end, first)]


# Use the actual handlers so that changes to hit boxes, gesture priority and
# page arithmetic run through the same interactions as the firmware.
paths = [
    ("int gridPage =", "uint32_t lastInteraction"),
    ("bool isGalleryActive()", "int reunionPillY()"),
    ("void padButton(", "void replyButton()"),
    ("bool homeWifiVisible =", "bool drawPhotoPixels("),
    ("void showGrid(", "void updateHourglass()"),
    ("void handleGesture(", "void finishHeart("),
]

with TemporaryDirectory() as temp:
    root = Path(temp)
    (root / "navigation.inc").write_text("\n".join(section(*p) for p in paths))
    exe = root / "display"
    subprocess.run([
        os.environ.get("CXX", "clang++"), "-std=c++17", "-fsanitize=address,undefined",
        "-I", root, tests / "display.cpp", "-o", exe,
    ], check=True)
    subprocess.run([exe], check=True)
