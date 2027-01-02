<h1 align="center"><img src="docs/images/inkwell-logo.png" width="480" alt="Inkwell"></h1>

Featured on Hackaday: [It's Alpine Linux, On A Kindle Paperwhite 3](https://hackaday.com/2026/11/06/its-alpine-linux-on-a-kindle-paperwhite-3/) (6 November 2026).

Inkwell is a small Linux system of its own for the jailbroken Kindle Paperwhite 3 and Paperwhite 4. Amazon's bootloader and kernel still start the device, and everything after that is replaced: the home screen, the apps, Wi-Fi, USB networking and SSH all come from an Alpine Linux userspace built for the e-ink panel.

It has a chatbot called Quill that runs a language model on the Kindle itself with no internet, and in the terminal Quill writes and runs code. It reads EPUB and PDF books, keeps arXiv papers for reading offline, and plays Doom, chess and the first version of Minecraft. It also has a reading web browser, notes, a sketchpad and a falling-block game called TriKing. You install it by copying one folder to the Kindle and tapping one item in the library, and one more tap brings the normal Kindle back.

<p align="center"><img src="docs/images/home.png" width="380" alt="The Inkwell home screen with a serif clock, thirteen app icons and a frontlight slider"></p>

These clips are from a real Kindle Paperwhite 3. Some are sped up, and each caption says by how much.

| Quill | Doom | Minecraft |
| :---: | :---: | :---: |
| <img src="docs/clips/quill.gif" width="260" alt="Quill writing an answer to who are you, word by word"> | <img src="docs/clips/doom.gif" width="260" alt="Doom being played with the on-screen d-pad and Fire button"> | <img src="docs/clips/minecraft.gif" width="260" alt="Walking and building in Minecraft on the e-ink screen"> |
| An AI chatbot that runs offline (4x speed) | The shareware episode with touch controls (1.25x) | rd-132211, dithered for e-ink (1.15x) |

| Waking up | Browser | Sketch |
| :---: | :---: | :---: |
| <img src="docs/clips/wake.gif" width="260" alt="The Kindle waking from the night-sky sleep screen to the home screen"> | <img src="docs/clips/browser.gif" width="260" alt="Turning the pages of a GitHub profile in the browser"> | <img src="docs/clips/sketch.gif" width="260" alt="Drawing a figure with a finger and saving it"> |
| From the sleep screen to home (real time) | GitHub, in pages you turn (1.5x) | Drawing with a finger (3x) |

## What is on it

- **Quill** is a chatbot that runs SmolLM2 through llama.cpp on the Kindle's own processor. It writes its answer word by word at about 1.7 words per second with the quick model, and a slower smart model can be added. Nothing leaves the device.
- **Books** reads EPUB, PDF, MOBI, FB2 and text files from the `documents` folder through MuPDF. Books reflow to eight font sizes, and PDFs are shown with their margins trimmed, or in a Columns mode that cuts a two-column paper into strips the width of the screen. You tap the right of the page to go on and the left to go back. The top opens a page slider, the table of contents and bookmarks, and every book reopens on the page where you left it. **Aa** in the menu sets the font, line spacing and margins, darker text for thin type, how often the page flashes, in the Paperwhite 4 edition, where a book can also lie sideways with the Kindle turned to the right or left. Hold a word for half a second to look it up in your dictionaries, or tap the magnifier in the menu to type one. Drag after the hold to highlight a passage or add a note, and export them all for a computer.
- **Comics.** Books also opens CBZ and CBT comics. They open in a Panels view: each page is shown whole, then panel by panel, each zoomed to fill the screen, in reading order. Inkwell finds the panels itself from the gutters between them, white or black. **Whole page** in the menu turns it off for that comic, and greys are dithered so shading doesn't come out in bands.
- **Dashboard** is a page to leave on: a clock, the weather now and for the next days, your calendars, and lines and buttons from a small server on your computer, such as its load or a button that locks its screen. While it is open the Kindle doesn't go to sleep by itself, so it keeps itself up to date. It can also be the sleep screen, and on a Paperwhite 4 can update itself while the Kindle sleeps. [The Dashboard](#the-dashboard) explains how to set it up.
- **arXiv** opens on [Hugging Face Trending](https://huggingface.co/changelog/trending-papers), a list based on recent GitHub stars that leans toward AI research. The Kindle requests this public list from Hugging Face and caches it for six hours. **Subjects** lists recent papers by topic. Search by keywords or enter a paper number such as `1706.03762`. Searches, subjects and number lookups go to arXiv. Tap a title for the abstract. **Save offline** downloads the PDF to the `arxiv` folder and opens it in Books. **Saved** works without Wi-Fi, even while the list loads.
- **Library** browses the OPDS catalogue of a library server on your network, such as [BookOrbit](https://bookorbit.app), Calibre-Web or Kavita. It opens the catalogue's shelves, searches it when the server offers a search, and **Download and read** saves a book to the `documents` folder and opens it in Books. [The Library](#the-library) explains how to set it up.
- **Doom** is the original shareware episode. The game is drawn into the top of the screen, dithered to black and white so each frame can use the fastest refresh, and played with an on-screen d-pad, Fire and Use buttons.
- **Minecraft** is rd-132211, the first version of Minecraft from 2009, through [rdgeneric](https://github.com/pragyaangaur/can-it-run-minecraft). You can walk, dig and place blocks.
- **TriKing** is a falling-block game where every piece has three cells. You tap the board to rotate, drag to move and flick down to drop.
- **Browser** fetches a page, keeps the headings, paragraphs and links, and lays them out as pages you turn. It searches with Bing.
- **Chess** plays against Inkwell's own engine, a small alpha-beta search written for this processor. Easy answers at once, Medium thinks for up to two seconds and Hard for up to six. You can play either colour and take moves back, and the game is saved to the `chess` folder, so you can carry on later.
- **Terminal** runs a shell on the Kindle with an extra row of keys for Esc, Tab, Ctrl and the arrows. It handles full-screen programs such as `vi` and `top`, and `ssh` connects to the computer on the other end of the USB cable. Hiding the keyboard shows the whole screen. Python 3 is installed, and `inkfetch` prints a system card with a Mandelbrot set that the Kindle works out itself.
- **Quill in the terminal.** Typing `quill` there starts a coding assistant. You ask for a program in plain words, `/run` runs the code from the last answer with Python or `sh`, `/fix` sends its error back for a corrected version, `/save` writes it to a file and `/read` shows Quill one of your files. `quill --run "question"` answers once and runs the code straight away. It uses Qwen2.5 Coder 0.5B when that model is installed, which writes about half a word per second, so a short program takes a few minutes.
- **Keyboards.** Any keyboard the Kindle's Linux knows types in Notes, Quill, Terminal, the passcode screen and every text box. The on-screen keyboard handles overlapping taps in text fields, Notes and Quill. On the PW4 edition, text fields, Notes and Quill clean up the changed region after a two-second typing pause. The on-screen keyboard hides while a physical keyboard is connected; tap a text box to bring it back. Inkwell does not connect Bluetooth keyboards by itself: that takes an app.
- **Editing.** With a keyboard, Ctrl+A, C, X, V, Z and Y work in Notes, Quill and every text box, and Shift with the arrows selects. Terminal pastes with Ctrl+Shift+V.
- **Notes** saves plain text files to the `notes` folder on the Kindle's drive, so you can read them on a computer.
- **Sketch** is a drawing pad that saves pictures to the `sketches` folder.
- **Wi-Fi** scans for networks and joins them with the on-screen keyboard.
- **SSH** lets another computer on the same Wi-Fi log in to the Kindle. It shows the address and port to connect to, sets a password, and can keep SSH working while the Kindle sleeps. [SSH over Wi-Fi](#ssh-over-wi-fi) has the details.
- **Settings** restarts or powers off the Kindle, opens the normal Kindle UI once, picks the sleep screen, sets a passcode, draws the battery over the last day, and shows memory and storage.

The home screen also has a clock, the date, the battery and a frontlight slider. To move an app, drag it onto another place. The Kindle sleeps after 15 minutes without a touch in any app, or when you press the power button on the home screen or in Books, and it shows a night sky while it sleeps, or another [sleep screen](#the-sleep-screen) such as the Dashboard. On a Paperwhite 3, apps using Inkwell’s shared input handling can sleep and wake with a magnetic cover when the kernel delivers the Hall events. A Common RC.3 test found missing Hall events on one boot; a normal Inkwell restart on battery restored cover sleep and wake ([report #83](https://github.com/pragyaangaur/inkwell/issues/83)). The trigger is still unknown. When it wakes, the app is just as you left it. With Wi-Fi on, the clock sets itself from the network. In the PW4 edition, the experimental power-saving mode is off by default. To enable it, create an empty file named `linux/power-save` on the Kindle drive and restart Inkwell. Wi-Fi turns off after 2 minutes unused, comes back when an app needs it, and stays on with the cable connected, SSH over Wi-Fi enabled, or the Terminal or a third-party app open. Idle sleep is shortened to 5 minutes on battery. The `linux/wifi.always` file keeps Wi-Fi on while retaining the shorter sleep timeout. Background network scripts can run `wifi-auto need` before accessing the network, and `curl` does this automatically. Remove `linux/power-save` and restart to restore the usual power policy.

| Books | arXiv | PDF in Columns mode |
| :---: | :---: | :---: |
| <img src="docs/images/books.png" width="250" alt="A page of Alice in Wonderland in Books"> | <img src="docs/images/arxiv.png" width="250" alt="The arXiv page for Attention Is All You Need with its abstract and a Save offline button"> | <img src="docs/images/pdf-columns.png" width="250" alt="A paper's introduction zoomed to the full width of the screen"> |

| Chess | Terminal | Settings |
| :---: | :---: | :---: |
| <img src="docs/images/chess.png" width="250" alt="A chess game in the opening, with Inkwell having played Nc6"> | <img src="docs/images/terminal.png" width="250" alt="The terminal running top, with the extra keys above the keyboard"> | <img src="docs/images/settings.png" width="250" alt="Settings with a graph of the battery over the last day"> |

| Quill | TriKing | Sleep screen | Notes | inkfetch |
| :---: | :---: | :---: | :---: | :---: |
| <img src="docs/images/quill.png" width="150" alt="Quill answering a question about asteroids"> | <img src="docs/images/triking.png" width="150" alt="TriKing, a falling-block game with three-cell pieces"> | <img src="docs/images/sleep.png" width="150" alt="A crescent moon over hills with the words Inkwell is asleep"> | <img src="docs/images/notes.png" width="150" alt="A note being typed with the keyboard"> | <img src="docs/images/inkfetch.png" width="150" alt="inkfetch in the terminal, a system card above a Mandelbrot set drawn in text"> |

## Install

You need a **Kindle Paperwhite 3** (the 7th generation, from 2015) or a **Kindle Paperwhite 4** (the 10th generation, from 2018) that is already jailbroken. [kindlemodding.org](https://kindlemodding.org) explains how to jailbreak it, for example with WinterBreak. The original Inkwell was built and tested on a Paperwhite 3 with firmware 5.16.2.1.1, and the port on a Paperwhite 4 with firmware 5.18.1. It needs about 1.5 GB of free space. Choose the release for your device below. Both editions use the same source tree and the common edition detects the model at boot. The PW4 edition checks its target at boot and returns to the stock UI if PW4 detection fails.

| Device | Recommended release | Hardware coverage |
| --- | --- | --- |
| Paperwhite 3 (7th gen, 5.16.2.1.1) | [v1.6.0 common](https://github.com/pragyaangaur/inkwell/releases/tag/v1.6.0) or [v1.2.0](https://github.com/pragyaangaur/inkwell/releases/tag/v1.2.0) | v1.2.0 booted and tested from scratch; v1.6.0 hardware testing pending |
| Paperwhite 4 (10th gen, 5.18.1, 5.16.10.0.1 and 5.12.4) | [v1.9.0 PW4](https://github.com/pragyaangaur/inkwell/releases/tag/v1.9.0) or v1.6.0 common | v1.7.0 and v1.9.0-beta.3 booted on 5.16.10.0.1; Books, Browser, Wi-Fi suspend/resume, stock UI and OTA to beta.5 tested ([report #48](https://github.com/pragyaangaur/inkwell/issues/48)); 5.12.4 Wi-Fi suspend/resume and restart tested on beta.9 with [the fallback scripts](https://github.com/pragyaangaur/inkwell/pull/58); 5.18.1 rollback and OTA to 1.9.0-rc.2 preserved owner files and app order, and Settings/Browser display fixes were confirmed ([report #79](https://github.com/pragyaangaur/inkwell/issues/79)) |
| Paperwhite 2 (6th gen) | Unsupported | [Scaling and startup issue #5](https://github.com/pragyaangaur/inkwell/issues/5) |
| Kindle Basic (KT2) | Unsupported | [Compatibility question #84](https://github.com/pragyaangaur/inkwell/issues/84) |
| Kindle Basic 4 (KT4) | Unsupported | [Display support request #7](https://github.com/pragyaangaur/inkwell/issues/7) |
| Paperwhite 5 (11th gen) | Unsupported | [Framebuffer and stock recovery report #10](https://github.com/pragyaangaur/inkwell/issues/10) |

v1.4.0 adds custom typography, dictionaries, highlights and notes on the existing PW3/PW4 display paths. v1.5.0 adds landscape reading and the revised E Ink refresh and typing policy for the PW4. v1.5.1 includes [the PW4 Wi-Fi suspend/resume fix](https://github.com/pragyaangaur/inkwell/pull/24), which the contributor tested on firmware 5.18.1. v1.6.0 and v1.7.0 add OPDS Library, an optional passcode, a 20-app home grid, touch-node discovery and a two-hour limit on keeping SSH awake. Hardware reports with the model, firmware, release version and the result of returning to the stock UI are welcome.

**Release status.** [v1.9.0 (PW4)](https://github.com/pragyaangaur/inkwell/releases/tag/v1.9.0) is the stable dedicated Paperwhite 4 release, promoted from the hardware-tested v1.9.0-rc.3 with unchanged runtime source. [v1.8.0-rc.5 (common)](https://github.com/pragyaangaur/inkwell/releases/tag/v1.8.0-rc.5) remains feature-frozen for physical validation on PW3 and PW4. Test the edition for your model, with optional PW4 power saving off initially, and report the model, firmware, version, install/update method, sleep/wake, Wi-Fi, rollback and stock UI results in [#79](https://github.com/pragyaangaur/inkwell/issues/79).

| Device and edition | Current release hardware coverage |
| --- | --- |
| PW3 common, 5.16.2.1.1 (build 409747) | RC.3 manual USB upgrade from customized v1.2.0, ZIP checked; actual Home and boot script match. Boot, Wi-Fi/SSH, retained reading/RSS data and book/article renderer passed. Magnetic cover initially failed on one boot with no Hall interrupt or event. A normal restart on battery restored two Home and one Settings cover sleep/wake cycles, with Wi-Fi SSH working after Home wakes ([#83 follow-up](https://github.com/pragyaangaur/inkwell/issues/83#issuecomment-8261574337)); the trigger remains unknown. Stock UI handback, power-button suspend/wake, OTA/rollback and fresh catalog installation pending on this device. [Hardware report](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8261330242) |
| PW3 common, 5.16.2.1.1 (second tester) | Fresh USB install of Common RC.3, Home, Books/page turns, power-button sleep/wake and stock UI handback passed. Magnetic cover unavailable. [Hardware report #82](https://github.com/pragyaangaur/inkwell/issues/82#issuecomment-8263523099), [confirmation](https://github.com/pragyaangaur/inkwell/issues/82#issuecomment-8263660368) |
| PW3 common (third tester), 5.16.2.1.1 (build 4097470002) | RC.3 boot, stock UI once and return, touch/frontlight, power-button sleep/wake, EPUB/PDF with page/bookmark retention, bundled apps and keyboard passed. Cover sleep generally works; rapid cover transitions can leave the standby screen visible. Intermittent power LED after button standby resolved by the RC.4 patch in a physical PW3 and experimental PW2 test ([#95](https://github.com/pragyaangaur/inkwell/pull/95#issuecomment-8289565226)). Published RC.4 boot, Books, ordinary button/cover sleep and wake, and green LED passed. Two USB-associated cover failures were then reproduced on the PW3: closing the cover before plugging in USB, opening it, and closing/opening it again left the standby screen stuck, with even a short power press unable to wake it (three trials); plugging in USB with the cover open, cycling power-button sleep/wake, then closing the cover left the screen on, including after unplugging USB. Later diagnostics isolated the failure to USB-attached suspend; the workaround in #96 passed exact-commit PW3 power/cover, unplug-to-suspend and stock UI handback tests ([confirmation](https://github.com/pragyaangaur/inkwell/issues/83#issuecomment-8293786184)). RC.5 includes the fix; the full published image still needs validation. [RC.3 report](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8288909870), [RC.4 stuck standby](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8290929437), [RC.4 cover no longer sleeps](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8291098489), [model and logs](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8292403226) |
| PW4 common | Full-image RC report pending. |
| PW4 dedicated, 5.12.4 (build 360278) | RC.2 and RC.3 OTA and rollback, stock UI handback, retained owner data; on RC.2, suspend/Wi-Fi, Books, OPDS, apps, games, optional Bluetooth and power saving passed. On RC.3, Notes, Browser and Quill typing passed using injected taps, with no lost letters in the Notes test. [Hardware report](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8228099745) |
| PW4 dedicated, 5.18.1 | RC.2 OTA and rollback with retained data; RC.3 physical finger-input, Notes page cleanup, stock UI handback and two suspend/Wi-Fi cycles passed. No input stall reproduced. Browser text can be faint until the two-second cleanup and some page changes now flash more often. The published stable 1.9.0 ZIP also passed a fresh USB install and first boot to Home on an 8 GB PW4, build 441761 025 ([stable report](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8260993626)). [Hardware reports](https://github.com/pragyaangaur/inkwell/issues/79) |
| PW4 dedicated, 5.16.10.0.1 | Older release and beta successfully tested; RC report pending. [Hardware report](https://github.com/pragyaangaur/inkwell/issues/48) |

1. Download the `Inkwell` zip file from the release for your device in the table above and unzip it. It contains two folders, `linux` and `documents`.
2. Connect the Kindle to your computer with a USB cable, so it shows up as a drive.
3. Copy both folders to the top of the Kindle's drive. The `documents` folder already exists there, so let your computer merge the two.
4. Eject the Kindle and unplug it.
5. Open the Kindle's library and tap **Inkwell: install**.

The Kindle reboots, shows the Inkwell splash for a moment and opens the home screen within about 20 seconds. From then on it starts Inkwell every time it boots.

## Use

Tap an app to open it, and tap the round arrow in the top left corner to go back. In Quill and the three games the power button also goes back to the home screen. On the home screen the power button puts the Kindle to sleep, and pressing it again wakes it.

**Wi-Fi.** Open Wi-Fi, tap **Scan**, tap your network and type its password. Inkwell remembers it in `linux/wifi.conf` and joins it at every boot. Wi-Fi is needed for the browser, arXiv, `getmodel` and setting the clock.

**The smart model.** Quill comes with the quick model (135 million parameters). The smart model, SmolLM2 360M, knows more and writes about 0.7 words per second. With Wi-Fi on, open Terminal and type `getmodel smart`. It downloads the model from [Hugging Face](https://huggingface.co/bartowski/SmolLM2-360M-Instruct-GGUF) (220 MB), checks it and puts it in `linux/models`, and the **quick** button in Quill then switches between the two. The first chat with each model takes a little longer while Quill prepares it.

**The coding model.** For coding in the terminal, type `getmodel coder`. It fetches the Q4_0 file of [Qwen2.5 Coder 0.5B Instruct](https://huggingface.co/bartowski/Qwen2.5-Coder-0.5B-Instruct-GGUF) (340 MB), which took about five minutes on the Kindle. If a download stops, running the same command again carries on where it stopped. Without Wi-Fi, you can download a model on a computer from those pages and copy it into `linux/models` under the name `smollm2-360m-q4_0.gguf` or `qwen2.5-coder-0.5b-q4_0.gguf`. Without the coder model, `quill` in the terminal uses the SmolLM2 models, which are much weaker at code. `QUILL_MODEL=quick quill` picks the fast 135M model anyway, and `smart` or `coder` pick the others. On the Kindle, the coder model wrote a correct Fibonacci program in about ten minutes, three of them spent preparing its prompt the first time.

**Books.** Copy EPUB, PDF, MOBI, FB2 or text files into the `documents` folder on the Kindle's drive, and they appear in Books. Your place, font size, orientation and bookmarks for each book are kept in `linux/reader`. Books shows titles and authors from book metadata. Choose **Sort** to order by last read, title, author or newest file, or switch to a cover grid. The magnifier searches titles, authors and paths, and **Sort → Folders → Show** groups first-level folders into shelves. Hold a book for details, Open, **Mark finished / Mark unfinished**, or confirmed Delete. Reading status persists separately from your page, bookmarks and layout. Delete removes the file and its Inkwell reading state; other reader applications’ sidecar folders remain. Covers are cached in `linux/reader`. To read in another font, copy its TTF or OTF files into the `fonts` folder on the Kindle's drive, where the stock Kindle reader keeps custom fonts, and pick it under **Aa**. Each folder in it is one family, such as `fonts/Literata/`. Loose files are grouped by name, like `Literata-Regular.ttf`, `Literata-Bold.ttf` and `Literata-Italic.ttf`. Variable fonts such as `Literata[opsz,wght].ttf` work too. Fonts embedded in a book are replaced only while a font other than **Book's own** is picked. **Get fonts** in Books Settings downloads the Google Fonts families and nine [ebook-fonts](https://github.com/nicoverbruggen/ebook-fonts) Core families tuned for e-ink. The Verso catalog app also recognizes those downloaded font folders.

**Reading academic PDFs.** If paper text is too small, tap the top of the page and select **Columns**. On the PW4 edition, also select **Aa → Orientation** and turn the screen sideways for a wider reading view. Landscape alone fits the whole page; combining it with Columns lets the page be read in screen-wide sections. A contributor confirmed this combination made text readable on a PW4 (firmware 5.18.1) with arXiv paper 2612.02442.

**Dictionaries.** Books looks words up in StarDict dictionaries, the kind KOReader and GoldenDict use. Copy each dictionary's `.ifo`, `.idx` and `.dict` or `.dict.dz` files into a `dictionaries` folder in `documents`, one folder per dictionary if you like. Dictionaries already in KOReader's `koreader/data/dict` are found too. With no dictionary yet, the card offers **Download**, which fetches WordNet, an English dictionary (10 MB), over Wi-Fi. Hold a word on the page and its entry opens in a card over the other half of the page. **More** shows the rest of a long entry, then the next dictionary's, and **Look up** types another word. In the beta releases, **Books → Settings → Dictionaries → Card text** adjusts the size and font of lookup entries. Hold a word in the entry to look it up in the same card.

**Highlights and notes.** Hold a word, then drag to stretch the selection over a passage. When you lift your finger, a bar offers **Highlight**, **Note** and **Look up**. Highlighted passages are shaded grey, with a dot after those that have a note, and they stay on the right words when you change the font, size, margins or orientation. **Highlights** in the menu lists the book's passages, to go to one, edit its note or delete it. Its first row exports every book's highlights and notes to `Inkwell Clippings.txt` in `documents`, in the format of the stock Kindle's `My Clippings.txt`. Each book's highlights are kept in `linux/reader`, in a `.notes` text file beside its reading state.

**The time zone.** Inkwell uses UTC until you tell it otherwise. Open `linux/timezone` on the Kindle's drive and replace `UTC` with your zone name, for example `Europe/London`, `America/New_York` or `Asia/Kolkata`. It takes effect at the next boot.

**Passcode.** In Settings, tap **Passcode**, then **Set a passcode**, and type 4 to 8 digits twice. From then on the Kindle shows a keypad at boot and when it wakes, in every app, until the code is typed. After a sleep shorter than 5 minutes it wakes without asking. On the same page you can change that to **Never**, **1 min** or **15 min**. It always asks at boot, and after a wrong code was typed before the sleep. After five wrong codes in a row the keypad waits 30 seconds, then twice as long after each further wrong code, up to five minutes. Nothing is deleted. **Change passcode** and **Turn off passcode** ask for the current code first. Only a salted hash of the code is kept, in `linux/passcode` on the Kindle's drive, with the sleep setting in `linux/passcode-grace`, so both stay across updates. If you forget the code, delete that file: press the power button while the Inkwell splash shows at boot, which opens the normal Kindle UI once, then plug in the cable and delete `linux/passcode` from the drive. With SSH, `rm /mnt/us/linux/passcode` does the same. The passcode only keeps someone from picking up the Kindle and using Inkwell. It does not encrypt anything: your books and notes stay readable over USB in the normal Kindle UI and over SSH, and the normal Kindle UI itself is not locked.

**Ghosting (PW4 edition).** E-ink keeps a faint trace of earlier pages. Inkwell flashes the whole screen when an app opens or closes, and after every few pages. Tap the clock on the home screen, or the page number in Books, to flash it at any time. **Aa** in Books sets its own interval. To flash more or less often, copy `linux/display.conf.example` on the Kindle's drive to `linux/display.conf` and set `full_refresh_pages`. To report a ghost, also set `refresh_log = yes`: each screen update then goes to `/tmp/refresh.log` (app, region, waveform and why it flashed, no screen text), so the update that left the ghost can be found.

**SSH to your computer.** On a Mac, turn on Remote Login in System Settings, under General and then Sharing. In the Terminal app, `ssh yourname@192.168.15.201` then connects to the Mac over the USB cable. The address is the one Inkwell hands the computer, and Linux computers work the same way with their SSH server running.

**Your files.** Notes are in `notes`, sketches are in `sketches`, arXiv papers are in `arxiv`, chess games are in `chess` and Doom saves are in `doom` on the Kindle's drive. While Inkwell runs, the USB port is a network link, so to reach the drive you open the normal Kindle UI once (below) and plug in the cable. With SSH over Wi-Fi on, `scp -P 2022 book.epub root@<address>:/mnt/us/documents/` copies a file to the drive without leaving Inkwell.

## The Dashboard

The Dashboard reads its settings from `linux/dashboard.conf` on the Kindle's drive. The release has `linux/dashboard.conf.example` next to it: copy it to `dashboard.conf` and fill in what you want. Anything left out is just not shown.

- **Calendars.** `ics = ` and the calendar's secret address in iCal format, one line per calendar. Google Calendar has it in the calendar's settings as "Secret address in iCal format". Repeating events, moved and cancelled ones, all-day events and time zones are handled. `days = 3` sets how many days are shown.
- **Weather.** `latitude`, `longitude` and `place` (just the name shown). It comes from [Open-Meteo](https://open-meteo.com), which needs no account. `units = imperial` gives Fahrenheit and mph.
- **Your computer.** Run `python3 tools/dashboard-server.py` from this repository on your computer. It prints a `server =` and a `token =` line to put in `dashboard.conf`. The Kindle then shows the lines its `info()` returns and a button for each entry in its `ACTIONS`, which run a command on the computer when tapped. It comes with no buttons, and commented examples show how to add some. It needs only Python 3, and every request must carry the token, which it keeps in `~/.config/inkwell/dashboard-token`. The token travels unencrypted, so keep it to a network you trust. The script's comments describe the two requests, if you'd rather write your own server.
- **Lines from the Kindle itself.** `linux/dashboard-lines.sh` on the drive adds rows of your own, such as reading progress or numbers from another device on your network, without a computer serving them. The release has `linux/dashboard-lines.sh.example`: copy it to `dashboard-lines.sh` and change it. It runs as root with `sh` at each fetch, for up to 30 seconds. Only use scripts you trust. It can print up to 16 displayed rows via `srvtitle` and `line` rows split by tabs. The rows show after your server's lines, or on their own without a server. The script is on the drive, so an update over Wi-Fi keeps it.
- **Turning it.** The round arrow at the top turns the page for a Kindle lying on its side on a stand: upright, then turned a quarter to the left, then to the right. Lying down, the clock, weather and forecast take the left half and the calendar and your computer the right. The Paperwhite 3 and 4 have no accelerometer, so it doesn't turn by itself, and the choice is remembered in `linux/dashboard.rotation`.
- **Sleep screen.** Pick **Dashboard** in Settings, under **Sleep screen**, to show it instead of the night sky while the Kindle sleeps, with the weekday in place of the clock. On a Paperwhite 4 it can also wake to update while the Kindle sleeps, as [The sleep screen](#the-sleep-screen) describes. `sleep_screen = yes` in `dashboard.conf`, from before that setting existed, still works until a sleep screen is picked in Settings.

Everything is fetched again every `refresh_minutes` (15 by default) while the Kindle is awake, and tapping the line at the bottom fetches it now. The Kindle needs Wi-Fi for all of it. Leaving the Dashboard open keeps the Kindle from suspending, which uses noticeably more battery than sleeping, so keep it on the charger if it stays up for days.

## The sleep screen

In Settings, **Sleep screen** picks what the Kindle shows while it sleeps:

- **Night sky**, the default, drawn by the Kindle itself.
- **Dashboard**, as [The Dashboard](#the-dashboard) sets it up.
- **Your script**, `linux/sleep.sh` on the Kindle's drive, which can show anything. The release has two examples next to it: `sleep.sh.example` shows a picture from a web address, such as a dashboard that a server on your network renders to an image, and `sleep-slideshow.sh.example` shows the pictures in a `pictures` folder on the drive one after another, without Wi-Fi. Copy one to `sleep.sh` and change its first lines.

Picking one shows it for a few seconds, the way the Kindle will draw it, and says if it drew nothing. Until it draws something, the night sky shows instead.

**Update while asleep** on the same page is **Off** by default and is currently available in the PW4 edition only (until the common edition and Paperwhite 3 RTC wake behavior have been tested). Turning it on sets how often the Kindle wakes to run the sleep screen again: every 15 or 30 minutes, every hour or 3 hours. A wake alarm on the Kindle's clock wakes it, the sleep screen updates itself, and the Kindle suspends again, without the frontlight. Each wake keeps the Kindle up for as long as the update takes, so a shorter interval uses more battery, and the `Suspend` and `Resume` lines in `linux/battery.log` show how much. Below 5% battery the Kindle stays asleep. The power button wakes the Kindle as usual, also while an update is running.

The choice is kept in `linux/sleep.conf` on the drive, as `sleep_screen =` and `refresh_minutes =` (`0` when left out), so it stays through updates.

**Writing a sleep screen.** `sleep_screen =` is the full path of a program or shell script, or the name of one in `/usr/local/bin` such as `dashboard`. The Kindle runs it as `root` with Inkwell's full privileges, so only use scripts you trust. It is called with `sleep` as the Kindle goes to sleep, and (in the PW4 edition, when `refresh_minutes` is turned on) with `wake` each time the wake alarm wakes it. It draws on the screen itself, and `show-picture <file>` puts a PNG, JPEG or PGM picture on the screen, as large as fits. After `sleep` it exits 0 once something is on the screen; anything else, and the night sky is drawn. Each run may take up to 90 seconds, and keep `sleep` quick, since the Kindle waits for it before it sleeps. Wi-Fi comes back a few seconds after a wake, and `wait-online` waits for it (up to 45 seconds, or the number given). A script on the drive runs with `sh`, and anything it saves on the drive stays. `dashboard --sleep` continues to work as an alias for `dashboard sleep` for custom scripts.

Waking by the alarm to update was tested on a Paperwhite 4, with a sleep screen fetching every 2 minutes. The rest has host tests and has not been run on a Kindle yet, so reports are welcome.

## Updating over Wi-Fi

OTA is available in [v1.9.0 (PW4)](https://github.com/pragyaangaur/inkwell/releases/tag/v1.9.0) and [v1.8.0-rc.5 (common)](https://github.com/pragyaangaur/inkwell/releases/tag/v1.8.0-rc.5). Install an OTA-capable build for your edition over USB first. A [physical PW4 report](https://github.com/pragyaangaur/inkwell/issues/48) confirms OTA from beta.3 to beta.5 and retained owner settings; [RC.2 testing](https://github.com/pragyaangaur/inkwell/issues/79) confirms rollback to beta.12 and OTA to the RC on firmware 5.18.1, with retained data. A [second physical PW4 report](https://github.com/pragyaangaur/inkwell/issues/79#issuecomment-8228099745) confirms OTA and rollback across RC.2 and RC.3 on firmware 5.12.4, with retained owner data. Physical scheduled wake and PW3 OTA still need testing.

In Settings, tap **Software update**, then **Check for updates**. Inkwell asks GitHub for the newest release of its own edition, common or PW4, downloads it, and checks it against the release's `SHA256SUMS` before it keeps anything. The update installs at the next restart. It goes next to the running system, never over it, and the version it replaces stays on the drive as `linux/alpine.img.old`.

If the new version does not reach its home screen, the Kindle opens its normal UI once, and the next **Inkwell: start** brings back the version you had. To go back later, tap **Go back to the earlier version** on the same screen, or **Inkwell: roll back** in the Kindle library. Both the installed edition and the target release must include OTA rollback support. Install the first OTA-capable build over USB; earlier releases cannot be installed through OTA. Your settings and apps go with the update. Everything in `linux/` on the drive stays where it is, and from inside the system the update takes the home screen's apps in your order, including ones you added such as Verso and their programs, the Kindle's name, its SSH host key and your files in `/root`. Apps the new release no longer ships drop off the home screen, and its new apps appear at the end. Release apps you removed stay removed. To keep anything else, such as a program you installed, add its path to `/etc/own/keep`. The update copies all of this when it downloads, and again when Inkwell restarts or powers off.

Turn on **Beta releases** on the same screen to also get prereleases, such as `1.6.0-beta.1`. A beta channel still takes a newer stable release. The choice is the file `linux/update-beta` on the drive, so it stays through updates. An image updates from the GitHub repository that built it, so a fork's releases update from the fork. Each release on GitHub also runs a check in the `update-over-the-air` job: it downloads the release with the real updater, opens it, carries an owner's settings and apps into it, and lets the release's own `boot.sh` install it, confirm it and roll it back.

## The Library

The Library reads its settings from `linux/library.conf` on the Kindle's drive. Copy `linux/library.conf.example` from the release to `library.conf` and set `url =` to the address of your server's OPDS catalogue, such as `http://192.168.1.10:8765/api/v1/opds` for BookOrbit or `http://192.168.1.10:8083/opds` for Calibre-Web. Servers that ask for a login also need `user =` and `pass =`. BookOrbit wants an OPDS user from its settings, not your web login. The login travels unencrypted over `http://`, so keep it to a network you trust or use HTTPS. Library sends the configured login only when requesting URLs on the configured origin.

Books are saved under their title with the ending for their format, preferring EPUB, then PDF, MOBI, FB2, CBZ and text. A book already in `documents` says "on device" and opens without Wi-Fi. Over SSH, `library --check` prints the start of the catalogue and `library --check "some words"` a search of it, without touching the screen. Reading progress stays on the Kindle and is not sent back to the server.

## Apps from a catalog

`inkwell-apps` installs, updates and removes apps that are not part of the image, such as Verso or the USB Touchpad. It is available in the beta releases and needs Wi-Fi. Installing an optional app is your choice. Catalog apps run with the same root privileges as the rest of Inkwell; only add catalogs whose maintainers you trust. In Settings, tap **Apps** to see the apps for this Kindle. Tap one to read where it comes from, what it needs and every file it writes, then tap **Install**, **Update** or **Remove**. An app from a catalog Inkwell has not reviewed says so above **Install**, and tapping it is your opt-in. The screen runs `inkwell-apps` for every step, so it makes the same checks. The same commands work in the terminal or over SSH:

```
inkwell-apps list                 apps for this Kindle, from every catalog
inkwell-apps show verso           where it comes from, what it needs, every file it writes
inkwell-apps install verso --yes --expect=DIGEST  after reading show
inkwell-apps update verso --yes --expect=DIGEST
inkwell-apps remove verso
inkwell-apps catalogs add URL     opt in to a catalog Inkwell has not reviewed
```

Beta.8 configures the [Inkwell Apps catalog](catalog/README.md) in `/etc/own/catalog`. [Touchpad USB](catalog/touchpad-usb/README.md) and [Verso](catalog/verso/README.md) are available on PW4 in either edition, [RSS](catalog/rss/README.md) is available on PW3 common, [Sudoku](catalog/sudoku/README.md) and [Free Books](catalog/free-books/README.md) are available on the dedicated PW4 edition, and [Bluetooth](catalog/bluetooth/README.md) is available for PW4 firmware 5.12.4 only (build 360278). Bluetooth is optional and refuses other firmware before starting the radio or loading a driver. The full beta images still need hardware testing. Catalogs you add install only with `--unreviewed`. The catalogs you add are listed in `linux/catalogs` on the drive. An app whose `editions` or `boards` leave out your Kindle is not offered.

**How it works.** Nothing from a download runs. `inkwell-apps` downloads each file into `linux/.apps-stage` and checks it against the SHA-256 in the manifest. It then checks every path against the folders the app owns, and only then moves the files into place, each through a temporary name. An app owns `/usr/local/apps/<id>/` and at most one folder at the top of the drive, such as `/mnt/us/verso`. The drive's own folders, such as `linux`, `documents` and `fonts`, are never an app's. Installing is refused when a file already exists and is not the app's, when another app owns the folder, or when the home screen already has the app's label or command. Archives with links, devices, absolute names or `..` are refused. Every new file goes in under a fresh temporary name, so nothing left at a fixed name is followed. An update refuses to replace a file the owner changed after the install, and remove checks every recorded path against the app's folders. The drive is FAT, so folder names match whatever their case, and an app owns at most one of them. Only one `inkwell-apps` installs, updates or removes at a time. `show` ends with a `confirm:` digest of the catalog and manifest it read, and `install ID --yes --expect=DIGEST` refuses anything else, so what you confirm is what installs. `/etc/own/installed/<id>` records each file and its hash, and during an update the old hashes too, so a power cut leaves a record remove can still use. Remove and update delete only the files whose hash still matches, so a file that changed after it was installed, such as reading state, stays. The app's home line goes to the end of `/etc/own/apps`, and the home screen shows it within a minute, after you leave an app, or when it wakes, with no restart. Home has 20 slots, so an install with a home icon is refused when the grid is full. If power is lost during an install or update, remove the interrupted install before retrying. Installed apps go with an update over Wi-Fi, because `/usr/local/apps` and `/etc/own/installed` are in `/etc/own/keep`.

**Adding an app to a catalog.** A catalog is any HTTPS address with a file named `index`, which lists one app ID per line, and a folder per app with a `manifest`. The app ID uses lowercase letters, digits and `-`. A manifest is plain text, one setting per line, and lines that start with `#` are ignored:

```
inkwell-app 1
id touchpad-usb
name Touchpad USB
version 1
editions common pw4
boards pw4
source https://github.com/jellydn/inkwell/tree/f03134ac710f26ff5e437de73114ad76b19be233
provenance touchpad: src/ui/touchpad.c built with build-ui.sh's flags. Release touchpad-usb-1.
licence MIT
needs usb-port Unloads USB networking while open and puts the saved setup back on exit.
file /usr/local/apps/touchpad-usb/touchpad 755 b3c0d118…bb62 https://github.com/jellydn/inkwell/releases/download/touchpad-usb-1/touchpad
home Touchpad|touchpad|/usr/local/apps/touchpad-usb/touchpad
```

- `id`, `name`, `version`, `source` and `provenance` are required. `source` should point at the exact commit, and `provenance` says how the files were built from it.
- `editions` (`common`, `pw4`) and `boards` (`pw3`, `pw4`) limit where it installs. Leave them out for every Kindle.
- Each `file` line is the destination, its mode, the SHA-256 of the download and its URL.
- An app with many files gives one `archive` line instead (its SHA-256 and the URL of a zip or tar), and one or more `extract` lines that map a folder in the archive to a destination, such as `extract verso/ /mnt/us/verso/`.
- `owns /mnt/us/<folder>` claims the one drive folder, if the app needs one.
- `needs` lines tell the owner what the app takes, such as the screen or the USB port. `show` prints them before an install.
- `home` is the line for the home screen, in the `Label|icon|command` form of `/etc/own/apps`. Pick an icon from the list at the top of that file.

To test a catalog of your own, put it on a branch, for example, and add its raw address with `inkwell-apps catalogs add`. Then install from it with `--unreviewed`. `sha256sum` gives the hashes. Bump `version` when a file changes, so `update` picks it up.

## Going back to the normal Kindle

- **Once:** in Settings, tap **Kindle UI once**. The Kindle reboots into its own UI, and the next boot is Inkwell again. Pressing the power button while the Inkwell splash is showing does the same thing.
- **For good:** go back to the normal UI once, then tap **Inkwell: off** in the library. **Inkwell: start** turns it back on.
- **Uninstall:** in the normal UI, tap **Inkwell: uninstall**. That removes the boot hook, and you can then delete the `linux` folder from the drive.

## If something goes wrong

Inkwell is built so that a failure leads back to the normal Kindle. The boot script marks each attempt, and Inkwell only becomes the default again after its home screen has stayed up for 20 seconds. If the boot hangs, hold the power button for about 40 seconds until the Kindle restarts, and it will come up with the normal Kindle UI. If the home screen crashes five times in a row, Inkwell also hands back to the normal Kindle.

Two logs help with problems. `linux/boot.log` on the Kindle's drive records each boot, and `/var/log/own.log` inside Inkwell records networking and the home screen.

The compatibility table above records hardware testing. Other Kindles may have different display geometry, touch, Wi-Fi and frontlight drivers and need a model-specific port.

## SSH (optional)

Inkwell runs an SSH server on the USB link. The Kindle is `192.168.15.244`, and it hands your computer an address when you plug it in.

1. Clone this repository and run `./ssh.sh` once. It makes a key in `keys/` and prints the path of its public half.
2. In the normal Kindle UI, copy that `.pub` file to the Kindle's drive as `linux/authorized_keys`.
3. Boot Inkwell, plug in the cable and run `./ssh.sh` again to get a root shell.

Password logins are off on this server, and the release image carries no keys, so nobody can log in until you add yours. It also answers on Wi-Fi, at the address the Wi-Fi app shows, so your key works there too. Inside, `kindle <command>` runs a command in the Kindle's own system, `tap x y` sends a touch to the screen and `tools/shot.sh name` (on your computer) saves a screenshot to `out/name.png`. `tools/push.sh` copies files into the running system without rebuilding the image.

### SSH over Wi-Fi

The **SSH** app runs a second SSH server, on port 2022, that other computers on your Wi-Fi network can reach. It is off until you turn it on.

1. Join a network in the Wi-Fi app.
2. Open SSH and tap **Set a password**. It needs at least 8 characters, and it shows as you type it.
3. Tap **Turn on**. The app shows the Kindle's Wi-Fi address and the command to type, for example `ssh -p 2022 root@192.168.1.42`.

This server accepts the password and also the keys in `linux/authorized_keys`. Only a hash of the password is saved, in `linux/ssh-password` on the drive, and **Remove password** deletes it and leaves keys as the only way in. Anyone on the same network can try passwords, so pick a long one, or use a key and remove the password. SSH stays on across reboots until you turn it off.

A sleeping Kindle can't answer, so SSH normally pauses while the Kindle sleeps and comes back when it wakes. With **Keep on while asleep** turned on, the Kindle shows the sleep screen and turns off the frontlight, but it doesn't suspend for 2 hours, so SSH keeps working. That uses a percent or two of battery an hour, so after 2 hours it suspends anyway and SSH pauses until you press the power button. Press the power button to wake it as usual.

Each suspend and wake adds a `Suspend` and a `Resume` line to `linux/battery.log`, next to the ten-minute samples, so the log shows how much a night asleep used.

## How it works

The Kindle runs Linux 3.0.35 from Amazon with upstart as its init. Upstart first runs Amazon's hardware jobs (filesystems, kernel modules, the display, touch and battery), and then everything in Amazon's userspace waits for dbus: the lab126 services, X and the Java UI. Inkwell adds one upstart job, `/etc/upstart/ownlinux.conf`, that starts on `starting dbus` as a task. While a task runs, dbus stays at "starting", so none of Amazon's userspace ever starts.

```
Amazon bootloader and kernel
└─ upstart (PID 1)
   ├─ Amazon's hardware jobs: filesystems, modules, display, touch, battery
   └─ ownlinux.conf (runs before dbus, so dbus and the Kindle UI wait)
      └─ /mnt/us/linux/boot.sh
         ├─ loop-mounts alpine.img (ext3, Alpine 3.24 armv7) at /mnt/own
         ├─ switches USB from a drive to a network link, loads the Wi-Fi driver
         ├─ shows the splash (power button here gives a normal boot)
         └─ chroot /mnt/own /sbin/own-init
            ├─ home, the launcher (restarted if it crashes)
            └─ udhcpd, dropbear and wpa_supplicant in the background
```

The job only acts when `linux/BOOT_OWN` exists on the drive. `boot.sh` renames that file to `BOOT_OWN.trying` before doing anything else, and `own-init` renames it back once the home screen has stayed up. A boot that hangs therefore leaves the flag renamed, and the next boot is normal. The home screen's exit code says what happens next: 10 asks for the normal UI once, 11 reboots and 12 powers off. Leaving Inkwell always goes through a reboot, because the alternative of handing back to Amazon's boot in place once left the image mounted while the computer also had the drive mounted, which corrupted it.

Inkwell's own software is in C. `src/ui/eink.h` drives the framebuffer and the e-ink controller, draws text with stb_truetype and a glyph cache, and reads the multitouch panel and power button into an event queue. `src/ui/gfx.h` draws anti-aliased shapes and dithers, and `src/ui/ui.h` has the buttons, the header, toasts and the on-screen keyboard. Every binary is static, built for armv7 with Apple's clang against Alpine's musl, so the image needs no toolchain. The type is Inter, Cormorant Garamond, Caveat and JetBrains Mono.

Quill's model runs in `inkllm`, a small program around llama.cpp that Quill talks to through a pipe. The system prompt is evaluated once per model and cached to the drive, so a new chat starts at once. The context is 1024 tokens, and answers stop at 240 tokens.

## The Paperwhite 4 port

[Pietro Boccaletto](https://github.com/akaped) ported Inkwell to the Paperwhite 4 and tested it there. The Paperwhite 4 has the same 1072x1448 screen as the Paperwhite 3, but almost every driver underneath is different. The common image targets both: the programs read `/proc/device-tree/compatible` (the Paperwhite 3's kernel has no device tree, the Paperwhite 4's says `amzn,imx6sll-rex`) and pick the right behaviour.

| | Paperwhite 3 | Paperwhite 4 |
| --- | --- | --- |
| Chip and kernel | i.MX6 SoloLite, Linux 3.0.35 | i.MX6 SoloLite Lite, Linux 4.1.15 |
| E-ink refresh ioctl | Lab126's 72-byte update struct | an 80-byte struct in NXP's field order, with temperature and flags straight after the marker |
| Waveform numbers | A2 4, GL16 5 | A2 6, GL16 3 (DU 1 and GC16 2 on both) |
| Framebuffer | upright as booted | mounted sideways: Inkwell sets rotate 3 and grayscale 1, since Amazon's grayscale 2 inverts the panel |
| Touch | Cypress cyttsp4 | Goodix gt9xx, in the same coordinates as the screen |
| Power button | `max77696-onkey` | two devices, `bd71827-power` and `snvs-powerkey`, and Inkwell reads both |
| Frontlight | `/sys/class/backlight/max77696-bl` | `/sys/class/backlight/bl` (LM3695, 0 to 2047) |
| Battery | `max77696-battery`, with a status file | `bd71827_bat`, with a charging flag but no status file |
| Wi-Fi | Atheros, `ath6kl_sdio` | Broadcom BCM4343W, `bcmdhd` with Amazon's firmware and NVRAM paths |
| USB drive | `g_file_storage` | `g_mass_storage` with Amazon's product id |

`src/ui/board.h` holds the frontlight, battery and model differences for the apps, and `src/ui/eink.h` and `src/kio.h` the screen and power button. `boot.sh` reads the Wi-Fi command and the USB product id from the firmware's own `/etc/sysconfig/platform_variables`, so it uses exactly what Amazon's boot uses. Older Paperwhite 4 firmware, such as 5.12.4, has no such file, so `boot.sh` and `wlan` fall back to the values that firmware's own scripts use. `boot.sh` also waits a few seconds for the touch panel, whose driver loads alongside Inkwell's boot on the Paperwhite 4.

## Things learned on the way

- **The e-ink refresh ioctl.** `MXCFB_SEND_UPDATE` on this kernel takes a 72-byte struct (`0x4048462E`). The 76-byte form from newer kernel headers returns `EINVAL`, and the screen then never updates.
- **Refresh speeds.** Measured on the device, a refresh takes the same time whatever the region size. Inkwell uses A2 for anything interactive and partial GC16 for page changes, with periodic full flashes to clear ghosting. The common edition flashes on every eighth page change on PW3 and every sixth on PW4. The PW4 edition also counts direct partial updates and flashes at app transitions.

  | Waveform | Time | Use |
  | --- | --- | --- |
  | A2 | 190 ms | black and white only: typing, Doom, Minecraft |
  | DU | 380 ms | TriKing |
  | GC16, GL16 | 660 ms | page changes with grey |

- **A2 and grey.** The panel keeps the top four bits of each pixel, so it stores 16 levels. A2 only moves pixels between black and white and leaves a pixel that starts at a grey level alone. Quill's message box was `0xEC`, which is level 14, so typed letters stayed invisible until typing paused and a slower refresh ran. `0xF0` is level 15, which A2 treats as white, and the terminal draws its text without anti-aliasing for the same reason.
- **Half floats on the Cortex-A9.** Clang defines `__ARM_FP16_FORMAT_IEEE` on every 32-bit Arm target, so ggml converted each block's fp16 scale through a software routine. The A9 has no half-precision hardware. `build-llm.sh` patches ggml to require real fp16 support (`__aarch64__` or `__ARM_FP & 2`), so it uses its lookup table instead. The KV cache is f32 for the same reason. Measured on 19 November 2026 with `llama-bench` (128 generated tokens, one thread, median of three runs) against the same llama.cpp without the patch, every model got 1.4 to 1.6 times faster:

  | Model | Without the patch | With it | Peak memory |
  | --- | --- | --- | --- |
  | SmolLM2 135M (quick) | 1.12 tokens/s | 1.71 tokens/s | 106 MB |
  | SmolLM2 360M (smart) | 0.46 tokens/s | 0.73 tokens/s | 242 MB |
  | Qwen2.5 Coder 0.5B (coder) | 0.35 tokens/s | 0.57 tokens/s | 365 MB |

  The full benchmarks, with more models and their quality, are in the Kindle page of [smolmaxxing](https://github.com/hyperionaidev/smolmaxxing/pull/12).
- **Touch input.** The kernel drops a coordinate that has not changed, so a finger landing exactly where the last one lifted sends no position. Inkwell counts a new tracking id as movement. Taps also arrive in bursts while the panel refreshes, so input is queued, since keeping only the first tap lost keystrokes.
- **Boot time.** The home screen appears about 15.9 seconds after the kernel starts. About 14 seconds of that is Amazon's hardware jobs, and loading the display waveforms alone takes about 3 seconds. Inkwell loads its drivers while the splash is showing and starts networking after the home screen, and it switches the CPU to the `ondemand` governor, since Amazon keeps it at full speed until its own home screen loads. Inkwell uses about 40 MB of the 512 MB of memory.
- **Touches across apps.** The kernel only reports a coordinate when it changes. While one app runs another, the first one's input stream fills with the second one's touches, and throwing those away on return left it with a stale position. A tap on the same spot as the last tap in the other app then went to the wrong place. Each app now follows the finger through those touches without acting on them, and writes the last position to `/run/own/touch` for the next app that starts.
- **MuPDF on a pipe.** Books keeps one `mutool run` process open and talks to it line by line. On a pipe the C library held its answers in a buffer until it quit, so its output goes through a pseudo-terminal, which is flushed at every line.
- **Where not to mount.** Amazon's boot jobs give everything under `/var/tmp` to `javauser` with group-writable modes, which breaks SSH's key checks and exec bits. The image is mounted at `/mnt/own` instead.

## Build it yourself

The build runs on macOS (Apple Silicon or Intel) and on Linux. On Linux, the simplest way is an Alpine container with `clang llvm lld cmake samurai python3 e2fsprogs e2fsprogs-extra perl-utils curl zip binutils`, and with Docker `tools/in-alpine.sh 'QUICK_ONLY=1 tools/fetch.sh && tools/release.sh 1.1.0'` does it all. GitHub Actions does the same on every push and keeps the zip as a download, and a `v*` tag publishes it as a release. On macOS:

```bash
brew install llvm lld cmake ninja e2fsprogs
```

```bash
git clone https://github.com/pragyaangaur/inkwell.git && cd Inkwell
```

```bash
tools/fetch.sh
```

```bash
./build-rootfs.sh
```

`tools/fetch.sh` downloads the Alpine minirootfs and packages, a sysroot made from Alpine's musl and libc++ packages, llama.cpp v0.7.0, the shareware Doom WAD and the three models into `downloads/`. `./build-rootfs.sh` compiles everything and writes `out/alpine.img`, and `tools/release.sh 1.4.0 common` builds the common release ZIP in `dist/`, and `tools/release.sh 1.5.0 pw4` builds the PW4-only edition. The `release-target` file records the default edition for that Git revision and CI uses it when building tags. Set `TZ_NAME` to change the image's default time zone. If `keys/` holds a key from `./ssh.sh`, the image you build includes it.

| Path | What it holds |
| --- | --- |
| `src/ui/` | The home screen, the apps and the shared e-ink, drawing and UI headers |
| `src/chat/` | Quill and `inkllm`, the llama.cpp runner |
| `src/doom/` | doomgeneric and `doomgeneric_kindle.c`, the Kindle port |
| `src/minecraft.c`, `src/triking.c`, `src/kio.h` | The two games, freestanding with raw syscalls |
| `src/rd/` | rdgeneric, the Minecraft rd-132211 core |
| `src/linux/` | The upstart job, `boot.sh` and the boot splash |
| `src/rootfs/` | Files laid over Alpine: `own-init`, the app list, the sleep screen choices, Quill's system prompt, `dashboard-fetch` |
| `kindle/documents/` | The library scriptlets that install, start, stop and uninstall |
| `tools/` | Cross compilers, fetch and release scripts, SSH helpers, the Dashboard's server |
| `fonts/`, `third_party/` | The typefaces with their licences, stb_truetype, and zlib's puff for compressed dictionaries |

## Credits

Inkwell was created by [Pragyaan Gaur](https://github.com/pragyaangaur/inkwell). The Paperwhite 4 port is by Pietro Boccaletto. [jellydn](https://github.com/jellydn) contributed and tested the new reading features, E Ink improvements and automated builds on PW4.

Inkwell stands on a lot of other people's work: [Alpine Linux](https://alpinelinux.org), [llama.cpp](https://github.com/ggml-org/llama.cpp), [SmolLM2](https://huggingface.co/HuggingFaceTB/SmolLM2-135M-Instruct) from Hugging Face (Q4_0 files by [bartowski](https://huggingface.co/bartowski)), [doomgeneric](https://github.com/ozkl/doomgeneric), id Software's Doom and its shareware episode, [stb_truetype](https://github.com/nothings/stb), Mark Adler's puff from [zlib](https://zlib.net), the Inter, Cormorant Garamond, Caveat and JetBrains Mono typefaces, the chess symbols from DejaVu Sans, and the Kindle jailbreak community at [kindlemodding.org](https://kindlemodding.org). The jailbreak itself comes from that community, and Inkwell only starts where it ends.

## Licence

Inkwell's own code is under the MIT licence in `LICENSE`. The Doom port in `src/doom/` is under the GNU GPL version 2, like the Doom source it comes from. The fonts are under the SIL Open Font License, except the DejaVu chess symbols, which are under the Bitstream Vera licence. Each licence is in `fonts/`. puff, in `third_party/puff/`, is under the zlib licence in its header. The release image also contains Alpine's packages under their own licences.
