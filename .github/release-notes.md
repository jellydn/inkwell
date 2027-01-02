The zip holds two folders, `linux` and `documents`. It needs about 1.5 GB of free space on the Kindle. Check the model listed in the release title before installing.

**Sleep screen updates.** Settings can choose the night sky, Dashboard, or an owner-supplied script that draws images. The PW4 edition also adds optional RTC-based refresh while suspended, off by default. Wi-Fi shutdown and startup polls more frequently on PW4 while retaining the existing timeouts. The scheduled sleep-screen update remains optional, with physical coverage documented in the README.

**Reading and reliability updates.** Books adds global reading defaults, optional font and dictionary downloads including nine e-ink Core font families, configurable dictionary lookup card text size and font, long-press lookup within dictionary entries, and a keyboard typing fix. Faster DHCP polling improves reconnects. Older PW4 firmware such as 5.12.4 gets fallback Wi-Fi driver commands for boot and suspend/resume. The image now bundles base-package upgrades needed by the current Alpine index, and shutdown retries releasing the image before rebooting.

**Optional app catalogs.** Settings has an Apps screen to review, install, update and remove compatible apps. The official catalog offers RSS on the PW3 common edition, and Touchpad USB 3 and the Verso Inkwell fork (now recognizes Books font folders) on PW4 in either edition. Optional Bluetooth keyboard pairing is available on PW4 firmware 5.12.4 (build 360278); the app refuses other firmware. App updates preserve runtime-created directories and skip busy mounts. You can also add your own catalogs explicitly. Apps run as root; the screen shows their source and requested permissions before installation. Quill and the games remain bundled.

**Books library.** The library shows titles and authors, has sorting and optional cover grids, and offers a long-press details page with manual finished/unfinished status and confirmed deletion. Status keeps reading position, bookmarks and layout intact. Search finds books by title, author and path, and optional shelves group books by folder. Settings use paginated choice menus.

**Input, arXiv and display.** Magnetic covers can sleep and wake PW3; connected Linux keyboards can type in the main text-entry apps, with cursor movement, selection, clipboard, undo and redo. arXiv adds trending papers, subject browsing and keyword search. An opt-in refresh log records display updates for ghosting diagnostics. Overlapping on-screen keyboard taps are handled in text entry, Notes and Quill; the PW4 edition avoids flashes during rapid typing. In RC.2, single-line prompts use a region-only cleanup after a longer pause and the Settings Sleep screen page flashes on entry, addressing physical RC.1 ghosting reports. RC.3 makes the full-page cleanup after discarded press feedback and the two-second regional typing cleanup shared across the affected apps. RC.2 OTA/rollback and the Settings and Browser ghosting fixes were confirmed on PW4 firmware 5.18.1. RC.3 confirmed Notes cleanup, normal finger input, stock UI handback and suspend/Wi-Fi on 5.18.1, plus injected typing tests and OTA/rollback on 5.12.4. The stable PW4 release uses the same runtime source as RC.3. Browser letters can be faint until the two-second cleanup, and some page transitions flash more often; see #8 for further display refinement.

**Experimental PW4 power saving.** Opt in on the Paperwhite 4 edition by creating `linux/power-save` and restarting. Wi-Fi powers down after two minutes idle and restarts for apps; automatic sleep is five minutes on battery. `linux/wifi.always` keeps Wi-Fi on. Remove the power-save file and restart to restore the usual policy. The optional policy was tested on PW4 firmware 5.12.4 in RC.2.

**Dashboard customization.** Add your own Dashboard rows using the optional `linux/dashboard-lines.sh` script. The example is included, and the script stays on the drive across updates.

**Install for the first time**

1. Unzip the file and copy both folders to the top of the Kindle's drive. Let your computer merge `documents`.
2. Eject the Kindle, open its library and tap **Inkwell: install**. The Kindle reboots into Inkwell.

**Update Inkwell that is already installed**

1. In Inkwell, open Settings and tap **Kindle UI once**, then connect the USB cable.
2. Copy both folders to the drive and replace the files that are there. Do not replace `linux/timezone` if you changed it: the zip's copy says UTC. Your Wi-Fi networks, reading places, highlights and notes are not in the zip, so they stay.
3. Eject the Kindle and restart it from its menu. It starts the new Inkwell.

**Common RC.4 fix.** The Wario green power/status LED is cleared before battery standby, addressing a kernel race where suspend cancels the power button’s delayed LED-off work. The patch was confirmed on a physical PW3 and experimental PW2; the released Common image still targets PW3 and PW4. Charging indicators are preserved and the PW4 path is unchanged. See #94 and #95.

**Common RC.5 fix.** On PW3, USB-attached kernel suspend could strand Hall cover events. RC.5 keeps the sleep screen awake when the Wario charger explicitly reports connected, then suspends normally after unplugging. A PW3 tester confirmed the exact patch with USB and battery power/cover sleep and wake, continuing Hall events, and stock UI handback. The final Common RC.5 image still needs physical and OTA validation. PW4 behavior is unchanged. See #83 and #96.

**Release validation**

The dedicated PW4 v1.9.0 release is promoted from the physical RC.3 tests on 5.18.1 and 5.12.4; the final versioned package is built from the same runtime source. The Common v1.8.0 candidate remains feature-frozen for physical testing on PW3 and PW4. Report the exact edition, device model and stock firmware version. Check installation or OTA from a previous beta, Home and app launch, sleep/wake and Wi-Fi reconnect, Books status and retained user data, rollback, and returning to the stock Kindle UI. On PW4, test normal behavior before enabling optional power saving; Bluetooth is optional and limited to firmware 5.12.4 (build 360278). Use a backup of your own files before testing. Hibernation and Firefox remain separate experimental proposals.

**Update over Wi-Fi**

After installing an OTA-capable edition over USB, open Settings, tap **Software update**, then **Check for updates**. Older releases must be updated manually first. OTA is available in the stable PW4 edition and the Common release candidates. Inkwell downloads the newest release of its edition, checks it against `SHA256SUMS`, and installs it when the Kindle restarts. It keeps the version you had. If the new one does not reach its home screen, the Kindle opens its normal UI once, and **Inkwell: start** then brings back the version you had. Your settings and apps come with it: the home screen's apps in your order (Verso too), the Kindle's name, its SSH host key and your files in `/root`. Add other paths to `/etc/own/keep` to keep them as well. It needs about 1.3 GB of free space on the drive while it downloads and unpacks. Turn on **Beta releases** on the same screen to also get prereleases.

**Roll back**

- After an update over Wi-Fi, tap **Go back to the earlier version** in Settings → Software update, or **Inkwell: roll back** in the Kindle library. Either one restarts into the version you had before.
- To go back to an earlier build, download its zip from the Releases page and do the update steps again with it.
- To go back to the normal Kindle, open the stock UI once as above, then tap **Inkwell: off** (or **Inkwell: uninstall**) in the library.
- If Inkwell does not start, hold the power button for about 40 seconds. The Kindle restarts with its normal UI.

`SHA256SUMS` holds the zip's checksum.
