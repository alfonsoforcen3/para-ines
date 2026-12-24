# Clawdy release checks

Install Node 24+, a C++17 compiler, then run `npm ci` and `npx playwright install webkit`. On a Linux CI host use `npx playwright install --with-deps webkit`. Run `npm test` from the repository root. Set WEBKIT or CXX for a custom browser or compiler. To include the actual ESP32 image set IMAGE to the binary path.

- relay.test.mjs exercises the real worker with an in-memory R2 substitute. Coverage includes role separation, frame formats and revisions, receipt deduplication, drawing history, clocks, gallery validation, profiles, lamps, countdown, push encryption, screen privacy and update integrity.
- alerts.test.mjs checks alert text and click destinations without a live push subscription.
- board.test.mjs compiles the actual sketch functions for time, gestures, lights and idle behavior against hardware.cpp and Sharing.h. Extend the stub for new peripherals. strips.cpp verifies all 76,800 panel pixels, short writes and interruption on touch or private content. No physical LCD, SPI, NVS, Wi-Fi or bootloader is emulated.
- browser.mjs drives WebKit against loopback only. Checks use generated media, the bundled dashboard, the worker and synthetic device traffic. Run the full suite before pushing or publishing. Never load production credentials into these tests.

## Physical acceptance after an update

1. Check that Device software reports the intended version with fresh check-ins beyond four minutes. Confirm no rollback.
2. On the Home Screen app, enable alerts. Check for a test notification. Close the app and verify one notification per real open, like and sketch. Tap each to verify its destination.
3. Start View live screen. Check automatic start on the next board poll without touching the board. Confirm En vivo appears and stops sharing when tapped. Compare the LCD and dashboard, including orientation, legibility and delay. Check Apagar then wake with one tap. Confirm Wi-Fi names and unfinished sketches stay private. Verify both stop controls, backgrounding the dashboard, inactivity and expiration.
4. On the next intended note, check the envelope, accents, open, like, Volver, Mensajes and Reply. Reopen the drawing from its notification and navigate both ways. Verify the board retains the correct note through a restart.
5. On a bench unit test lost Wi-Fi, queued sketches, network fallback, power loss, 05:30/11:00/21:00 transitions, bedtime, 22:00/08:00 lamp limits, midnight, DST, gallery swipes, chime and OTA rollback. Record hardware evidence separately from automated results.

## History and controls

The host harness compiles browseMessage and applyRemote from the sketch. Check the latest sealed message after browsing old notes, albums, low storage, interrupted transfers and wraparound. The local relay tests simulate 27 deliveries, check the archive cap and verify stale view, unauthorized, duplicate, and expired gestures. WebKit sends a scaled pointer drag on a mobile viewport and verifies the board command and its acknowledgement. For physical verification use navigation only, return to the initial view and verify receipts have not changed.

The reply pad test runs the firmware touch handlers with a simulated display and filesystem. It checks intersecting strokes, single dots, drawing across the toolbar, undo after clearing, bounded history, low memory, retries and the final saved bitmap.
