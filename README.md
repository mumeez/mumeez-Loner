<p align="center">
  <img src="assets/LonerIcon-Lookout.svg" width="140" alt="Loner App Icon" />
</p>

# Loner

A pocket e-reader, Markdown writer, and El Faro desk clock for the **Elecrow CrowPanel 5.79" ESP32-S3 E-Paper** display (`792 × 272`, dual SSD1683). Current version: `v0.1.0-dev`.

[Project page](https://mumeez.org/loner) · [Getting started guide](https://mumeez.org/docs#loner-getting-started)

## Features

- **E-Reader:** Plain `.txt`, `.md`, and `.epub` reader with real Table of Contents (`nav` / `toc.ncx`), chapter-aware bookmarks, cover thumbnails, per-book typography (`Atkinson Hyperlegible`, `Georgia`, `Helvetica` at `6 / 8 / 10 pt`), optional Word Focus emphasis, and hideable footer bar.
- **Writer & Notes:** Live Markdown editor over **Bluetooth LE (BLE HID)** keyboard with plain `.md` files stored in `/notes` on microSD, failed-save recovery, `/cheatsheets` viewer, and checkbox toggling.
- **El Faro Desk & Reading Stats:** Mazatlán coastal lighthouse clock and sleep screen (dropping the e-ink panel and ESP32-S3 into deep sleep), plus a 12-week reading stats view (`Stats`).
- **Wi-Fi Drop:** Open **Tools → Wi-Fi Drop** to start the local HTTP upload portal (`loner-ereader` hotspot at `http://192.168.4.1`, or join saved home Wi-Fi) streaming uploads straight to `/books`, `/notes`, or `/cheatsheets` on microSD. Saving home Wi-Fi requires a reboot to take effect.
- **Desktop 1:1 Simulator:** SDL2 simulator (CoreGraphics physical sizing on macOS, `SDL_GetDisplayDPI` fallback elsewhere) rendering at the true physical CrowPanel 5.79" size (`5.47" × 1.88"`).

## Build & Flash (CrowPanel 5.79" ESP32-S3)

Requires [PlatformIO](https://platformio.org/) (`pio`).

```bash
pio run -t upload
```

Insert a FAT32-formatted microSD card; `/books`, `/notes`, `/cheatsheets`, and `/state` are created automatically on boot.

## Desktop Simulator & Tests

Requires `cmake` and `SDL2` (e.g., `brew install cmake sdl2` on macOS).

```bash
cmake -S . -B build
cmake --build build -j 4
ctest --test-dir build --output-on-failure
./build/mumeez_sim            # 1:1 physical CrowPanel 5.79" size
./build/mumeez_sim --scale 2  # 2x zoomed view
```

## License

MIT © [mumeez](https://github.com/mumeez)
