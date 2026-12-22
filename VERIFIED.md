# Physical deployment verification

| Sender | Content | ESP32 frame hash | LCD samples |
|---|---|---|---|
| Desktop WebKit | desktop note | f24483f9 | 4/4 |
| Desktop WebKit | desktop JPEG photo | 44acf9ab | 4/4 |
| iPhone-profile WebKit | iphone note | 5483d35a | 4/4 |
| iPhone-profile WebKit | iphone HEIC photo | ebec5328 | 4/4 |

The board restored its saved frame after a hardware reset. Two frames were sent while the USB bridge was down. On reconnect, the board picked up the newest one and returned a receipt.

The HEIC send triggered the opt-in DAC chime on the physical ESP32. Audible playback was unverified.

The final gift note was confirmed on the physical board through the public HTTPS sender.

## Touchscreen features

The ESP32 received a full three-photo album with separate captions, a countdown, bedtime mode, and a hidden envelope. It restored the album across a restart and accepted an atomic rewrite while the old copy was still in flash. Injected gestures on the ESP32 opened the envelope and swiped both ways. Each photo matched its sender checksum and four LCD pixel samples.

A simulated Dubai bedtime turned off the backlight. The wake gesture turned it on again. Advancing the board clock one day reduced the countdown by one. A queued heart survived a restart and appeared on the private sender page. The test used simulated touch coordinates on the physical board. Physical finger input remains unverified.

The release firmware passed ordinary note and HEIC sends with four matching LCD samples each. The optional chime triggered the ESP32 audio output. Desktop and iPhone-profile WebKit passed the sender layout checks. The relay rejected malformed frames and unauthorized or stale reactions.

## Default envelopes and receipts

In iPhone-profile WebKit, a default send arrived on the physical board as a sealed envelope. A simulated tap opened it and a second tap sent the heart. The two receipts survived a board restart and appeared separately on the sender page. An opt-out send arrived as a plain note, cleared the old receipts, and reset the checkbox to its checked default.

The title was read back from the physical LCD and visually checked as “Para Inés.” The board saved a test Wi-Fi network while it was absent and retained the settings after restarting. The test configuration was removed. Joining the recipient’s network requires setup with her actual Wi-Fi details.

## Media and saved phrases

In iPhone-profile WebKit, a quick phrase filled the note and an edited phrase saved to the private relay appeared in a fresh browser context. The emoji picker inserted at the cursor. A built-in sticker and an uploaded sticker changed the rendered preview. The public sender link requires its private session for phrase reads and writes.

The physical LCD displayed a custom envelope title. A simulated tap opened it and triggered playback. Five GIF frames matched their sender checksums and four LCD samples each. The open receipt appeared on the sender page, and a standard HEIC photo delivered afterward. The original live message and receipts were kept on the production relay.

Built-in stickers were retested in iPhone-profile WebKit with canvas emoji glyphs disabled. Both a built-in sticker and a transparent WebP upload matched the sender checksum and four LCD pixel samples on the physical board. The sender showed a thumbnail, retained the sticker when the picker closed, and recovered after rejecting an all-transparent image.

Simulated touch coordinates exercised **Volver** on the physical board for an envelope and a plain message. Both returned to the welcome screen and reopened with four matching LCD pixel samples. Rereading the envelope did not queue a second opening receipt. The release build reloaded the live message.


## November 25 greetings and permanent hosting

- Production firmware para-ines/2026-11-25.1 installed with two OTA application slots.
- Physical LCD captures verified both greeting names and the accented í.
- Diagnostic build tested 06:00/11:00 morning boundaries, 21:00/01:00 night boundaries, midnight continuity, daily reappearance, dismissal persistence across reboot, and no envelope open from greeting dismissal.
- Screen-off tests verified backlight blanking, consumed wake gestures over both envelope and heart controls, normal actions on a subsequent tap, unchanged LED state, and wake at the next scheduled greeting.
- Private permanent Site deployed successfully at https://para-ines-display.alfon3.chatgpt.site with R2 storage. Migrated frame bytes, revision, delivery/open/heart receipts and light setting, then removed the one-time migration endpoint.
- Production board reported its software version to the permanent relay through the USB bridge after the old tunnel and local relay were stopped.
- Board reports wifi_saved=0. Standalone Wi-Fi delivery and an actual Wi-Fi firmware download/reboot remain pending network provisioning.

## Local time: November 25

