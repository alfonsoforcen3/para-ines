# Para Inés deployment and maintenance

This guide keeps the project portable so **either Antigravity or ChatGPT** (or you directly in Terminal) can build firmware, update the web sender, and deploy the relay.

## Release firmware remotely

The ESP32 downloads released updates from the permanent private relay over HTTPS. It checks roughly once a minute while online. After a firmware error it waits five minutes before checking again. Reconnecting to Wi-Fi triggers a fresh check. The existing update path verifies the SHA-256 checksum before switching OTA slots. The board can be at Inés’s house while you publish from another computer.

Keep power on through installation and the first few minutes after reboot. The new firmware defers boot confirmation until 30 seconds of uptime, a mounted filesystem, the expected display dimensions and a successful device report over HTTPS. If it cannot confirm within four minutes and a rollback image is available, it asks the bootloader to restore the previous image. A first check-in alone is insufficient. Verify the new version again after that window and check for a rollback error. If a build rolls back, investigate and publish a new version instead of reusing its number.

Starting with 2026-12-22.4, the display keeps reading touch while a worker handles ordinary requests and staged downloads. The final firmware installation still takes over the screen. For diagnostics, each device report includes the number of display checks during network waits (`X-Display-Scans`) and the longest interval in milliseconds between touch checks across the whole loop (`X-Display-Max-Gap-Ms`). Both counters reset at each report attempt. These values include no tap coordinates. A long gap can also come from drawing a full screen or writing flash.

A Git push records the source. To release a tested version, queue the matching firmware binary explicitly. On a fresh clone, install Arduino CLI with Espressif Arduino Core **3.3.13** and **LovyanGFX 1.3.0**. Python 3.10 or later runs the build tool. The existing Mac setup uses its bundled tools automatically.

From the repository root, build the next version and review the firmware change. The tool prints the path to the binary.

```bash
python3 tools/build-firmware.py
git add firmware/ForInes/ForInes.ino
git commit -m 'Prepare display firmware release'
git push
```

To queue that exact build, keep a local sender bookmark in `.runtime/sender-link` and the matching private Site access file in `.runtime/site-access`, both outside Git and readable only by you. The access file stores the relay origin and service token under `origin` and `token`. On the original Mac the tool already finds the saved sender bookmark in `outputs`.

```bash
python3 tools/build-firmware.py --publish-existing '/path/to/the/versioned.bin'
```

The sender page’s **Device software** section shows the queued version, the version reported by the board, its transport and last contact. Check that the board reports the new version over Wi-Fi after the download and reboot. Uploading a `.bin` in that section is also supported. Keep the board powered during installation.

### Connect the board for home use

Use **Set up display Wi-Fi.command** on the original Mac, or install `pyserial` and use `tools/board.py <serial-port> provision --relay https://para-ines-display.alfon3.chatgpt.site --secrets .dev.vars`. Enter the exact 2.4 GHz home network name and password when prompted. This saves the network and the relay credential through USB. The board can join the saved network once it is in range.

For the handover check, power the board from a wall USB adapter and confirm a fresh **Wi-Fi** report on the sender page. Send a message over cellular. For the first remote release, confirm the new version reports back over Wi-Fi after it restarts.

### Build the hosted sender bundle

`sites/` contains the wrapper and manifest for the existing private Site. Run `bash sites/scripts/build.sh` and `node sites/scripts/validate-artifact.mjs` to generate and validate the Worker from the tracked `relay/` and `web/` sources. Use the existing Site project and keep its owner-only access when publishing the bundle. Firmware uploads use the live relay and do not require a Site redeploy.

## Project Layout

- **Source of truth**: `work/ines-display/`
  - ESP32 firmware: `work/ines-display/firmware/ForInes/ForInes.ino`
  - Relay Worker (Cloudflare Workers + R2): `work/ines-display/relay/worker.mjs`
  - Web sender UI: `work/ines-display/web/` (`index.html`, `sender.js`, `style.css`)
  - Wrangler config: `work/ines-display/wrangler.toml`
  - Local secrets (`SENDER_TOKEN`, `DEVICE_TOKEN`): `work/ines-display/.dev.vars`
  - USB & build tools: `work/ines-display/tools/` (`build-firmware.py`, `install-updater.py`, `board.py`)
