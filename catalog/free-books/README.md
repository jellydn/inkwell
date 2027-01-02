# Free Books

Browse, search and download Project Gutenberg's books. The catalog is kept on the Kindle, so only downloads need Wi-Fi. See the [screenshots and instructions](https://github.com/MitchellHayes/inkwell-apps/tree/9b1e2644d4d18f2a80403a829e1ccbe6f3c58c3c/apps/free-books). Not affiliated with Project Gutenberg.

## Build and provenance

- Source: [MitchellHayes/inkwell-apps@9b1e264](https://github.com/MitchellHayes/inkwell-apps/tree/9b1e2644d4d18f2a80403a829e1ccbe6f3c58c3c), MIT licensed.
- It compiles against unmodified Inkwell headers and stb_truetype at 7a5adec5e076bedd1cb4b16a011cd8d01ca54109. No patches.
- Toolchain: Zig 0.16.0. The result is one static ARM hard-float program.

```sh
git clone https://github.com/MitchellHayes/inkwell-apps
cd inkwell-apps
git checkout 9b1e2644d4d18f2a80403a829e1ccbe6f3c58c3c
pip install ziglang==0.16.0
./build.sh free-books
./test.sh free-books   # Linux only
```

| File | SHA-256 |
|---|---|
| `freebooks` | `67d5073999e7c43943be2e9c1bd6918d282dfb04bcfe23ef88d8c478f5634d61` |
| `LICENSES.txt` | `60d129953c83da891ef475c944075a943e6d434403344a8c64a115af2aaa20d9` |

Removing the app keeps `/mnt/us/free-books` and every downloaded book.

## Files

- Deleting removes one file, which it names first, and what Books kept about that file. With several copies, you pick one from a list that shows your place and highlights in each.
- A download never replaces a file. If its name is taken, the app offers another.

## Tests

On a Paperwhite 4:

- Version 1.0.1: deleting one of two copies kept the other's page and highlights, and a download whose name was taken was saved under another, leaving the first file as it was.
- Version 1.0.2, which changes only messages: deleting, changing the save folder, downloading the queue, and sleeping with a message showing.

On a computer:

- The catalog engine and the whole app on a pretend screen, with a small part of Project Gutenberg's catalog and 4,000 random taps.
- Deleting one of several copies left the others and their notes alone, and downloads left existing files alone, including one that appeared during the download.
- Version 1.0.0: Inkwell's `inkwell-apps` installed this entry, updated it from 0.5.1 and removed it in a scratch root. The app's folder and downloaded books survived.

The PW3 and the common edition are untested, and the manifest leaves them out.
