# Para Inés

A private sender for a 320 × 240 ESP32-2432S028R display. Open your private sender link, write a note or add a photo, review the preview, and send. The browser remembers access for 30 days. Reopen the saved private link to renew access or use it on another device. JPEG, HEIC, and other images Safari can decode are resized in your browser. The relay holds the latest 320 × 240 frame. The original photo stays on the sending device.

**Displayed** means the board drew the frame and sent a receipt. The display keeps the most recent complete frame in flash and restores it at startup. A send with the chime enabled plays once when its frame arrives. Audible output requires a compatible speaker attached to the board's speaker connector.

Choose up to three photos and add individual captions. Inés can swipe left or right on the display, and the sender preview has arrows to review the album. The board stores the first photo at 320 × 240 and the next two at 280 × 210 so it can save the next album before replacing the old one. A full album can take about a minute to transfer over USB.

Each send defaults to a sealed envelope. Uncheck the envelope option for a message you want to show immediately. The sender page tracks delivery, whether Inés opened the envelope, and whether she tapped the heart for the latest message. Choose a countdown date to add a daily countdown in the display’s local time. Bedtime mode turns the backlight off from 10 pm to 8 am local time, and a tap wakes it for one minute.

The default daily greetings use the display’s local time. **Buenas noches Pilupina** runs from 9 pm until **Buenos días Pani** starts at 5:30 am. The morning greeting runs until 11 am. Tapping a greeting dismisses it for that occurrence. Dismissing the night greeting keeps it dismissed through midnight and until morning, including after a reboot. These greeting windows override the optional bedtime backlight schedule.

Tap **Apagar** at the bottom left to turn off the display backlight. Messages continue arriving and the traffic lights keep their normal behavior. The first touch wakes the display and consumes the gesture. A following tap can dismiss a greeting, open an envelope, like a message, or go home. The next scheduled greeting can also wake a manually blanked screen.

Tap **Volver** in the bottom-right corner of a message to return to the welcome screen. Tap the welcome screen to read the same message again. The opening receipt records the first time she opens an envelope.

Pick a quick phrase to fill the note, or choose **Save phrase** to add your own. Saved phrases are available wherever you use the private sender link. The emoji picker inserts at the cursor. Add a built-in sticker or upload a PNG, WebP, or JPEG sticker. An optional envelope title appears on the closed envelope.