- **ChatGPT Sites mirror**: `work/ines-permanent/` (generated from `work/ines-display/` via `node scripts/sync-relay.mjs`)

---

## Option A: Migrate Relay to Cloudflare Workers (Free Tier, Recommended)

The relay (`relay/worker.mjs` + `wrangler.toml`) is already a native Cloudflare Worker with static `[assets]` and an R2 bucket (`FRAMES`).

**Cost**: Free on Cloudflare Workers Free tier (100,000 req/day; the ESP32 polls ~17,280 req/day) + R2 Free tier (10 GB storage, 10M reads/mo; note Cloudflare requires a payment method on file to activate R2 even at \$0/month).

### One-Time Migration Steps

Run from `/Users/alfonsoforcen/Documents/Codex/2026-11-18/rer/work/ines-display`:

```bash
WRANGLER=../tools/node_modules/.bin/wrangler

# 1. Sign in to your free Cloudflare account
$WRANGLER login

# 2. Create the R2 bucket referenced in wrangler.toml
$WRANGLER r2 bucket create ines-display

# 3. Upload SENDER_TOKEN and DEVICE_TOKEN from .dev.vars
grep '^SENDER_TOKEN=' .dev.vars | cut -d= -f2- | tr -d '"' | $WRANGLER secret put SENDER_TOKEN
grep '^DEVICE_TOKEN=' .dev.vars | cut -d= -f2- | tr -d '"' | $WRANGLER secret put DEVICE_TOKEN

# 4. Deploy the Worker + web sender assets
$WRANGLER deploy
```

Note the deployed URL printed by Wrangler (e.g. `https://ines-display.<subdomain>.workers.dev`).

### Point the ESP32 & Bookmark to Cloudflare

1. Update `outputs/Private sender link.txt` to:
   `https://ines-display.<subdomain>.workers.dev#<SENDER_TOKEN>`
2. Re-run the USB updater once (with the ESP32 plugged in) so the board saves the new relay URL:
   ```bash
   cd /Users/alfonsoforcen/Documents/Codex/2026-11-18/rer
   work/serial-venv/bin/python work/ines-display/tools/install-updater.py
   ```
3. Open your new private bookmark on Mac/iPhone — no ChatGPT sign-in required.

### Future Web / Relay Updates (Cloudflare)

```bash
cd /Users/alfonsoforcen/Documents/Codex/2026-11-18/rer/work/ines-display
../tools/node_modules/.bin/wrangler deploy
```

---

## Option B: Keep ChatGPT Sites (`para-ines-display.alfon3.chatgpt.site`)

If staying on ChatGPT Sites instead of Cloudflare:

1. Sync and build the bundle:
   ```bash
   cd /Users/alfonsoforcen/Documents/Codex/2026-11-18/rer/work/ines-permanent
   node scripts/sync-relay.mjs && bash scripts/build.sh && node scripts/validate-artifact.mjs
   ```
2. Publish `work/ines-permanent` from ChatGPT using its Sites hosting tool (`project_id` is in `.openai/hosting.json`).

---

## Firmware Build, Flash & USB Commands

Run from `/Users/alfonsoforcen/Documents/Codex/2026-11-18/rer`:

- **Build new versioned OTA binary** (must stay ≤ `0x180000` / 1.5 MB):
  ```bash
  work/serial-venv/bin/python work/ines-display/tools/build-firmware.py
  ```
- **Flash over USB** (preserves Wi-Fi, saved messages, and settings):
  ```bash
  work/serial-venv/bin/python work/ines-display/tools/install-updater.py
  ```
- **Queue Wi-Fi OTA update** on the active relay:
  ```bash
  work/serial-venv/bin/python work/ines-display/tools/build-firmware.py --publish
  ```
- **Set or clear the lock-screen reunion countdown over USB** (immediate):
  ```bash
  work/serial-venv/bin/python work/ines-display/tools/board.py /dev/cu.usbserial-1460 reunion 2027-01-27T12:00+01:00
  work/serial-venv/bin/python work/ines-display/tools/board.py /dev/cu.usbserial-1460 reunion clear
  ```