- Firmware para-ines/2026-11-25.2 changes greetings, bedtime, LED quiet hours and countdown days to the device’s local calendar.
- Physical diagnostic board passed 63 Dubai/Madrid/Canary winter/summer greeting boundary cases, spring/fall DST transitions, year rollover, midnight night-dismissal continuity and saved timezone across a reset.
- Physical screen-off, wake-consumption, greeting dismissal, bedtime and LED regression checks passed again with the local clock implementation.
- Relay unit checks cover device location hints, missing/invalid locations, manual override, fixed-offset conversion and timezone headers on unchanged (304) frame responses.
- Sites does not forward Cloudflare location metadata. The device and USB bridge instead look up their own IP timezone through HTTPS ipwho.is, once per connection/day (retry five minutes after a failed lookup), and send only the timezone to the authenticated relay. Spain’s DST rules are saved locally. Lookup failure keeps the last saved location; sender override is available.
- Final permanent deployment succeeded: source commit 35797c79d5b206b14c9941010b7ef58b07a6d748. Hosted tests confirmed Dubai IP detection with X-Timezone-Source=location and all manual modes, restoring automatic mode afterward.
- Installed production .2 on the physical board, verified flash hashes and reloaded the original frame with LCD=4/4. Published the identical image to the remote firmware endpoint. Production image is 1,535,066 bytes and contains no diagnostic gesture commands.
- Live sender API -> permanent relay -> USB bridge -> physical ESP32 roundtrips confirmed Europe/Madrid, Atlantic/Canary and automatic Asia/Dubai. Message revision, displayed/opened/hearted receipts, envelope, bedtime and LED setting stayed unchanged. Permanent sender reports .2 and Asia/Dubai. Actual Wi-Fi location discovery and Wi-Fi OTA remain untested until a network is provisioned; physical schedule tests exercised the real board with injected UTC clock values.

## Idle lights and return home: November 25

- Automatic idle LEDs changed from amber to all outputs low; unread green, important blinking red, quiet hours and manual controls retain their behavior.
- Physical .3 board GPIO readback verified automatic red=0 green=0 amber=0; manual amber, green and red each drove only the expected pin; automatic mode was restored.
- Firmware .4 adds a five-minute inactivity return for open messages. Message arrival and touch restart the timer; GIF rendering and USB clock sync do not. It does not auto-open sealed envelopes, send likes, interrupt greetings, or wake a blanked display.
- Installed and published production para-ines/2026-11-25.4. A real-time, untouched physical-board test confirmed HOME at 300.86 seconds after reset, following a restored message with four matching LCD samples. GPIO readback at home confirmed automatic red=0 green=0 amber=0. USB bridge resumed afterward.
- Sender explanation deployed successfully from Site source commit bd7a31c51a42e1b5b12b025db42462ebd5543198.

## 2026-12-22 · Wireless installation and photo delivery

- Released `para-ines/2026-12-22.1` from source commit `bf8db69` via the production HTTPS relay. The application image is 1,560,160 bytes. Its SHA-256 is `28bfd5e820ea110d76627f3d0548665e2aa724ef938a3232408544f805c4812d`. Only 12,704 bytes remain in the OTA slot.
- The display downloaded the release over Wi-Fi, changed from app0 to app1, restored its previous frame, reconnected and printed `UPDATE boot confirmed` after 30 seconds. The relay reported the matching version, Wi-Fi transport and no error. USB supplied power and serial diagnostics. No USB flash or USB frame transfer was used.
- The sender's rendering and encoding functions produced a single captioned JPEG test frame with no envelope or sound. The production relay accepted it via the sender API. The physical board reported the expected FNV-1a checksum `3e6fa697`, a live LCD check of 4/4 and a matching display receipt.
- Host-side checks covered the icon state transitions and suppressed drawing, relay round trips and rejection of a corrupted firmware image. No forced rollback, browser file picker, full album, gallery replacement or destination-network test was performed.


## 2026-12-22 · Permanent gallery over Wi-Fi

- The original display gallery contained 56 JPEGs. Backed up its 473,279-byte file privately before migration. Re-encoded copies at the original 320 × 240 resolution for safe staging.
- Installed firmware 2026-12-22.2 over Wi-Fi. The 1,563,248-byte image passed SHA-256 verification and the new boot was confirmed. The private sender and relay were deployed from Sites commit 5f336d5e7ba78fbf0db3a840d5f7bc5eb05a956e.
- The display retried a failed initial request, confirmed the 56-photo migration, confirmed 57 after a test addition via the sender API and 58 after a Chrome file-picker upload. Removed only the two test entries in Chrome. The sender and display both confirmed 56. All 56 compressed JPEGs, IDs and order matched the expected selection. The final gallery is 265,105 bytes.
- A hardware reset loaded 56 photos before reconnecting. The device acknowledged the same gallery after reconnecting, without downloading it again. The separate message revision stayed unchanged. Tested on the current network. The destination Wi-Fi and individual slideshow rendering were not verified.

## 2026-12-22 · Standalone Wi-Fi and new photo notifications

