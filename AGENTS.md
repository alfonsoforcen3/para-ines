# Para Inés

Run `npm test` on every iteration. Add a regression for each bug or feature. Use isolated fixtures for sends, drawings, notifications, Wi-Fi profiles, LEDs, and screen sessions. Keep the private production inbox and board out of automated tests.

Before an OTA release run `IMAGE="/absolute/path/to/release.bin" npm test` against the exact candidate. Check the installed version and lastSeen after the boot verification window. Keep the last known good release available. See tests/README.md and DEPLOY.md.