## Gallery maintenance

Firmware 2026-12-22.2 and later uses the private relay as the source of truth. Open the private sender to edit the gallery. The editor sends the current revision with each save. A conflict requires a reload. Only the latest complete selection is retained. The ESP32 sees its SHA-256 in the frame poll, validates the staged file and directory, renames the file, checks the saved digest and acknowledges the matching revision. It retries failed transfers and rechecks the local digest after a reboot. The latest receipt describes a completed save, not live connectivity.

Do not use the legacy USB gallery writer against a synchronized board. A new relay with no gallery requires a one-time import before editing. The format is documented in relay/worker.mjs. Never commit private photos, device backups or credentials. The firmware now mounts existing LittleFS storage without auto-formatting on errors. A factory-blank unit needs a prepared filesystem.

## Remote profiles and handover

With a working Wi-Fi connection and firmware 2026-12-22.5 or later, the private sender API accepts a pair of fallback SSIDs with one shared passphrase. Use an authenticated HTTPS PUT to `/api/networks` with three newline-separated printable ASCII fields, no trailing newline, as `application/octet-stream`. Pass secrets through hidden input. Never put them into Git, command arguments, logs or URLs. The original USB profile remains first.

The relay encrypts the pending pair with AES-GCM. Only a device-authenticated report with a profile revision can retrieve the pair over HTTPS. The display reports the new revision after writing and reading back one NVS entry. Compare the returned revision to `device.networkRevision` on the sender. A matching report clears the pending object. Expired pairs are discarded on the next compatible report after 30 minutes. Verify a fresh Wi-Fi check-in at the actual destination separately.

Firmware 2026-12-22.7 supports sketch replies. Run `node tests/networks.mjs` and `node tests/drawings.mjs` locally. These use simulated storage. A sender-authorized PUT to `/api/renew` with the current quoted ETag in `If-Match` preserves frame bytes and issues an unread revision with an amber home alert. This changes live read and reaction state. Check for an existing renewal before retrying. The board reports `X-Display-State: home-unread-amber-timer` on frame polls while that home state, active timer and amber output are present.

## Shared screen and notifications

Install dependencies with `npm ci` before building the Site. Use `npm test` for the full regression suite and generated Worker. Keep the Site owner-only. The service worker needs /sw.js at the origin root. Each sender device subscribes separately. VAPID keys and subscriptions live in private relay storage. Do not log or export them. New activity is capped at 60 entries. Older drawings remain reachable through the previous link.

Choose View live screen on the private dashboard. An online board starts sharing automatically at its next poll. Tap En vivo on Clawdy to stop. Sessions last up to five minutes. The device samples the panel at 320×240 RGB565 in 16-row strips with a two-second target interval. The relay replaces the latest sample. It denies expired reads and clears expired data on the next frame poll. Dashboard samples older than ten seconds are hidden. The session ends when either side stops or the dashboard is backgrounded. The board can take another poll to observe closure.

## Message history and remote navigation

Each successful send keeps the preceding frame in the private relay. The current delivery carries an ordered list of up to 24 previous revisions. Reviving the same envelope keeps its history. Older frames from before this feature cannot be reconstructed from the overwritten current object.

In Mensajes, the left arrow steps to an older note and the right arrow steps to a newer one. The ends wrap. Albums keep horizontal swipes for their own slides. On other notes swipes change messages. A single message has no arrows. Earlier notes open directly with Reply available, while the newest keeps its envelope, unread and reaction state. Previous notes require Wi-Fi. On low flash an older album or GIF can fall back to the first frame. The board deletes its scratch file when returning to the latest message or rebooting.

Choose View live screen and enable Control Clawdy. Tap or drag the LCD image, then wait for a board acknowledgement. The checkbox starts off in each session. A gesture expires in 15 seconds, is tied to the displayed view, and cannot be applied twice. A local touch changes the view generation. Opening a sealed note remotely previews it without an opening receipt. Replies, hearts, favorites and Wi-Fi details are local only. Physical screen navigation affects what Inés sees. End sharing after troubleshooting.
