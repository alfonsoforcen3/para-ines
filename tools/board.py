"""Provision or monitor the display over USB. Requires pyserial."""
import argparse
import getpass
import json
from pathlib import Path
import sys
import time
from urllib.error import HTTPError, URLError
from urllib.request import Request, build_opener, HTTPRedirectHandler
from urllib.parse import urlsplit

import serial

FRAME_SIZE = 153601
SLIDE_SIZE = 280 * 210 * 2
TITLE_SIZE = 300 * 44 * 2
GIF_FRAME_SIZE = 160 * 120 * 2
MAX_FRAME_SIZE = FRAME_SIZE + 5 + TITLE_SIZE + 2 * SLIDE_SIZE
LIGHT_MODES = {"auto", "off", "amber", "green", "red", "blink"}


def valid_frame(frame):
    if not FRAME_SIZE <= len(frame) <= MAX_FRAME_SIZE or frame[0] not in (0, 1):
        return False
    if len(frame) == FRAME_SIZE:
        return True
    flags = frame[FRAME_SIZE]
    if flags > 31 or (flags & 8 and not flags & 1):
        return False
    remaining = len(frame) - FRAME_SIZE - 5 - (TITLE_SIZE if flags & 8 else 0)
    size, low, high = (GIF_FRAME_SIZE, 1, 5) if flags & 4 else (SLIDE_SIZE, 0, 2)
    return low * size <= remaining <= high * size and remaining % size == 0


class NoRedirect(HTTPRedirectHandler):
    def redirect_request(self, *args, **kwargs):
        return None


def secret(path, key):
    for line in Path(path).read_text().splitlines():
        name, _, value = line.partition("=")
        if name == key:
            return value.strip().strip('"')
    raise SystemExit(f"{key} is missing from the secrets file.")


