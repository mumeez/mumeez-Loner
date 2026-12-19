<p align="center">
  <img src="assets/LonerIcon-Lookout.svg" width="140" alt="Loner App Icon" />
</p>

# Loner OS

A calm, distraction-free e-reader and Markdown writer OS for the **Elecrow CrowPanel 5.79" ESP32-S3 E-Paper** display (`792 × 272`, dual SSD1683).

## Features

- **E-Reader:** Plain `.txt` and `.epub` reader with real Table of Contents (`nav` / `toc.ncx`), chapter-aware bookmarks, cover thumbnails, per-book typography (`Atkinson Hyperlegible`, `Georgia`, `Helvetica` at `6 / 8 / 10 pt`), optional Word Focus emphasis, and hideable footer bar.
- **Writer & Notes:** Live Markdown editor over BLE HID keyboard with plain `.md` files stored on MicroSD, failed-save recovery, and checkbox toggling.
- **El Faro Desk & Sleep:** Mazatlán coastal lighthouse illustration on sleep, dropping the e-ink panel and ESP32-S3 into deep sleep.
- **Wi-Fi Drop:** Built-in local HTTP upload portal (`loner-ereader` hotspot at `http://192.168.4.1`, or joins your saved home Wi-Fi) streaming uploads straight to `/books`, `/notes`, or `/cheatsheets` on MicroSD.
- **Desktop 1:1 Simulator:** macOS SDL2 simulator that queries CoreGraphics display dimensions to render at true physical CrowPanel 5.79" size (`5.47" × 1.88"`).

## Build & Flash (CrowPanel 5.79" ESP32-S3)

```bash
pio run -t upload --upload-port /dev/cu.usbserial-110
```

Insert a FAT32-formatted MicroSD card; `/books`, `/notes`, `/cheatsheets`, and `/state` are created automatically on boot.

## Desktop Simulator & Tests (macOS)

```bash
cmake -S . -B build
cmake --build build -j 4
ctest --test-dir build --output-on-failure
./build/mumeez_sim            # 1:1 physical CrowPanel 5.79" size
./build/mumeez_sim --scale 2  # 2x zoomed view
```
