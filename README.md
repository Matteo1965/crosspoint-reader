# CrossPoint Reader

[![Fund contributors](https://img.shields.io/badge/%F0%9F%91%91_Fund_contributors-royalty.dev-BB953A?style=for-the-badge&labelColor=1a1a1a)](https://app.royalty.dev/crosspoint-reader/crosspoint-reader)

CrossPoint is open-source e-reader firmware - community-built, fully hackable, free forever. It's maintained by a growing community of developers and readers who believe your device should do what you want - not what a manufacturer decided for you.

### Now running on:

- **ESP32C3-based** Xteink X4 and X3.
- **ESP32S3-based** Xteink X4Pro and X4Classic, Seeed reTerminal Sticky, M5PaperMono, Metalio E-Ink 4, EEGOREAD A4 and Boox Picco.
- **ESP32C61-based** OnePage Reader

Check [our Devices page](https://crosspointreader.com/devices) for the full list.

![CrossPoint Reader running on Xteink device](./docs/images/cover.jpg)

> If you're planning to buy an Xteink device, consider purchasing an **X3/X4 Developer Edition** through https://crosspointreader.com. CrossPoint receives a small share of each sale, helping fund development costs.

## What can CrossPoint do?

- **Reader engine**: EPUB 2/3 rendering with embedded-style option, image handling, hyphenation, kerning, adaptive table layouts, native CJK ruby annotations, chapter navigation, footnotes, bookmarks, dictionary lookups ([StarDict](docs/dictionary.md)), go-to-percent, auto page turn, orientation control, focus reading, KOReader progress sync and more.

- **Various formats**: native handling for `.epub`, `.xtc/.xtch`, `.txt`, and `.bmp`.

- **Touch reading**: follow EPUB links and look up words in the dictionary on touch-enabled devices.

- **Highlights and clippings**: highlight text in EPUBs and save excerpts as clippings. Use the reader menu on button devices, or hold a word and drag the selection handles on touch devices. Look up selected words or phrases in the dictionary. Enable Sync Clippings to sync saved excerpts through a compatible CrossPoint Sync server. See [Clippings and Highlights](USER_GUIDE.md#53-clippings-and-highlights).

- **Screenshots.**

- **Custom fonts**: install your favorite fonts on the SD card.

- **Tilt page turn (X3 and Sticky)**.

- **Bluetooth page turners**: pair a remote under Settings → Connectivity → Bluetooth Page Turner. Map short and long presses to page turns, chapter navigation, the reader menu, or clipping selection.

- **USB Drive mode (X4Pro)**: access the SD card as USB mass storage.

- **Library workflow**: indexed title/author search, recently-added and alphabetical views, multilingual grouping, folder browser, recent books, and SD-cache management.

- **Wireless workflows**:
  
  - File transfer web UI
  - EPUB Optimizer
  - Web settings UI/API (edit many device settings from browser)
  - WebSocket fast uploads
  - WebDAV handler
  - AP mode (hotspot) and STA mode (join existing Wi-Fi), both with QR helpers
  - Calibre wireless connect flow
  - OPDS browser with saved servers (up to 8), search, pagination, and direct download; hold Back for one second and release in a catalog to return to the main menu
  - OTA update checks and installs from GitHub releases

- **Customization**: night mode, multiple themes (Classic, Lyra, Lyra Extended, RoundedRaff), sleep screen modes including transparent overlays, front/side button remapping, status bar controls, power-button behavior, refresh cadence, and more.

- **Localization**: 34 UI languages and counting, including CJK font fallback and RTL support.

- **SD card plugins**: install plugins for book catalogs, downloads, and tools in the device's web interface. Enable Plugins under Settings → Connectivity to show them on Home. On-device plugins use existing firmware screens and operations. JavaScript runs in a browser on your phone or computer, and its page must stay open while it works. Plugins follow [CrossPoint's reading-focused scope](SCOPE.md#out-of-scope). See the [plugin guide](docs/sd-plugins.md).

### Coming soon:

- More themes.

- Much more! stay tuned.

---

## USB-locked devices (Xteink Unlocker)

Some Xteink units purchased from third-party stores (e.g. AliExpress) ship with USB flashing locked from the factory.
If your device is locked, you will need to use the **Xteink Unlocker** tool available at
https://crosspointreader.com/#unlock-tool before you can flash CrossPoint.

**You do not need this tool if you bought your device directly from xteink.com.** Those units are not locked.

**Not sure if your device is locked?** Power it on, connect the USB-C cable, and try flashing via the web flasher first (see
[Install firmware](#install-firmware) below). If the browser's serial device picker does not show your device, try a different
USB port or browser before assuming the device is locked. Only reach for the unlocker if the device still doesn't appear.

> ### ⚠️ WARNING: READ THIS BEFORE USING THE UNLOCKER ⚠️
> 
> **The only officially supported firmwares in the unlock tool are CrossPoint and CrossInk.**
> 
> Flashing any other firmware on a USB-locked device may **permanently brick the device** or leave it **permanently
> stuck on that firmware with no recovery path**. Once USB flashing is re-locked, your only way back is via OTA, and if
> the firmware you flashed doesn't support OTA, **there is no way out**.

## Install firmware

### Web installer (recommended)

1. Connect your device to your computer via USB-C and wake/unlock the device
2. Go to https://crosspointreader.com/#flash-tools, select your device (X3, X4, Xteink X4Pro, Seeed reTerminal Sticky, or M5PaperMono), and choose an official CrossPoint release.

### Web installer (specific version)

1. Connect your device to your computer via USB-C and wake/unlock the device
2. Download the firmware file for your device from [Releases](https://github.com/crosspoint-reader/crosspoint-reader/releases), or compile yourself.
3. Go to https://crosspointreader.com/#flash-tools, select your device, click "Custom .bin" and upload the firmware file.

### Revert to Official Firmware

To revert to the official firmware, you can also flash the latest official firmware using https://crosspointreader.com/#flash-tools.

### Command line

1. Install [`esptool`](https://github.com/espressif/esptool):

```bash
pip install esptool
```

2. Download the firmware file for your device from the [releases page](https://github.com/crosspoint-reader/crosspoint-reader/releases).
3. Connect your device via USB-C.
4. Find the device port. On Linux, run `dmesg` after connecting. On macOS:

```bash
log stream --predicate 'subsystem == "com.apple.iokit"' --info
```

5. Flash an X3 or X4:

```bash
esptool.py --chip esp32c3 --port /dev/ttyACM0 --baud 921600 write_flash 0x10000 /path/to/firmware.bin
```

   Flash an Xteink X4Pro, Seeed reTerminal Sticky, or M5PaperMono:

```bash
esptool.py --chip esp32s3 --port /dev/ttyACM0 --baud 921600 write_flash 0x10000 /path/to/firmware.bin
```

### Manual

See [Development quick start](#development-quick-start) below.

---

The Metalio Hungarian Edition note list displays the note's list position and chapter title
on one line with a compact single-line text preview, non-wrapping page controls and a page counter. Note positions are recalculated
after deletion; saved note format is unchanged.

## Metalio Plus Hungarian Edition book search

Open **Book > Search in book** in the EPUB reader. Results show chapter titles
and short excerpts in batches of 12. Select a match to jump to its source
text offset and highlight the matching words. Back restores the position
before the jump using the existing page-link stack. Searches scan EPUB spine
text without a persistent full-text index; absolute page numbers are not
computed for unlaid-out chapters. Latin/Hungarian case and combining accents
are normalized, but accent distinctions are preserved. Block-level boundaries
separate phrases. Explicit hidden elements and simple inline display:none are
excluded from matches; stylesheet-defined visibility is not resolved.
Unreadable chapters produce a partial-results notice. Scanning is synchronous
per XHTML spine item, so cancellation can be delayed by a large item.

## Metalio Plus Hungarian Edition text weight and illustrated pages

The reader's Style tab offers five TTF ink-weight levels. Original preserves
the previous rasterization; the other levels adjust coverage before the
existing 1-/2-bit quantization without changing glyph advances or font files.
Bitmap fonts, UI font faces and publisher-embedded fonts keep their existing
appearance. The selected SD-card TTF reader font and its sized variants
invalidate their bitmap caches on changes.

On Metalio Plus, illustrated grayscale pages use the SDK's combined base
and grayscale activation when supported. The initial image decode no longer
publishes a placeholder frame, so the first uncached page may take longer to
appear. If gray-plane allocation fails, the B/W frame is shown instead.
Other panels and the existing B/W image path are unchanged.

## Hungarian Edition heading spacing

With embedded style off or partial, the Layout tab's Heading spacing option controls the
gap after HTML h1–h6 headings independently of paragraph spacing. Its eight
values (off, 25%, 50%, 75%, 100%, 125%, 150%, 200%) are percentages of the
body font's configured line advance; the default is 100%. Embedded style on
retains the previous book formatting. Changing the active gap repaginates
the section without deleting saved reading progress.

The Style tab contains letter-spacing optimization and its threshold, together
with font weight and publisher fonts on supported builds. The Layout tab
keeps the spacing, alignment and margin controls, with Heading size immediately
before the two spacing controls. Heading spacing before uses the same eight
body-line percentages, defaults to off, and is suppressed at a fresh page
top. Full embedded style keeps publisher spacing. On Metalio Plus, Layout and Style have
eleven rows each, with the same 39-pixel logical row height. Fixed dialogue
spacing is in Style. The toolbar text tool opens full text settings directly;
the list reader menu puts Text settings first. The Home/shortcut button action
list includes Text settings, and the last settings tab is remembered in RAM.
Page breaking tries to keep headings with the following text. Layout also has
an independent Widow/orphan control option (off by default), avoiding isolated
first or last paragraph lines when enabled (two-line minimum when feasible). It uses the
bounded existing carry mechanism; oversized blocks, explicit breaks, tables,
drop caps and boxed content retain safe fallbacks. The live font preview shows up to
three sample lines, always using hyphenation for the interface language. Its
font name and size align with the sample text, without a Preview prefix.
Existing values are unchanged.

The heading size selector applies to HTML h1–h6 in all three CSS modes:
100%, 110%, 120%, 133%, 150%, 175%, 200%, or Original (default).
The percentages use the selected reader body font size; bitmap font variants
round to available sizes. An explicit setting overrides CSS sizes inside headings.
The Partial embedded-style mode keeps emphasis, decoration, centering, direction,
superscript/subscript, hidden text rules, lists and image dimensions, while
discarding publisher body font sizes/families and box margins/padding.
Heading spacing follows the user setting in Off and Partial; Full retains publisher spacing.
The stored publisher font preference applies in Full only. The image cache keys
include the source path hash to prevent a styling-mode switch selecting the wrong image.

## Metalio Plus Hungarian Edition experimental page preparation

From `HU-METALIO-PLUS-095`, completed EPUB chapters can prepare the next
ordinary text page's black/white and two anti-aliasing planes during idle
reading. The scratch buffers reside in PSRAM and do not touch the live display.
The actual forward turn draws its current status and bookmark and uses the
existing combined EPD refresh. Illustrated or highlighted pages, night mode,
backward turns, cleanup refreshes and memory or input interruptions use the
ordinary rendering path. Native EPDiy frame packing is not yet prepared ahead.
Device testing is needed to quantify latency and power use.

## Metalio Plus Hungarian Edition MP3 preview

The downstream `HU-METALIO-PLUS-094` build extends the experimental local MP3
player introduced in 061, only on the Metalio E-Ink4 Plus. Put MP3 files on the
SD card (for example `/audiobooks/Book/01.mp3`) and open Audio from Home
or select a track in the file browser. Playback initially uses the built-in speaker. The player displays elapsed
and total time, a progress bar, play/pause, ±30-second seek and volume.
The album or track title and artist appear in bold above the cover, with
the chapter title below when an album is present. The portrait player uses a
larger cover, an inset progress bar and no redundant playing/paused status line.
The five media controls are previous chapter, rewind 30 seconds, play/pause,
forward 30 seconds and next chapter. All five controls are icon-only; the
elapsed and total times use the smaller UI font and align with the progress
bar and outer track icons, inset by approximately 10 panel pixels per side.
Manual chapter navigation saves the old position, starts the adjacent track at zero in the same folder and preserves
pause, volume and Bluetooth output; there is no wrap at the folder boundaries.
Tap the chapter or status line beneath the cover (or Select Chapter when
no album is present) to list up to ten MP3 filenames per portrait page
(or five in landscape) in natural order, starting with the current chapter.
Larger chevrons page through the list. Rotating between portrait and landscape
closes the list without stopping playback; reopen it for the new page size. The current chapter is highlighted,
with its duration if known. Other durations are not indexed. Use the arrows
or navigation keys to browse the folder; once indexing is complete, tap a
different chapter to start it from the beginning with the same output and
pause state. Back or tapping the current chapter returns without restarting
playback. Automatic or remote chapter changes return to the player. Local
volume keys resume their normal role on return to the player.
The Audio header has a 36 x 36 logical Bluetooth icon (54 x 54 panel pixels),
with 4-bit coverage for connected and disconnected states and a 1-bit fallback. Media controls stay in fixed
rows with an extra 10 panel pixels below the progress bar; the chapter line
uses the smaller UI font immediately below the cover. The cover and chapter
move down about 10 panel pixels, and the cover has a one-panel-pixel frame.
Temporary status messages replace that line. The right-side upper/lower keys increase/decrease speaker volume, while the bottom-right
left/right capacitive keys decrease/increase it. The on-screen minus/plus
buttons show the speaker volume between them. Bluetooth playback uses a fixed
80% volume setting (64% PCM amplitude) and displays Bluetooth instead of the
local volume controls; the stored speaker volume is preserved. RoundedRaff Home uses
spaced rows of two labels and adds
Audio and Plug-ins, with a five-percent smaller preferred book-cover height and a progress bar
about 104 panel pixels wider than the original cover span where screen space permits, aligned with the six menu labels. The cover uses spare vertical padding to preserve its native pixels without cropping; exceptionally oversized thumbnails still fit proportionally. The
File Transfer label is shown as Connect on the home screen. Plug-ins opens
the network settings if global plugin access is disabled. Audio opens a cover-based library of up to six audiobooks per page (two columns
in portrait, three in landscape). Each direct subfolder of `/audiobooks` containing
MP3 files is a book; loose MP3 files in that root form one collection. The album
and artist come from the first track's metadata; a missing album falls back
to the folder name (Audio for loose tracks). Only the current page's bounded 240 x 240 thumbnails are cached on SD;
missing artwork uses a placeholder. Page arrows and a page number sit above a separate two-column footer with a larger gap. Browse Files (left) and Resume (right) have wider vertical touch areas away from the screen edge. Resume reloads the last-track record and opens it paused; a missing record or allocation failure shows a message;
selecting a book restores its own last track and saved position, or opens its
first track paused. Browse Files retains access to nested folders and individual
files. The per-folder SD record supplements the existing global resume record. Wake and normal restart resume an active audiobook paused at its SD
checkpoint; if Bluetooth was selected, Play first opens the Bluetooth selector.
Explicit exit clears auto-resume without removing the last audiobook.
Embedded JPEG/PNG artwork takes priority (front art preferred), with
`cover.jpg`, `cover.jpeg` or `cover.png` in the same folder as fallback.
The existing image converters create a bounded 552 x 700 (maximum)
thumbnail on SD before playback starts, with a 1-bit fallback and, when
conversion succeeds, an appended 8-bit grayscale copy. Metalio displays the
artwork with its native 16-level image waveform where available, composited
with the playback controls; other UI screens keep
their existing refresh mode. Repaints read the thumbnail without re-decoding
the compressed image. If the native image cannot be shown, the fallback preview
remains visible. If no artwork can be loaded or converted, playback
proceeds without a cover.
ID3v2.2/2.3/2.4 plain frames are supported; compressed, encrypted and
unsynchronised frames are skipped. Art is limited to 2 MiB compressed and
4 megapixels (within the converter dimensions), and is omitted if the layout
is too short or there is insufficient memory. The thumbnail is removed on
normal exit; interrupted or failed SD cleanup may leave it until the next load.
A bounded frame-header index is built on opening each track; a large MP3 may
take longer to start. Seeking uses the frame time index with decoder preroll,
not a constant-bitrate byte estimate. Encoder delay and padding are included.
Position is saved to SD every minute and on pause, exit and sleep; volume is
remembered. On normal EOF the next MP3 in the same folder (natural filename
order) starts from its beginning; the finished track's saved position resets.
Tap the **clock icon** in the player header to set an audiobook sleep timer:
off, 15, 30, 45, 60 or 90 minutes, or the end of the current chapter.
The countdown uses elapsed time, including manual pauses, and takes precedence
over normal inactivity sleep. A chapter-end timer follows the selected chapter
until natural EOF; normal inactivity sleep may still occur when paused in this
mode. Manual power-button sleep remains available. The timer belongs to the audio
session and is not restored after leaving the player or waking.
On expiry the player pauses, saves its position to the SD card and disconnects
Bluetooth through the regular deep-sleep path. At a chapter boundary, the next
chapter (if present) is saved at its beginning, without starting playback.
At the final chapter, the completed track follows the normal EOF reset to its
beginning. Position checkpoints use whole seconds and depend on SD writes.
Wake restores the audiobook paused, with the remembered output preference.
Tap the **Bluetooth icon** in the header to pause playback and search
for nearby Classic Bluetooth audio devices. Put the headphones or speaker
in pairing mode and select a device on the list (up to 12, three per page).
After the chip confirms connection, playback resumes from the saved position
and the built-in amplifier stays muted. A paused track remains paused.
Tap the active Bluetooth icon or choose **Speaker** to restore local output. Connection
failure or an explicit link-loss report does not automatically play audio on
the built-in speaker. Retry discovery or select Speaker. Pairing is
activity-scoped. If an older chip explicitly confirms a stored-device
reconnection, choose **Use device** to route audio there. Chip firmware V1.14
and later does not auto-reconnect; use discovery again. Host-managed persistent
pairing and unreported link loss are not implemented in this preview.
Headset Play and Pause set explicit playback states. The BH1098
notifications observed with EarFun Tune Pro are 2 (Play), 3 (Pause),
5 (next chapter), and 4 (previous chapter). Holding volume up/down
for two seconds sends next/previous on that headset. Short volume
presses work on the headset itself. Bluetooth playback uses a fixed 80% setting
for digital headroom and keeps the saved speaker setting unchanged. Chapter
commands use the same adjacent-track
navigation as the touch controls, keep the Bluetooth route and preserve pause.
Unknown codes are ignored; the temporary 071 SD trace is no longer written.
The chip command sequence follows the vendor's
[Bluetooth audio protocol](https://github.com/CloudZao/Metalio-E-INK4-Plus/blob/main/docs/ble_chip-audio-protocol.en.md).
Back in the Bluetooth picker returns to local output at the previous
position and pause state. Back/Home from playback or manual sleep stops
playback and releases UART, I2S and SD; exit requests the local audio mode
without cycling the shared radio rail. Pairing, compatibility, audio quality
and link-loss handling require physical-device testing.
A paused track can auto-sleep; headset Play does not wake a sleeping reader.
This preview does not support M4B,
cross-folder playlists or audiobook servers.

The decoder and 16 kHz stereo ring reside in PSRAM (about 191 KiB total).
Two short-lived workers own the SD handle and I2S playback respectively.
The activity owns Bluetooth UART mode/discovery only after joining the speaker
worker; Bluetooth seeks and chapter changes leave the chip in transmit mode.
The amplifier and I2S channel are released on exit. The board's pinned SDK,
shared radio rail, and firmware partition are unchanged. The S31 playback
stacks reserve 24 KiB and 6 KiB of internal RAM, plus driver DMA; actual
heap, task stack margin, sound quality, and refresh behavior need hardware
validation. See `licenses/inx-pro-audio.txt` and `licenses/minimp3.txt`
for upstream attribution.


## Custom SD-card fonts

**Metalio Plus Hungarian Edition (size-optimized build):** the built-in Noto Sans reader fallback is available at 14 pt. Earlier built-in 12/16/18 pt reading selections fall back to 14 pt; choose an SD-card font for other sizes. The existing Noto Sans UI faces used by book information, the dictionary and slider dialogs are retained. The selectable on-device keyboard layouts are English and Hungarian; this does not limit the languages of books or installed fonts. Native Ubuntu UI glyphs are stored losslessly compressed.


On devices with external RAM enabled in CrossPoint, copy `.ttf`, `.otf`, or `.ttc` files to the SD card and select them as reader fonts. Put one file in `/fonts/` or `/.fonts/`, or put one family's files in a subfolder. See the [SD card font guide](./docs/sd-card-fonts.md) for the folder layout and styles.

On other devices, convert the font to `.cpfont` first. `.cpfont` files also work on devices with external RAM enabled and have better performance. No firmware reflash is needed to add fonts.

To make `.cpfont` files:

1. Go to https://crosspointreader.com/fonts and open the "SD-card font builder" form.
2. Upload up to four styles (regular, bold, italic, bold-italic), set the family name, point sizes, and Unicode range.
3. Download the generated `.cpfont` files.
4. Copy them to your SD card under `/fonts/YourFont/` (or `/.fonts/YourFont/` to hide the folder).
5. Select the font on the device from the font settings.

Conversion runs the firmware repo's `lib/EpdFont/scripts/fontconvert_sdcard.py` script unmodified, so output matches a local host build.

---

## Documentation

- [User Guide](./USER_GUIDE.md)
- [Web server usage](./docs/webserver.md)
- [Web server endpoints](./docs/webserver-endpoints.md)
- [Project scope](./SCOPE.md)
- [Contributing docs](./docs/contributing/README.md)
- [Touch and UI development](./docs/contributing/touch-and-ui.md) - how to build new screens on the FreeInkUI activity bases (UiListActivity and friends), plus build envs for the non-Xteink touch devices

---

## Development quick start

### Prerequisites

- [pioarduino PlatformIO Core](https://github.com/pioarduino/platformio-core) or [VS Code + pioarduino IDE](https://github.com/pioarduino/pioarduino-vscode-ide)
- Python 3.8+
- `clang-format` 21
- USB-C cable supporting data transfer

### Setup

```bash
git clone --recursive https://github.com/crosspoint-reader/crosspoint-reader
cd crosspoint-reader

# if cloned without --recursive:
git submodule update --init --recursive
```

### Nix/NixOS

Nix/NixOS users can enter the development shell with either `nix develop` (flakes) or `nix-shell`:

```bash
nix develop -f nix
# or
nix-shell nix
```

To flash a connected ESP32-C3 device, enable PlatformIO's udev rules in your NixOS configuration:

```nix
services.udev.packages = with pkgs; [ platformio-core.udev ];
```

After rebuilding the system configuration, reconnect the device or reload udev rules.

### Build / flash / monitor

```bash
pio run --target upload
```

### Contributor pre-PR checks

```bash
./bin/clang-format-fix
pio check -e default
pio run -e default
```

### Debugging

After flashing the new features, it’s recommended to capture detailed logs from the serial port.

First, make sure all required Python packages are installed:

```python
python3 -m pip install pyserial colorama matplotlib
```

After that run the script:

```sh
# For Linux
# This was tested on Debian and should work on most Linux systems.
python3 scripts/debugging_monitor.py

# For macOS
python3 scripts/debugging_monitor.py /dev/cu.usbmodem2101
```

Minor adjustments may be required for Windows.

---

## Internals

CrossPoint Reader is pretty aggressive about caching data down to the SD card to minimise RAM usage. The ESP32-C3 only has ~380KB of usable RAM, so we have to be careful. A lot of the decisions made in the design of the firmware were based on this constraint.

### Data caching

The first time chapters of a book are loaded, they are cached to the SD card. Subsequent loads are served from the
cache. This cache directory exists at `.crosspoint` on the SD card. The structure is as follows:

```text
.crosspoint/
├── epub_<hash>/         # one directory per book, named by content hash
│   ├── progress.bin     # reading position (chapter, page, etc.)
│   ├── cover.bmp        # generated cover image
│   ├── book.bin         # metadata: title, author, spine, TOC
│   ├── css_rules.cache  # parsed CSS rule cache
│   ├── img_*            # rendered image cache files
│   └── sections/        # per-chapter layout cache
│       ├── 0.bin
│       ├── 1.bin
│       └── ...
├── settings.json        # device settings
├── state.json           # resume/runtime state
└── recent.json          # recent books list
```

Removing `/.crosspoint` clears all cached metadata and forces a full regeneration on next open. Book deletes, overwrites, and moves done through the firmware or web UI clear or re-key matching caches; manual SD-card edits may leave stale cache directories behind.

For more details on the internal file structures, see the [file formats document](./docs/file-formats.md).

---

## Contributing

Contributions are welcome. If you're new to the codebase, start with the [contributing docs](./docs/contributing/README.md). For things to work on, check the [ideas discussion board](https://github.com/crosspoint-reader/crosspoint-reader/discussions/categories/ideas) — leave a comment before starting so we don't duplicate effort.

Everyone here is a volunteer, so please be respectful and patient. For governance and community expectations, see [GOVERNANCE.md](./GOVERNANCE.md).

---

## Community forks

One of the best things about open source is that anyone can take the code in a different direction. If you need something outside CrossPoint's [scope](./SCOPE.md), check out the community forks:

- [CrossInk](https://github.com/uxjulia/CrossInk) — UX focused with minimal reading stats and broader customizations for the reading experience.

- [papyrix-reader](https://github.com/bigbag/papyrix-reader) — Adds FB2 and MD format support. Actively maintained with Arabic script support. Custom themes.

- [inx](https://github.com/obijuankenobiii/inx) — Completely reimagines the user interface with tabbed navigation.

- [Witch(hunt) Reader](https://github.com/jpirnay/witchhunt-reader) — More faithful CSS styling and background work for slightly snappier interaction. Weather information panel. Markdown support.

**Note:** Many of these features will make their way into CrossPoint over time. Each project chooses its own priorities and tradeoffs.

Want to build your own device? Be sure to check out the [Silkscreen](https://silkscreenreader.com) project or [OnePage Reader](https://github.com/MoveCall/onepage-reader).

---

CrossPoint Reader is **not affiliated with Xteink or any device manufacturer**.