- The Air had no display serial port. The production relay received display receipts for the initial welcome and its corrected pink replacement. Device reports confirmed firmware 2026-12-22.3 over Wi-Fi. The image was 1,563,936 bytes.
- The Chrome gallery uploader added four distinct photos. The ESP32 acknowledged the 60-photo revision, 299,892 bytes. The preceding 56 JPEG checksums and IDs were unchanged. Host checks covered unseen IDs, reorder, removal and favorites. The physical LED and badge were not independently observed.
- Corrected the relay to distinguish an absent countdown setting from explicit clearing. Verified absent, configured, malformed and cleared cases on conditional frame fetches. The sender showed the restored target. The device does not report its timer value separately.

## 2026-12-22 · Touch during Wi-Fi requests

- On the Air, a local C++ harness ran the firmware's NetworkWait class against a threaded queue and semaphore substitute. During a two-second simulated request the UI callback ran 202 times, with a maximum interval of 12 ms, and detected a simulated 80 ms press and release. A further 1,000 sequential jobs returned the expected results. The synchronous fallback also ran without a worker. These are host measurements.
- Built 2026-12-22.4 with Arduino CLI. The 1,565,648-byte image passed version, size and checksum checks. Relay smoke tests covered frame delivery, firmware delivery, corrupt image rejection and countdown settings. The production upload receipt matched the local SHA-256.
- The live display fetched the release over Wi-Fi at 15:36 Madrid time. Its first report on .4 recorded 719 checks during network waits and a 16 ms maximum gap across all touch checks. The next report recorded 2,940 checks during waits and a 50 ms maximum gap. The ESP32 acknowledged the gallery and resumed firmware checks (HTTP 304) after boot confirmation. These measurements cover polling cadence, not physical gesture recognition or time to render an image.
- At 15:41 Madrid time, beyond the four-minute rollback window, the board still reported .4 over Wi-Fi with no firmware error. The next three recorded maxima were 17, 118 and 117 ms. The displayed revision, 60-photo gallery hash and January 27 countdown setting remained unchanged.

## 2026-12-22 · Photo quality, fallback Wi-Fi and replies

- The gallery optimizer on the Air compared candidate baseline JPEGs with the original 56 archived frames. It reduced mean luma squared error from 38.69 to 32.49 across that set. It replaced 46 files and kept the others byte-for-byte, including the four recent additions. The 295,016-byte result preserves all 60 IDs and their order. The board acknowledged the new hash. The LovyanGFX 1.3.0 decoder compiled on the Air decoded all 60 images at 320 × 240. A simulated remote edit filled four open slots and removed the additions.
- The display acknowledged its fallback pair on 2026-12-22.5 and reported the matching revision again after restarting on 2026-12-22.7. Destination association remains untested. No Wi-Fi credentials or gallery files are in the commit.
- Local tests exercised the encrypted handoff and deletion, drawing upload access control, retry deduplication, navigation, pixel decoding, byte-exact message renewal and rejection of a stale retry. An instrumented host build of the pad functions checked corners, a continuous stroke, dragging across controls, clear, empty send, write failure and queueing. Sender tests exercised photo scaling, unread state, opening a sketch and alert deduplication. Chrome showed alerts enabled for the production sender.
- The private relay and sender were deployed together. The board fetched the 1,569,904-byte .7 firmware via Wi-Fi, acknowledged the existing frame and gallery, then resumed firmware checks. The sender kept the January 27 noon countdown.
- After the live renewal, the device acknowledged the new revision and reported the active home screen, unread state, amber GPIO high and active timer on successive frame requests. At 16:26:47 Madrid time, beyond the four-minute rollback window, the display reported .7 over Wi-Fi without error. Physical handwriting and a real incoming browser notification were not observed.

## 2026-12-22 · Wi-Fi name and photo grid

- The .8 image is 1,571,456 bytes. It fits the 1,572,864-byte OTA slot with 1,408 bytes remaining. The private firmware upload receipt matched the local SHA-256. Future additions should check size early.
- A local host harness compiled the firmware gesture, touch, gallery navigation and Wi-Fi name functions against simulated peripherals with address and undefined behavior sanitizers. It checked the current and maximum-length network name, timeout, dismissal, disconnected state, wake and reconnect. It exercised every tile for gallery sizes 1 through 64 (2,080 selections), partial pages, both swipe directions, arrow wraparound, return to the original photo, slideshow pause, unread state, favorites, drawing entry and message access.
- LovyanGFX 1.3.0 on the host decoded every installed gallery JPEG at both 80 × 60 and 320 × 240. Regression checks passed for the drawing pad, sender, credential handoff, message renewal, remote gallery edits, timer, signed-in API separation and firmware validation.
- At 16:35:04 Madrid time, beyond the four-minute rollback window, the board reported .8 over Wi-Fi without error. The saved profile revision, 60-photo hash, message revision and countdown date matched the pre-update checks. Repeated polls reported home, unread, amber and active timer. Physical taps and visual layout on the LCD were not independently observed. Run `python3 tests/display.py` for the repeatable host navigation checks.
