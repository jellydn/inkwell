# Inkwell Apps

The reviewed community app catalog for [Inkwell](../README.md), a Linux userspace for jailbroken Kindle Paperwhite 3 and 4 devices.

The catalog is included by default from beta.8. Open Settings → Apps on a supported device and choose an app to review and install. Apps are added through pull requests after reviewing their source, release assets and compatibility.

| App | Supported devices |
| --- | --- |
| [Bluetooth](bluetooth/README.md) | Paperwhite 4 |
| [Free Books](free-books/README.md) | Paperwhite 4 |
| [RSS](rss/README.md) | Paperwhite 3 |
| [Sudoku](sudoku/README.md) | Paperwhite 4 |
| [Touchpad USB](touchpad-usb/README.md) | Paperwhite 4 |
| [Verso](verso/README.md) | Paperwhite 4 |

## Contributing an app

Open one pull request per app. Add its lowercase, hyphenated ID to `catalog/index` and supply `catalog/<id>/manifest` and `catalog/<id>/README.md`. Updates should increment the manifest version.

Follow the [manifest format and installer rules](../README.md#apps-from-a-catalog). Include:

- Exact source commit and license, with any upstream patches identified.
- Reproducible build steps, including toolchain and dependencies, and HTTPS release asset URLs with full SHA-256 digests.
- Supported Inkwell editions and Kindle boards, owned install paths, home entry and privileges or resources used.
- Hardware test results covering install, launch, exit, update and removal where applicable. Record the model, firmware and Inkwell version, and identify tests that remain outstanding.

Catalog apps execute as root. Review includes provenance, filesystem ownership, recovery behavior, and any network or device privileges. Downloaded install scripts are not part of the catalog format. Apps that expose remote input or sensitive data must use authenticated, encrypted transport with appropriate access controls.

Each app keeps its own upstream license and copyright. Inkwell's MIT license covers the catalog metadata and documentation.

## Layout

```text
index
<app-id>/
  manifest
  README.md
```

The `index` is the list of reviewed app IDs, one per line.