def run_bridge(board, relay, token):
    if not relay.startswith("https://"):
        raise SystemExit("Use the HTTPS relay address.")
    relay = relay.rstrip("/")
    opener = build_opener(NoRedirect())
    authorization = {"Authorization": f"Bearer {token}"}
    access_file = Path(__file__).resolve().parents[1] / ".runtime/site-access"
    if access_file.exists():
        access = json.loads(access_file.read_text())
        if relay == access["origin"]:
            authorization["OAI-Sites-Authorization"] = "Bearer " + access["token"]
    current = None
    pending = None
    opened = None
    heart = None
    sent_light_mode = None
    device_version = None
    next_device_report = 0
    device_timezone = None
    sent_timezone = None
    sent_reunion_at = None
    next_location_check = 0

    def wait_for(tags, timeout):
        nonlocal opened, heart, device_version, device_timezone
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            line = board.readline().decode(errors="replace").strip()
            if line and line not in {"NEXT", "SYNC END", "SYNC END pending"}:
                print(line, flush=True)
            if line == "RETRY":
                raise ValueError("The board rejected the transfer.")
            if line.startswith("HEART "):
                heart = line[6:]
            if line.startswith("OPENED "):
                opened = line[7:]
            if line.startswith("DEVICE VERSION para-ines/"):
                device_version = line[15:]
            if line.startswith("DEVICE TIMEZONE "):
                device_timezone = line[16:]
            if line in tags:
                return line
        raise TimeoutError("The board did not confirm the frame.")

    print("USB bridge running.", flush=True)
    while True:
        try:
            if time.monotonic() >= next_location_check:
                next_location_check = time.monotonic() + 300
                try:
                    with opener.open('https://ipwho.is/?fields=success,timezone.id', timeout=7) as response:
                        location = json.loads(response.read(513))
                    zone = location.get('timezone', {}).get('id', '')
                    if location.get('success') is True and 0 < len(zone) <= 64 and all(
                        c.isascii() and (c.isalnum() or c in '/_+-') for c in zone
                    ):
                        authorization['X-Device-Timezone'] = zone
                        next_location_check = time.monotonic() + 86400
                except (OSError, ValueError, KeyError):
                    pass
            board.write(f"SYNC {int(time.time())}\n".encode())
            wait_for({"SYNC END"}, 5)
            if device_version and time.monotonic() >= next_device_report:
                request = Request(
                    f"{relay}/api/device",
                    data=json.dumps({"version": device_version, "transport": "usb",
                                     "timezone": device_timezone, "error": ""}).encode(),
                    headers={**authorization, "Content-Type": "application/json"},
                )
                with opener.open(request, timeout=14):
                    next_device_report = time.monotonic() + 60
            headers = authorization.copy()
            if current:
                headers["If-None-Match"] = current
            request = Request(f"{relay}/api/frame", headers=headers)
            try:
                with opener.open(request, timeout=14) as response:
                    light_mode = response.headers.get("X-Light-Mode")
                    reunion_at = response.headers.get("X-Reunion-At")
                    timezone = (response.headers.get("X-Timezone"), response.headers.get("X-Timezone-Rule"))
                    etag = response.headers.get("ETag", "")
                    frame = response.read(MAX_FRAME_SIZE + 1) if response.status == 200 else None
            except HTTPError as error:
                if error.code != 304:
                    raise
                light_mode = error.headers.get("X-Light-Mode")
                reunion_at = error.headers.get("X-Reunion-At")
                timezone = (error.headers.get("X-Timezone"), error.headers.get("X-Timezone-Rule"))
                frame = None

            if light_mode in LIGHT_MODES and light_mode != sent_light_mode:
                board.write(f"LIGHT {light_mode}\n".encode())
                wait_for({f"LIGHT MODE {light_mode}"}, 5)
                sent_light_mode = light_mode
            if reunion_at is not None and reunion_at.isdigit() and int(reunion_at) <= 4133980800 and reunion_at != sent_reunion_at:
                board.write(f"REUNION {reunion_at}\n".encode())
                wait_for({f"REUNION saved {reunion_at}"}, 5)
                sent_reunion_at = reunion_at
            if all(timezone) and timezone != sent_timezone:
                name, rule = timezone
                if (len(name) <= 64 and len(rule) <= 96
                    and all(c.isascii() and (c.isalnum() or c in "/_+-") for c in name)
                    and all(c.isascii() and (c.isalnum() or c in "_+-:,./") for c in rule)):
                    board.write(f"TIMEZONE {name} {rule}\n".encode())
                    wait_for({"TIMEZONE saved " + name}, 5)
                    sent_timezone = timezone

            if frame is not None:
                if not valid_frame(frame):
                    raise ValueError("Unexpected frame size or chime flag.")
                if (not 3 <= len(etag) <= 100 or not etag.startswith('"')
                    or not etag.endswith('"') or not etag[1:-1].isascii()
                    or any(not 33 <= ord(c) <= 126 or c in '\\"' for c in etag[1:-1])):
                    raise ValueError("Unexpected frame ETag.")
                checksum = 2166136261
                for byte in frame:
                    checksum = ((checksum ^ byte) * 16777619) & 0xffffffff
                length = f" {len(frame)}" if len(frame) != FRAME_SIZE else ""
                board.write(f"FRAME {etag} {checksum:08x}{length}\n".encode())
                panel = f"PANEL {etag}"
                wait_for({f"SEND {etag}"}, 12)
                for offset in range(0, len(frame), 2048):
                    board.write(frame[offset:offset + 2048])
                    board.flush()
                    if offset + 2048 < len(frame):
                        wait_for({"NEXT"}, 8)
                wait_for({panel}, 20)
                current = pending = etag

            if pending:
                request = Request(
                    f"{relay}/api/displayed",
                    data=json.dumps({"etag": pending}).encode(),
                    headers={**authorization, "Content-Type": "application/json"},
                )
                try:
                    with opener.open(request, timeout=14):
                        print(f"ACK {pending} over USB", flush=True)
                except HTTPError as error:
                    if error.code != 409:
                        raise
                pending = None
            if opened:
                request = Request(
                    f"{relay}/api/opened",
                    data=json.dumps({"etag": opened}).encode(),
                    headers={**authorization, "Content-Type": "application/json"},
                )
                try:
                    with opener.open(request, timeout=14):
                        print(f"OPENED ACK {opened} over USB", flush=True)
                except HTTPError as error:
                    if error.code != 409:
                        raise
                board.write(f"OPENED DONE {opened}\n".encode())
                opened = None
            if heart:
                request = Request(
                    f"{relay}/api/heart",
                    data=json.dumps({"etag": heart}).encode(),
                    headers={**authorization, "Content-Type": "application/json"},
                )
                try:
                    with opener.open(request, timeout=14):
                        board.write(f"HEART OK {heart}\n".encode())
                        print(f"HEART ACK {heart} over USB", flush=True)
                except HTTPError as error:
                    if error.code != 409:
                        raise
                    board.write(f"HEART OLD {heart}\n".encode())
                heart = None
        except (ValueError, URLError, TimeoutError) as error:
            print(f"USB bridge retry: {error}", file=sys.stderr, flush=True)
        time.sleep(3)


parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("port")
actions = parser.add_subparsers(dest="action", required=True)
setup = actions.add_parser("provision")
setup.add_argument("--relay", required=True)
setup.add_argument("--secrets", required=True)
setup.add_argument("--wifi-file")
setup.add_argument("--ssid")
setup.add_argument("--site-access", type=Path, default=Path(__file__).resolve().parents[1] / ".runtime/site-access")
actions.add_parser("monitor")
actions.add_parser("offline")
actions.add_parser("online")
actions.add_parser("reset")
bridge = actions.add_parser("bridge")
bridge.add_argument("--relay", required=True)
bridge.add_argument("--secrets", required=True)
reunion = actions.add_parser("reunion")
reunion.add_argument("date", help="ISO datetime (e.g. 2027-01-27T12:00+01:00) or clear")
args = parser.parse_args()

with serial.Serial(args.port, 115200, timeout=0.25, exclusive=True, dsrdtr=False) as board:
    board.dtr = False
    board.rts = False
    if args.action == "provision":
        relay = args.relay.rstrip("/")
        url = urlsplit(relay)
        if url.scheme != "https" or not url.hostname or url.username or url.path or url.query or url.fragment:
            sys.exit("Use the HTTPS origin of the permanent relay.")
        site_token = None
        if url.hostname.endswith(".chatgpt.site"):
            if not args.site_access.is_file():
                sys.exit("The private Site access file is required to provision this relay.")
            access = json.loads(args.site_access.read_text())
            site_token = access["token"]
            if access["origin"] != relay or not 32 <= len(site_token) <= 256 or any(c in site_token for c in "\r\n"):
                sys.exit("The Site access file does not match the relay.")
        if args.wifi_file:
            ssid, password = Path(args.wifi_file).read_text().split("\n")[:2]
        else:
            ssid = args.ssid or input("2.4 GHz Wi-Fi name: ")
            password = getpass.getpass("Wi-Fi password: ")
            if password != getpass.getpass("Confirm Wi-Fi password: "):
                sys.exit("The passwords did not match. Run setup again.")
        token = secret(args.secrets, "DEVICE_TOKEN")
        values = ["PROVISION", ssid, password, relay, token]
        if any("\n" in value or "\r" in value for value in values):
            sys.exit("Each provisioning value must fit on one line.")
        if not 1 <= len(ssid.encode()) <= 32:
            sys.exit("Enter the exact Wi-Fi network name. It must be 1–32 bytes.")
        if password and not 8 <= len(password.encode()) <= 63:
            sys.exit("For a password-protected network, enter its 8–63 byte Wi-Fi password.")
        time.sleep(0.75)
        if site_token:
            board.write(f"SITE ACCESS\n{site_token}\n{relay}\n".encode())
            deadline = time.monotonic() + 10
            while time.monotonic() < deadline:
                reply = board.readline().strip()
                if reply == b"SITE ACCESS saved":
                    break
                if reply.startswith(b"SITE ACCESS "):
                    sys.exit("The display could not save its private relay access.")
            else:
                sys.exit("The display did not confirm its private relay access.")
        board.write(("\n".join(values) + "\n").encode())
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            result = board.readline().strip()
            if result == b"PROVISION saved":
                print("Configuration saved on the display.")
                break
            if result in {b"PROVISION invalid", b"PROVISION storage error"}:
                sys.exit("The display could not save that Wi-Fi configuration. Check the network name and credentials.")
        else:
            sys.exit("The display did not confirm provisioning.")
    elif args.action in ("online", "offline"):
        command = b"NET ON" if args.action == "online" else b"NET OFF"
        board.write(command + b"\n")
        deadline = time.monotonic() + 20
        while time.monotonic() < deadline:
            if command in board.readline():
                print(command.decode())
                break
        else:
            sys.exit("The display did not confirm the command.")
    elif args.action == "reset":
        board.rts = True
        time.sleep(0.15)
        board.rts = False
    elif args.action == "reunion":
        if args.date.lower() in {"clear", "off", "0", ""}:
            epoch = 0
        else:
            from datetime import datetime
            dt = datetime.fromisoformat(args.date)
            epoch = int(dt.timestamp())
            if not 1700000000 <= epoch <= 4133980800:
                sys.exit("Timestamp out of supported range.")
        board.write(f"REUNION {epoch}\n".encode())
        expected = f"REUNION saved {epoch}".encode()
        deadline = time.monotonic() + 10
        while time.monotonic() < deadline:
            line = board.readline().strip()
            if line == expected:
                print(line.decode())
                break
        else:
            sys.exit("The display did not confirm the reunion countdown.")
    elif args.action == "bridge":
        run_bridge(board, args.relay, secret(args.secrets, "DEVICE_TOKEN"))
    else:
        try:
            while True:
                line = board.readline()
                if line:
                    print(line.decode(errors="replace").rstrip(), flush=True)
        except KeyboardInterrupt:
            pass
