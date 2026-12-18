For a jailbroken Kindle Paperwhite 3 or 4. The zip holds two folders, `linux` and `documents`. It needs about 1.5 GB of free space on the Kindle.

**Install for the first time**

1. Unzip the file and copy both folders to the top of the Kindle's drive. Let your computer merge `documents`.
2. Eject the Kindle, open its library and tap **Inkwell: install**. The Kindle reboots into Inkwell.

**Update Inkwell that is already installed**

1. In Inkwell, open Settings and tap **Open the stock Kindle UI once**, then connect the USB cable.
2. Copy both folders to the drive and replace the files that are there. Do not replace `linux/timezone` if you changed it: the zip's copy says UTC. Your Wi-Fi networks, reading places, highlights and notes are not in the zip, so they stay.
3. Eject the Kindle and restart it from its menu. It starts the new Inkwell.

**Roll back**

- To go back to an earlier build, download its zip from the Releases page and do the update steps again with it.
- To go back to the normal Kindle, open the stock UI once as above, then tap **Inkwell: off** (or **Inkwell: uninstall**) in the library.
- If Inkwell does not start, hold the power button for about 40 seconds. The Kindle restarts with its normal UI.

`SHA256SUMS` holds the zip's checksum.
