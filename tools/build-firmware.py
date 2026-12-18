"""Build a versioned Para Inés image and queue an approved build over HTTPS."""
import argparse
from datetime import datetime
from hashlib import sha256
import json
from pathlib import Path
import re
import subprocess
from urllib.parse import urlsplit
from urllib.request import HTTPRedirectHandler, Request, build_opener
from zoneinfo import ZoneInfo

project = Path(__file__).resolve().parents[1]
workspace = project.parents[1]
local_cli = workspace / 'work/bin/arduino-cli'
local_setup = local_cli.is_file()
parser = argparse.ArgumentParser(description=__doc__)
release = parser.add_mutually_exclusive_group()
release.add_argument('--publish', action='store_true', help='Build and queue a new release')
release.add_argument('--publish-existing', type=Path, metavar='BIN',
                     help='Queue the already-built binary matching the current source version')
parser.add_argument('--sender-link', type=Path, default=(workspace / 'outputs/Private sender link.txt'
                    if local_setup else project / '.runtime/sender-link'))
parser.add_argument('--site-access', type=Path, default=project / '.runtime/site-access')
args = parser.parse_args()

source = project / 'firmware/ForInes/ForInes.ino'
source_text = source.read_text()
previous = re.search(r'FirmwareVersion\[\] = "para-ines/(\d{4}-\d{2}-\d{2})\.(\d+)"', source_text)
if not previous:
    raise SystemExit('Cannot find the firmware version.')

if args.publish_existing:
    version = f'para-ines/{previous[1]}.{previous[2]}'
    destination = args.publish_existing
else:
    today = datetime.now(ZoneInfo('Asia/Dubai')).date().isoformat()
    date = max(today, previous[1])
    number = int(previous[2]) + 1 if date == previous[1] else 1
    version = f'para-ines/{date}.{number}'
    updated = source_text[:previous.start()] + f'FirmwareVersion[] = "{version}"' + source_text[previous.end():]
    build = workspace / 'work/build-ota' if local_setup else project / 'build'
    cli = [str(local_cli), '--config-file', str(workspace / 'work/arduino/config.yaml')] if local_setup else ['arduino-cli']
    source.write_text(updated)
    try:
        subprocess.run([
            *cli, 'compile', '--fqbn', 'esp32:esp32:esp32:PartitionScheme=huge_app,UploadSpeed=115200',
            '--build-path', str(build), str(source.parent),
        ], check=True)
        destination = (workspace / 'outputs' if local_setup else build) / f'Para Ines firmware {date}.{number}.bin'
        destination.parent.mkdir(exist_ok=True)
        destination.write_bytes((build / 'ForInes.ino.bin').read_bytes())
    except (OSError, subprocess.CalledProcessError):
        source.write_text(source_text)
        raise

binary = destination.read_bytes()
versions = set(re.findall(rb'para-ines/\d{4}-\d{2}-\d{2}\.\d+', binary))
if not 65536 <= len(binary) <= 0x180000 or binary[0] != 0xe9 or b'para-ines-ota-v1' not in binary:
    raise SystemExit('This image does not fit the ESP32 OTA partition or is incompatible with it.')
if versions != {version.encode()}:
    raise SystemExit('The firmware version in the image does not match the source.')
if binary[23] != 1 or sha256(binary[:-32]).digest() != binary[-32:]:
    raise SystemExit('The firmware image checksum is invalid.')
print(f'Verified {version}: {destination}')

if args.publish or args.publish_existing:
    class NoRedirect(HTTPRedirectHandler):
        def redirect_request(self, *unused):
            return None

    relay, _, token = args.sender_link.read_text().strip().partition('#')
    relay = relay.rstrip('/')
    url = urlsplit(relay)
    if url.scheme != 'https' or not url.hostname or url.username or url.path or url.query or not token:
        raise SystemExit('The sender-link file must contain the HTTPS relay origin followed by # and the sender token.')
    headers = {'Content-Type': 'application/octet-stream', 'Cookie': '__Host-para-ines=' + token,
               'User-Agent': 'Para-Ines-Firmware-Publisher/1.0'}
    if url.hostname.endswith('.chatgpt.site'):
        access = json.loads(args.site_access.read_text())
        if relay != access['origin']:
            raise SystemExit('The private Site credential belongs to a different relay.')
        headers['OAI-Sites-Authorization'] = 'Bearer ' + access['token']
    opener = build_opener(NoRedirect())
    request = Request(relay + '/api/firmware', data=binary, method='PUT', headers=headers)
    with opener.open(request, timeout=90) as response:
        receipt = json.load(response)
        if response.status != 201 or receipt.get('version') != version or receipt.get('sha256') != sha256(binary).hexdigest():
            raise SystemExit('The relay did not confirm the expected version and checksum.')
    print(f'{version} queued. Check Device software on the sender page for the installed version.')
