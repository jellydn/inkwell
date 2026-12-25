The zip holds two folders, `linux` and `documents`. It needs about 1.5 GB of free space on the Kindle. Check the model listed in the release title before installing.

**Sleep screen updates.** Settings can choose the night sky, Dashboard, or an owner-supplied script that draws images. The PW4 edition also adds optional RTC-based refresh while suspended, off by default. Wi-Fi shutdown and startup polls more frequently on PW4 while retaining the existing timeouts. These features are available in beta; hardware validation of the final image is pending.

**Reading and reliability updates.** Books adds global reading defaults, optional font and dictionary downloads, configurable dictionary lookup card text size and font, long-press lookup within dictionary entries, and a keyboard typing fix. Faster DHCP polling improves reconnects. The image now bundles base-package upgrades needed by the current Alpine index, and shutdown retries releasing the image before rebooting.

**Optional app catalogs (beta).** Settings has an Apps screen to review, install, update and remove compatible apps from catalogs you explicitly add. The image includes no reviewed catalog yet. Apps run as root; the screen shows their source and requested permissions before installation. Quill and the games remain bundled.

**Install for the first time**

1. Unzip the file and copy both folders to the top of the Kindle's drive. Let your computer merge `documents`.
2. Eject the Kindle, open its library and tap **Inkwell: install**. The Kindle reboots into Inkwell.

**Update Inkwell that is already installed**

1. In Inkwell, open Settings and tap **Kindle UI once**, then connect the USB cable.
2. Copy both folders to the drive and replace the files that are there. Do not replace `linux/timezone` if you changed it: the zip's copy says UTC. Your Wi-Fi networks, reading places, highlights and notes are not in the zip, so they stay.
3. Eject the Kindle and restart it from its menu. It starts the new Inkwell.

**Update over Wi-Fi**

After installing an OTA-capable edition over USB, open Settings, tap **Software update**, then **Check for updates**. Older releases must be updated manually first. OTA is initially available in beta builds for testing. Inkwell downloads the newest release of its edition, checks it against `SHA256SUMS`, and installs it when the Kindle restarts. It keeps the version you had. If the new one does not reach its home screen, the Kindle opens its normal UI once, and **Inkwell: start** then brings back the version you had. Your settings and apps come with it: the home screen's apps in your order (Verso too), the Kindle's name, its SSH host key and your files in `/root`. Add other paths to `/etc/own/keep` to keep them as well. It needs about 1.3 GB of free space on the drive while it downloads and unpacks. Turn on **Beta releases** on the same screen to also get prereleases.

**Roll back**

- After an update over Wi-Fi, tap **Go back to the earlier version** in Settings → Software update, or **Inkwell: roll back** in the Kindle library. Either one restarts into the version you had before.
- To go back to an earlier build, download its zip from the Releases page and do the update steps again with it.
- To go back to the normal Kindle, open the stock UI once as above, then tap **Inkwell: off** (or **Inkwell: uninstall**) in the library.
- If Inkwell does not start, hold the power button for about 40 seconds. The Kindle restarts with its normal UI.

`SHA256SUMS` holds the zip's checksum.