The built-in sticker images use the [Twemoji graphics](https://github.com/twitter/twemoji/tree/v14.0.2) by Twitter, Inc. and other contributors under [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/).

Choose one GIF in the photo picker to send an animated loop. The browser samples the first 2.7 seconds into up to six frames for the display. If you also type a note or choose a sticker, it appears over the GIF. A GIF and a photo album are separate sends.

## Traffic light

In **Automatic**, the lights stay off when there's nothing new. Green means a message is waiting and blinking red means it was marked **Important message**. Opening the envelope clears the alert. For an unsealed message, **Volver** or the heart clears it. The sender page also has manual Off, Amber, Green, Red, and Blinking red modes. All modes go dark from 10 pm to 8 am local time.

With USB unplugged, connect a 3.3 V compatible, common-ground traffic light with built-in series resistors as follows.

| Traffic light | ESP32 |
| --- | --- |
| R | GPIO23, module pin 37 (soldered wire) |
| G | CN1 IO22 |
| Y | CN1 IO27 |
| GND | CN1 GND |

Leave CN1 3V3 empty and the microSD slot unused. GPIO23 is shared with the microSD data signal. If CN1's IO22 is unconnected on your revision, use P3 IO22 for the green wire. For bare LEDs, add a 330 Ω resistor in series with each color.

## Mac Mini deployment

The permanent private sender and relay are hosted at https://para-ines-display.alfon3.chatgpt.site. The owner signs in with ChatGPT to use the sender. Sites hosts the Worker, sender assets and R2 message storage independently of this Mac. The prior Quick Tunnel and local relay are stopped. The source checkout for the hosted Worker is ../ines-permanent, with Site identity in its .openai/hosting.json.

The board has its permanent relay address and a private Site service credential stored in NVS. Runtime secrets also remain in local .dev.vars and .runtime/site-access for provisioning and USB development. Keep these private and outside source archives. The USB bridge is still available on this Mac for testing. Standalone operation needs the exact 2.4 GHz home Wi-Fi credentials saved using **Set up display Wi-Fi.command**. After that, power the display from a normal USB supply and test a send from a phone on cellular data.

To stop the live services on the Mac Mini:

    for job in usb tunnel relay awake; do
      launchctl bootout "gui/$(id -u)/local.ines-display.$job"
    done

## Standalone home Wi-Fi

The small fan in the top right of the black **Para Inés** home screen fills in gold while joining Wi-Fi and stays white when connected. Tap the fan to show the current Wi-Fi name for six seconds. Tap again to dismiss it. While disconnected the display shows its connection status instead of a saved network name. A dim fan means Wi-Fi is inactive. It stays off messages, envelopes, greetings and the gallery. **Apagar** blanks the backlight while the display keeps checking for updates.

The icon shows the local Wi-Fi connection. To verify the whole path, look for a recent **Wi-Fi** report in **Device software** and a **Displayed** receipt for your latest send. The relay holds just the latest message. Let each one arrive before sending another. Photo messages and captions use the same path as notes. The permanent gallery shares storage with incoming messages. If a large album stalls, send one photo at a time.

The lock-screen countdown uses the local time of the browser that saves it. It appears on the home screen and sealed envelopes. Use **Volver** to leave an open note and see the timer. A relay without a configured countdown preserves the device’s existing timer. Only an explicit clear sends a zero timestamp.

### Handwritten replies

While looking at a gallery photo or an opened message, tap **Reply** opposite the heart. Draw on the white area with a finger or a blunt touchscreen stylus. **Borrar** clears the page, **Volver** discards it and **Enviar** saves it for delivery. The display waits to install new content while the pad is open. An unsent draft lives in memory. After tapping **Enviar**, the display keeps one sketch in flash, shows **En cola** and retries until the relay acknowledges it. **Reply** becomes available again after delivery.

In the private sender, open **Drawings from Inés** to read the latest reply and browse back with **Previous drawing**. Choose **Enable browser alerts** once per browser and keep the tab open. Suspended tabs may show a late alert. Read markers are local to the browser. The sender retains drawing history privately and never puts the drawing in an alert.

The message button has a **1** badge for an unread note. A renewed welcome uses amber in Automatic mode during the normal daytime light schedule. Opening it clears its alert. The gallery's green count remains independent.

### Permanent gallery

In **Fotos**, tap the four-square button at the top center of a photo to browse 12 thumbnails at once. Swipe or use the arrows to change pages. Tap a thumbnail to open that photo. **Volver** returns to the photo you started from. The grid pauses automatic slides, hides the timer while browsing and leaves unread counts alone. Opening a full photo resumes the slideshow and restores the countdown.

Open **Permanent gallery** in the private sender. Use **Add photos** or **Remove**, review the thumbnails, then choose **Save to display**. **Discard edits** reloads the last uploaded gallery. Wait for **Saved on the display** before leaving. If the device is offline, the latest saved selection waits for it. Gallery changes are independent of **Send to Inés** and do not play a chime.

On the black home screen, **Fotos** shows a green count of new gallery photos. Tap it to open the first unseen photo. A photo counts as seen once drawn while awake, including during automatic slides. The count survives restarts. Automatic lighting shows green for unread photos or messages during daytime, with blinking red taking priority for important unread messages.

The browser uses a 640 × 480 intermediate canvas for stills, then sharpens edges at the native 320 × 240 resolution. Gallery JPEG quality adapts to the available space and batch size. The gallery holds up to 64 photos within 320,000 bytes. Keep your originals separately. A photo keeps its favorite when other photos are removed. A new upload of the same photo is a new entry. If a save stays queued after a large multi-photo message, send one small note or single photo and wait for its receipt to free staging space. Do not clear the gallery or reflash to fix a pending sync.

Before leaving the display at a different address, provision the destination 2.4 GHz network and confirm a fresh Wi-Fi report there with the display on wall power. The board keeps its original Wi-Fi profile and can store two fallback names with a shared password. It tries each in turn when disconnected. This model only sees 2.4 GHz. Provision new profiles before moving out of range of the last working network.

The deployed private Site already provides a stable HTTPS URL. For an optional separate self-hosted Cloudflare Worker, use a named Workers deployment. In an authenticated Cloudflare account, create a private R2 bucket named ines-display, or update bucket_name in wrangler.toml to match a private bucket. From the project directory:

    npx wrangler login
    npx wrangler r2 bucket create ines-display
    npx wrangler deploy
    npx wrangler secret put SENDER_TOKEN
    npx wrangler secret put DEVICE_TOKEN

Generate a separate 64-character lowercase hexadecimal value for each secret using openssl rand -hex 32. Save the full sender link by appending # followed by SENDER_TOKEN to the deployed HTTPS address. Keep that link and the device key in a password manager. Create a private local file with mode 600 containing DEVICE_TOKEN=<your-device-key>, then provision the board over USB. The command prompts for the 2.4 GHz Wi-Fi and password. The password is entered without echo.

You can store Inés’s exact Wi-Fi network name and password before that network is nearby. The board keeps them after a reboot and retries automatically when powered on. She can connect the display to an ordinary 5 V USB wall supply at home. Test that it receives a message once it is in range. A changing relay URL requires updating the address stored on the board, so choose the permanent relay before the handover.

    python3 -m pip install pyserial
    python3 tools/board.py /dev/cu.usbserial-1430 provision \
      --relay https://your-worker.workers.dev --secrets /path/to/device-secrets

After provisioning, test a send from a phone on cellular data, then move the board to a 5 V USB wall supply and send again. The phone needs only the private sender link. The board needs working 2.4 GHz Wi-Fi, DNS and NTP for verified HTTPS.

For release steps and how to confirm installation from the sender page, see [Deployment and maintenance](DEPLOY.md#release-firmware-remotely).

## Build and flash

The build uses Espressif Arduino Core 3.3.13, LovyanGFX 1.3.0, and the sketch's custom partitions.csv for two 1.5 MiB OTA slots. The CLI's Huge APP board option is overridden by that file. The firmware defaults to the ST7789 panel found on the connected unit. Build with -DFOR_INES_ILI9341 in compiler.cpp.extra_flags only for an original ILI9341 unit. Use tools/build-firmware.py to assign a fresh version and enforce the actual OTA size limit.

    arduino-cli core update-index --additional-urls \
      https://espressif.github.io/arduino-esp32/package_esp32_index.json
    arduino-cli core install esp32:esp32@3.3.13 --additional-urls \
      https://espressif.github.io/arduino-esp32/package_esp32_index.json
    arduino-cli lib install LovyanGFX@1.3.0
    arduino-cli compile --fqbn esp32:esp32:esp32:PartitionScheme=huge_app,UploadSpeed=115200 \
      --upload --port /dev/cu.usbserial-1430 firmware/ForInes

On another Mac, check the port with arduino-cli board list. Stop the USB bridge first if it holds the port. Firmware and USB tooling support the same frame format, so the sender page stays the same when the display moves from USB to standalone Wi-Fi.

## Enclosure

Design the capsule around the specific board after checking the final viewing angle. Measure the active display, PCB, mounting holes, connector position, and tallest rear component. Leave room for the actual cable plug and enough access to the boot/reset buttons for servicing. If you attach a speaker, leave space and a sound opening for it. Try a thin bezel or mounting coupon before printing the full shell.

Time zone follows the display’s internet connection automatically. Dubai, mainland Spain and the Canary Islands are supported, including Spain’s daylight-saving changes while offline. The sender’s **Device time zone** setting can override automatic location if a VPN or ISP reports the wrong place. During USB testing, automatic location is the Mac’s internet connection. The board saves its last time zone across reboots. Automatic location uses a free HTTPS IP lookup once per day and on Wi-Fi reconnection; if the lookup is unavailable it keeps the last saved location. No phone location permission is needed.

After five minutes without touching an open message, the display returns to the **Para Inés** home screen. A touch restarts the timer. Unopened envelopes stay sealed and visible; greetings keep their scheduled windows.
