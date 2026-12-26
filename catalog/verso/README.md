# Verso (Inkwell PoC)

[Verso](https://github.com/ShaderCompilation/Verso) is an e-reader for jailbroken Kindles: EPUB, PDF, CBZ/CBT, FB2, TXT and Markdown, with crengine for books and FBInk for the screen. This entry is Verso 0.6.8 with [ShaderCompilation/Verso#118](https://github.com/ShaderCompilation/Verso/pull/118), which lets it run without Amazon's powerd, as under Inkwell. Verso's maintainer keeps #118 out of tree, so this build comes from the fork [jellydn/verso-inkwell](https://github.com/jellydn/verso-inkwell), which merges upstream `master` as it moves and lists its changes in `CHANGELOG.md`.

## Source

- Commit: [jellydn/verso-inkwell@5bffcc0b](https://github.com/jellydn/verso-inkwell/tree/5bffcc0bf897f050adbd7721b227c70c00ca782c), Verso `master` at b788d6cd plus the four commits of #118:
  - 395e7748 Launcher: start where lipc is missing and `/mnt/us` is noexec
  - 29e62c8d Run on a Kindle without powerd: Verso's own sleep and wake from the power button, `wlan down`/`up` around each suspend, the frontlight through sysfs
  - 92ca69c3 Read Wi-Fi from `wlan0` without powerd
  - 5bffcc0b Settings → Display → Sleep after
- Licence: AGPL-3.0. The zip has Verso's `LICENSE` and the licences of its bundled parts in `verso/licenses/`, `verso/bin/` and `verso/fonts/`.
- The release is not signed with Verso's release key, and it has no `latest.json` asset, so Verso's own updater does not pick it up.

## Build

The zip comes from Verso's `scripts/package.sh`. Checkout with submodules, on macOS (Apple silicon):

```sh
git clone --recurse-submodules https://github.com/jellydn/verso-inkwell && cd verso-inkwell
git checkout 5bffcc0bf897f050adbd7721b227c70c00ca782c && git submodule update --init --recursive
export RUSTUP_TOOLCHAIN=1.100.1   # rustc 1.100.1, with the armv7-unknown-linux-musleabihf target
VERSO_RELEASED=2026-12-25 scripts/package.sh --out pkg
shasum -a 256 pkg/verso-0.6.8.zip
```

The build uses cargo-zigbuild 0.17.1 with zig 0.17.1. `package.sh` also needs GNU `realpath` (coreutils) and `readelf` (binutils) on `PATH`. `VERSO_RELEASED` fixes the date in the zip's `latest.json`, the only part that depends on the build day. Two builds gave the same `verso` binary, and a second packaging with that date gave the same zip.

| File | SHA-256 |
|---|---|
| `verso-0.6.8.zip` | `996cfd5640cab88b0ab3db6807756604160f2d2a5c9750776d6886747a97f1d5` |

Assets: [pre-release v0.6.8-inkwell-poc2](https://github.com/jellydn/verso-inkwell/releases/tag/v0.6.8-inkwell-poc2).

## What it installs and uses

- Unpacks the zip's `verso/` folder into `/mnt/us/verso` (100 files), which it owns. The zip's `extensions/` (KUAL) and `documents/` (Amazon library launcher) parts are not installed: Inkwell needs neither.
- Keeps its books index, settings, reading state and logs in `/mnt/us/verso`. Remove keeps the files that changed after the install.
- Home entry: `Verso|book|sh /mnt/us/verso/verso.sh inkwell`.
- Runs as root. While open it takes the screen and touch, and gives them back on exit. Under Inkwell it puts the Kindle to sleep itself (writes `mem` to `/sys/power/state`), turns the frontlight off and on through sysfs, and runs Inkwell's `/usr/local/bin/wlan down` before each suspend and `wlan up` after it.
- Network: over the home screen's Wi-Fi, for what the reader asks for, such as progress sync and dictionary downloads. It turns Wi-Fi off and on only around a sleep.
- The frontlight table is measured on a PW4. On a PW3 the reader is untested.

## Tests

Kindle Paperwhite 4, firmware 5.18.1, Inkwell PW4 image built from #40 at 6c49baf with the #52 and #53 installer. The `verso` binary on the Kindle had the same hash as the one in this zip.

- Start from Inkwell home, open a book, page turns, frontlight and touch.
- Sleep on the power button and after 5 minutes idle (Sleep after), then wake on the button: the book page came back, and Wi-Fi came back with its address (Inkwell's own.log showed `wlan down` and `wlan up` around each suspend).
- Progress sync and a dictionary download over Inkwell's Wi-Fi.
- Exit back to Inkwell home with Wi-Fi up.

On a computer: the merged `inkwell-apps` read this manifest with `show`, and `install verso --expect` into a scratch root downloaded the zip, checked its SHA-256 and wrote 100 files and the home line. On the Kindle, version `0.6.8+pr118` installed into and was removed from a scratch root under `/mnt/us/linux`.

Still to test: install, update and remove into the real `/mnt/us/verso`, and a PW3. A Kindle that already has Verso in `/mnt/us/verso` from a manual install refuses the catalog install (`/mnt/us/verso/LICENSE already exists and is not this app's`); the owner must move that folder away first.
