"""Install the two-slot Wi-Fi firmware once over USB, preserving preferences and messages."""
from pathlib import Path
import glob
import json
import os
import plistlib
import re
import subprocess
import time

import serial

project = Path(__file__).resolve().parents[1]
workspace = project.parents[1]
build = workspace / "work/build-ota"
source = project / "firmware/ForInes/ForInes.ino"
image = build / "ForInes.ino.bin"
if not image.exists() or source.stat().st_mtime > image.stat().st_mtime:
    raise SystemExit("Build the firmware first.")
if image.stat().st_size > 0x180000:
    raise SystemExit("The firmware is too large for its OTA slot.")
ports = glob.glob("/dev/cu.usbserial*")
if len(ports) != 1:
    raise SystemExit("Connect just the Para Inés board to this Mac by USB.")
port = ports[0]
target = f"gui/{os.getuid()}"
job = target + "/local.ines-display.usb"
plist = project / ".runtime/local.ines-display.usb.plist"
live_bridge = subprocess.run(["launchctl", "print", job], stdout=subprocess.DEVNULL,
                             stderr=subprocess.DEVNULL).returncode == 0
flasher = workspace / "work/arduino/data/packages/esp32/tools/esptool_py/5.3.1/esptool"
backup = project / ".runtime/before-wifi-updater.bin"
os.umask(0o077)
if live_bridge:
    subprocess.run(["launchctl", "bootout", job], check=True)
try:
    # Keep an existing recovery image instead of replacing it with a partial read.
    if not backup.exists():
        temporary = backup.with_suffix(".partial")
        subprocess.run([str(flasher), "--chip", "esp32", "--port", port, "--baud", "230400",
                        "read-flash", "0", "0x400000", str(temporary)], check=True)
        if temporary.stat().st_size != 0x400000:
            raise SystemExit("The recovery backup is incomplete.")
        temporary.replace(backup)
    expected = [("0x1000", build / "ForInes.ino.bootloader.bin"),
                ("0x8000", build / "ForInes.ino.partitions.bin"),
                ("0xe000", workspace / "work/arduino/data/packages/esp32/hardware/esp32/3.3.13/tools/partitions/boot_app0.bin"),
                ("0x10000", image)]
    command = [str(flasher), "--chip", "esp32", "--port", port, "--baud", "230400", "write-flash"]
    for address, filename in expected:
        if not filename.exists():
            raise SystemExit(f"Missing build component: {filename.name}")
        command += [address, str(filename)]
    try:
        subprocess.run(command, check=True)
    except subprocess.CalledProcessError:
        subprocess.run([str(flasher), "--chip", "esp32", "--port", port, "--baud", "115200",
                        "write-flash", "0", str(backup)], check=True)
        raise SystemExit("Installation failed. Restored the recovery backup.")
    relay, _ = (workspace / "outputs/Private sender link.txt").read_text().strip().split("#", 1)
    relay = relay.rstrip("/")
    secret = None
    for line in (project / ".dev.vars").read_text().splitlines():
        key, _, value = line.partition("=")
        if key == "DEVICE_TOKEN":
            secret = value.strip().strip('"')
    if not secret:
        raise SystemExit("Missing local device token.")
    with serial.Serial(port, 115200, timeout=0.25, exclusive=True, dsrdtr=False) as board:
        board.dtr = board.rts = False
        time.sleep(1.5)
        board.reset_input_buffer()
        board.write(f"RELAY\n{relay}\n{secret}\n".encode())
        until = time.monotonic() + 15
        while time.monotonic() < until:
            if board.readline().strip() == b"RELAY saved":
                break
        else:
            raise SystemExit("The display did not confirm its relay configuration.")
        access_file = project / ".runtime/site-access"
        if access_file.exists():
            access = json.loads(access_file.read_text())
            board.write(f"SITE ACCESS\n{access['token']}\n{access['origin']}\n".encode())
            until = time.monotonic() + 10
            while time.monotonic() < until:
                if board.readline().strip() == b"SITE ACCESS saved":
                    break
            else:
                raise SystemExit("The display did not save its private Site access.")
        board.write(b"DEVICE INFO\n")
        until = time.monotonic() + 10
        while time.monotonic() < until:
            line = board.readline().decode(errors="replace").strip()
            if line.startswith("DEVICE INFO "):
                print(line)
                break
        else:
            raise SystemExit("The display did not report its new firmware.")
    if plist.exists():
        settings = plistlib.loads(plist.read_bytes())
        arguments = settings["ProgramArguments"]
        arguments[arguments.index("--relay") + 1] = relay
        plist.write_bytes(plistlib.dumps(settings))
    print("Wi-Fi updater installed. Use Set up display Wi-Fi.command to save its network.")
finally:
    if live_bridge:
        subprocess.run(["launchctl", "bootstrap", target, str(plist)], check=False)
