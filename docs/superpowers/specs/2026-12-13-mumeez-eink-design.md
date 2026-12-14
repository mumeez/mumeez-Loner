# Mumeez E-Ink OS — Design Document

**Target Hardware:** Elecrow CrowPanel 5.79" E-Paper HMI Display (ESP32-S3, 792 × 272 landscape)  
**Date:** 2026-12-13  
**Status:** Approved

---

## 1. Intent & Why

Build a personal, calm, paper-first e-ink handheld for reading and distraction-free Markdown writing. It should feel like a tactile physical tool—combining the quiet stillness of Seeker, the crisp responsiveness of Diver, and the coastal El Faro / Mazatlán visual identity of `mumeez.org`. Everything user-created stays in plain, user-owned `.md` and `.json` files on a MicroSD card, with zero cloud lock-in.

Because the hardware is a wide **792 × 272** landscape e-ink strip with tactile physical controls and an ESP32-S3 with 8 MB PSRAM, it is uniquely suited to double as:
1. A pocketable **landscape e-reader**,
2. A **mini distraction-free live-Markdown typewriter** (paired with a BLE keyboard), and
3. A **desk / bookshelf ambient display** when resting.

---

## 2. Goals, Non-Goals & Anti-Goals

### Goals (v1)
* **Paper-first light mode:** Every screen, font, border, and dithered illustration is designed specifically for dark ink on matte white e-ink.
* **E-Reader:** Read `.epub`, `.md`, and `.txt` from MicroSD with fast partial-refresh page turns, saved reading positions, bookmarks, and adjustable font sizes.
* **Live-Preview Markdown Writer:** Pair a Bluetooth Low Energy (BLE) keyboard and write clean `.md` notes with Obsidian-style live formatting (`#` headers, `-`/`*` bullets, numbered lists, `- [ ]` checkboxes, inline bold/italic/code) where syntax hides automatically as you type, plus smooth keyboard navigation.
* **Plain-Text Notes & Cheatsheets Viewer:** Read-only browsing of `/notes/` and `/cheatsheets/` using just the physical rocker/buttons (no keyboard required).
* **El Faro Ambient & Sleep Mode:** Procedural 1-bit pixel art of El Faro on Cerro del Crestón (ported from `mumeez-site/coast.js`) used as zero-power sleep art and a low-power landscape desk clock/dashboard.
* **Wi-Fi Drop:** On-demand local web portal to transfer books and notes over Wi-Fi without pulling the MicroSD card, structured cleanly so **Seeker** sync can plug in later.
* **Reading Log & Stats:** Plain-text/JSON reading activity tracker rendered as a minimal 1-bit pixel heatmap.
* **macOS Desktop Simulator:** Run the exact same UI, live-Markdown engine, and E-Reader layout at `792 × 272` on macOS before the hardware arrives.

### Non-Goals (v1)
* **No dark / inverted mode:** Explicitly omitted to optimize typography, contrast, and dithering purely for light mode.
* **No portrait orientation:** Fixed landscape (`792 × 272`) for v1.
* **No RSS reader:** Deferred to a later milestone.
* **No Seeker bidirectional sync yet:** Folder conventions and a clean local manifest endpoint are prepared, but Seeker integration is deferred.
* **No Bluetooth Classic (BR/EDR) keyboards:** Hardware limitation of ESP32-S3 (BLE only).
* **No touchscreen, audio, or cloud accounts.**

### Anti-Goals (What would make this feel like a failure)
* **Full-screen flashing on every keystroke:** Typing must feel calm and responsive via tight partial-refresh bands, not jarring black-white flashes.
* **LCD-style visual clutter:** No fake gradients, heavy shadows, dense toolbars, or noisy chrome.
* **Proprietary storage formats:** Notes, bookmarks, and reading stats must remain readable plain `.md` / `.json` files on the SD card.
* **Hardware-locked UI development:** Having to flash the ESP32-S3 just to tweak margins, fonts, or El Faro dithering.

---

## 3. Hardware & Platform Constraints

* **Board:** Elecrow CrowPanel 5.79" E-Paper HMI Display (ASIN `B0FX4PDW6M`)
* **MCU:** ESP32-S3-WROOM-1-N8R8 (Dual-core Xtensa LX7 @ 240 MHz, 8 MB Flash, 8 MB OPI PSRAM)
* **Display:** 5.79" monochrome 1-bit E-Ink, **792 × 272** landscape (dual SSD1683 controllers over SPI), supports full, fast, and partial refresh. No frontlight, no touch.
* **Verified Pinout (Elecrow official schematic):**
  * SPI: `CLK=12`, `MOSI=11`, `CS=45`, `DC=46`, `RST=47`, `BUSY=48`, `PWR=7`
  * Controls: `MENU=2`, `EXIT=1`, `ROTARY_UP=6`, `ROTARY_DOWN=4`, `ROTARY_PUSH=5`
* **Wireless:** 2.4 GHz Wi-Fi + **Bluetooth 5 (BLE only)**. Radio stays **off** by default during reading/offline writing to maximize battery life.
* **Storage:** MicroSD (TF) card slot (FAT32).
* **Power:** Single-cell LiPo via onboard JST connector + charging circuit. Deep sleep retains the last e-ink frame at zero display power.

---

## 4. Approaches Considered

| Approach | Summary | Trade-offs |
| :--- | :--- | :--- |
| **A. Custom C++ Mini-OS (PlatformIO) + macOS Simulator** *(Chosen)* | Thin Hardware Abstraction Layer (HAL) under a pure `792 × 272` 1-bit framebuffer and custom UI/text/live-Markdown engine. Compiles for both ESP32-S3 and macOS. | Requires writing a small, focused 1-bit text & live-Markdown engine, but gives sub-second wake, exact partial-refresh control for snappy typing, full control over dual-SSD1683, and instant desktop iteration before hardware arrives. |
| **B. LVGL-Based C++ OS (PlatformIO)** | Build apps using LVGL widgets with an e-ink flush driver. | Fast for generic menus, but LVGL targets 60 fps color LCDs—its textarea cannot do Obsidian-style live Markdown (hiding `#`, inline checkboxes, mixed heading sizes), and fighting its redraw pipeline for ghost-free partial e-ink refresh adds complexity rather than removing it. |
| **C. MicroPython OS** | Write the OS in Python directly on ESP32-S3. | Easy to hack, but BLE HID Host support on ESP32-S3 is weak/fragile in MicroPython, EPUB/Markdown reflow is noticeably slower, and deep-sleep wake is sluggish. |

**Decision:** **Approach A** was chosen by Levi because responsive live-Markdown typing on partial-refresh e-ink and immediate macOS simulation before the board arrives are core to the experience.

---

## 5. System Architecture

The codebase separates **hardware-independent OS & Apps** from **platform HAL backends** (ESP32-S3 vs. macOS Simulator):

```
src/
├── core/          # App lifecycle, event loop, navigation stack, config/state
├── gfx/           # 792x272 1-bit framebuffer, drawing primitives, font engine, dithering
├── art/           # Procedural 1-bit El Faro coast renderer (ported from mumeez-site/coast.js)
├── markdown/      # Live-Markdown document model, parser, inline/block layout, editor commands
├── epub/          # Lightweight ZIP + XHTML streaming reader for MicroSD EPUBs
├── apps/
│   ├── launcher/  # Minimal home/app switcher
│   ├── reader/    # E-Reader (.epub, .md, .txt)
│   ├── writer/    # Live-Preview Markdown Writer (BLE keyboard)
│   ├── notes/     # Read-only Notes & Cheatsheets browser (rocker-driven)
│   ├── desk/      # El Faro Ambient Desk / Sleep screen
│   ├── wifidrop/  # On-demand Wi-Fi local web portal
│   ├── stats/     # Reading log & 1-bit activity heatmap
│   └── settings/  # BLE keyboard pairing, Wi-Fi config, refresh tuning, sleep timer
└── hal/
    ├── hal.h      # Pure interfaces: Display, Input, Storage, Power, BleKeyboard, Wifi
    ├── esp32/     # CrowPanel 5.79" dual-SSD1683 driver, GPIO buttons, SD, NimBLE/ESP-HID, Wi-Fi
    └── sim/       # macOS 792x272 desktop simulator (keyboard + simulated rocker/menu/exit)
```

### Display Refresh Policy (Light Mode Only)
* **Partial refresh:** Default for page turns, menu cursor movement, and active-line typing in the Markdown writer.
* **Automatic anti-ghosting full refresh:** Triggered every *N* partial refreshes (default: 8 page turns in Reader; 25 line commits in Writer) and always available manually via `Ctrl+R` (keyboard) or Menu → *Clean Refresh*.
* **Sleep transition:** Always performs one crisp full refresh of the El Faro sleep screen before entering deep sleep.

---

## 6. Feature Specifications

### 6.1 Navigation, Folder Paths & Conflict-Free Physical Controls
Without a Bluetooth keyboard attached, every screen, nested folder, and setting must be effortless to navigate using only the **5 physical inputs** (`Rocker Up`, `Rocker Down`, `Rocker Push`, `Menu`, `Exit`) with zero ambiguous states or dead ends:

* **Universal Muscle Memory (Never Conflicts):**
  * **`Exit` (Short Press):** Always goes **Back / Up one level / Closes active drawer** (in a nested folder, moves up to parent folder; at root, returns to Launcher; in Wi-Fi Drop, shuts down Wi-Fi and exits).
  * **`Menu` (Short Press):** Opens the **Context Drawer** for the current app (or closes it if already open).
  * **`Menu` (Long Press ≥ 700 ms):** Universal shortcut back to **Launcher** from any app (or enters Sleep when already on Launcher).
  * **`Rocker Up / Down`:** Moves highlight, turns pages, scrolls, or increments/decrements a setting value being edited.
  * **`Rocker Push`:** Confirms selection, opens book/folder/note, toggles a setting value, or toggles **Focused Reading** while reading a book.
* **Nested Folder Paths (`/books/`, `/notes/`, `/cheatsheets/`):** File browsers display a crisp breadcrumb header (e.g., `/books/sci-fi/`), sort folders before files, enter folders on `Rocker Push`, and pop up one directory on `Exit`.
* **Per-Mode Mapping:**
  * **Launcher:** Rocker Up/Down = pick app, Push = open, Exit / Long-Menu = Sleep (El Faro).
  * **E-Reader:** Rocker Up/Down = prev/next page, Push = quick-toggle **Focused Reading**, Menu = Reader Drawer (TOC, Bookmarks, Focused Mode, Font, Size, Spacing, Margins, Clean Refresh, Library), Exit = back to Library.
  * **Reader / App Drawers:** Rocker Up/Down = move item, Push = cycle/toggle value or enter submenu, Menu or Exit = close drawer.
  * **Notes & Cheatsheets Viewer:** Rocker Up/Down = page scroll, Push = toggle checkbox on current page (if any), Menu = Notes Drawer, Exit = back to folder browser.
  * **Writer (Keyboardless fallback):** Shows note read-only; Rocker Up/Down = scroll, Push = jump to BLE keyboard pairing, Exit = back to Launcher.
  * **Settings (Date/Time, BLE Pair, Refresh):** Rocker Up/Down = pick field, Push = enter value-edit mode (Rocker Up/Down adjusts, Push saves, Exit cancels).
* **Visual style:** Crisp 1-bit light mode—generous margins, thin 1 px rules, `mumeez` pixel wordmark on launcher/boot, minimal status bar (mode, battery, BLE/Wi-Fi icon only when active).

### 6.2 E-Reader & Library Covers
* **Formats:** `.epub`, `.md`, `.txt` stored in `/books/` on MicroSD.
* **Library View (with Covers):** Displays books as a clean horizontal landscape shelf with **1-bit dithered cover thumbnails**. On first scan of an `.epub`, the firmware extracts its cover image (JPEG/PNG), scales and dithers it into a tiny 1-bit bitmap cached in `/state/covers/` on the MicroSD so subsequent library opens are instant. `.md`/`.txt` files and coverless EPUBs get a clean typographic cover card.
* **Reading View (Text-Only):** Pure, fast streaming text layout (`792 × 272` landscape) that strips inline images for crisp, distraction-free typography, generous horizontal margins, and a thin bottom progress strip (chapter/title + percentage + page indicator).
* **Focused Reading Toggle:** One-action toggle in the Reader Menu that hides all chrome (status/progress strip, chapter header) so the entire `792 × 272` canvas is pure text on paper.
* **Typography & Per-Book Dial-In Settings:**
  * At least **one crisp Serif** (e.g. Literata / Bitter) and **one crisp Sans-Serif** (e.g. Atkinson Hyperlegible / IBM Plex Sans) tuned specifically for razor-sharp 1-bit e-ink legibility, plus a crisp Monospace for inline code.
  * Configurable per book (with global defaults): **Font Family** (Serif / Sans-Serif), **Font Size** (Small / Medium / Large), **Line Spacing** (Compact / Normal / Relaxed), and **Margins** (Narrow / Medium / Wide), plus **Focused Mode** toggle.
* **Controls:** Rocker Up/Down for prev/next page; Menu for TOC, Bookmarks, Focused Reading toggle, Typography Settings (Font, Size, Spacing, Margins), Clean Refresh, and Library.
* **State:** Auto-saves exact reading position, bookmarks, and per-book typography overrides to `/state/reading.json`.

### 6.3 Live-Preview Markdown Writer
* **Storage:** Plain UTF-8 `.md` files in `/notes/` (default filename `YYYY-MM-DD-HHMM.md`, falling back to `note-001.md` if wall-clock time is unset). Autosaves after short typing idle (e.g. 3 seconds) and on exit.
* **Live Formatting (Obsidian-style, minimal v1 subset):**
  * **Headers:** Typing `# `, `## `, or `### ` at line start styles the line as H1/H2/H3 (larger/bold font) and hides the `#` markers. Moving the cursor back to column 0 or pressing Backspace at the start of the heading reveals/removes the marker cleanly.
  * **Bullets:** Typing `- ` or `* ` at line start renders a crisp bullet (`•`) with hanging indent; `Enter` continues the list, `Enter` on an empty item exits it.
  * **Numbered lists:** Typing `1. ` renders an aligned numbered list and auto-increments on `Enter`.
  * **Checkboxes:** Typing `- [ ] ` or `- [x] ` renders a crisp drawn checkbox (`☐` / `☑`). Pressing `Ctrl+Space` (or `Alt+Enter`) on any checklist line toggles checked/unchecked state.
  * **Inline formatting:** `**bold**`, `*italic*`, and `` `code` `` render styled with markers hidden when the cursor is outside the span, and reveal raw markers when the cursor moves inside the span for editing.
  * *Other Markdown constructs (fenced code blocks, tables, blockquotes) render cleanly as plain text in v1.*
* **Navigation & Editing (Single-Cursor v1):** Full arrow-key cursor movement (Up/Down/Left/Right), Home/End, PageUp/PageDown, Backspace/Delete, Tab/Shift+Tab for list indentation, plus minimal shortcuts (`Ctrl+N` new note, `Ctrl+O` open note picker, `Ctrl+S` save, `Ctrl+R` clean refresh, `Esc` menu/exit). **No Undo/Redo or text selection/copy-paste in v1** to keep the editor architecture lean and fast.
* **Partial-Refresh Typing:** Typing updates only the dirty horizontal band of the active line (and reflows below only if line count changes), keeping keystroke-to-ink latency low.

### 6.4 Plain-Text Notes & Cheatsheets Viewer
* Browses `/notes/` and `/cheatsheets/` with the rocker wheel (no keyboard needed).
* Renders Markdown read-only using the same minimal v1 Markdown layout engine (headings, bullets, numbered lists, checkboxes, bold/italic/inline-code; everything else as plain text). Pressing Rocker Push on a checklist item in Notes toggles it in place.

### 6.5 El Faro Ambient / Desk Mode & Sleep Screen
* Ports the procedural pixel-art composition from `/Users/mumeez/Projects/mumeez-site/coast.js` (El Faro lighthouse on Cerro del Crestón, Mazatlán bay, islands, sailboat, birds, clouds) into 1-bit light-mode monochrome using ordered/Atkinson dithering.
* **Sleep screen:** Static crisp 1-bit daylight El Faro composition displayed automatically on idle timeout or manual sleep, optionally with a small bottom strip showing current book title or battery level.
* **Desk mode:** Landscape standby view pairing the El Faro scene on one side with a clean typographic panel (time, date, optional daily quote/passage from a local `.txt` file, battery). Wakes on a configurable timer (15 / 30 / 60 min) via deep sleep to refresh (with optional subtle sailboat/sun variation per wake).

### 6.6 Wi-Fi Drop (Local Web Portal)
* Off by default. When launched from the menu:
  * Connects to saved home Wi-Fi (or starts a fallback AP `mumeez-ereader` if no Wi-Fi is configured/reachable) and displays its local IP / URL on screen.
  * Serves a minimal light-mode web UI on port 80 to upload, download, rename, and delete files in `/books/`, `/notes/`, and `/cheatsheets/`.
  * Exposes a lightweight JSON manifest (`GET /api/manifest` returning `path`, `size`, and `mtime`) — a clean, firmware-defined baseline that **Seeker** can adapt to later without locking in a rigid sync schema today.
* Pressing `Exit` shuts down Wi-Fi immediately to conserve power.

### 6.7 Reading Log & Stats
* Records reading sessions (book path, pages turned, elapsed active reading minutes, date) to `/state/stats.json`.
* Displays a crisp 1-bit pixel-art activity heatmap (last 12–16 weeks), current streak, and totals per book.

---

## 6.8 Settled Engineering Calls (My Calls — Check While Reading)

* **Timekeeping without external RTC:** The CrowPanel 5.79" has no external battery-backed RTC, so we use the ESP32-S3's internal RTC, auto-sync via NTP whenever Wi-Fi Drop or Desk Mode connects to Wi-Fi, and include a simple rocker-driven Date/Time setter in Settings. If time is unset after a full battery drain, new notes fall back to `note-001.md`, `note-002.md`, and Desk/Stats show an "unsynced time" hint rather than bogus dates.
* **Character set & keyboard layout:** v1 targets ASCII + Latin-1 + common book typography (`á/é/í/ó/ú/ñ`, smart quotes `“”‘’`, em-dash `—`, ellipsis `…`, bullets/checkboxes) on a standard **US QWERTY BLE HID** keyboard layout. This covers English, Spanish (Mazatlán / El Faro), and standard EPUB typography cleanly within 8 MB Flash.
* **El Faro source & rendering:** Ported directly from `/Users/mumeez/Projects/mumeez-site/coast.js` into C++; static light-mode composition for sleep, optional subtle sailboat/sun shift on Desk Mode wakeups.
* **Seeker sync contract:** No fixed external schema assumed in v1; `/api/manifest` (`path`, `size`, `mtime`) and the `/books/` + `/notes/` folder layout provide a clean foundation for future Seeker integration.

---

## 7. MicroSD Directory Layout

```
/
├── books/         # .epub, .md, .txt books
├── notes/         # Markdown notes created in Writer or uploaded via Wi-Fi Drop
├── cheatsheets/   # Reference .md files
└── state/
    ├── covers/        # Cached 1-bit dithered EPUB cover thumbnails
    ├── reading.json   # Per-book reading positions & bookmarks
    ├── stats.json     # Reading session log
    └── config.json    # Wi-Fi creds, sleep timeout, refresh interval, font size
```

---

## 8. What's Left to the Builder

The following implementation details are intentionally left to the engineering plan and builder:
* Exact font rendering pipeline (pre-baked bitmap font arrays vs. runtime rasterization from `.ttf` into PSRAM cache) — must support crisp light-mode regular, bold, italic, mono, and H1–H3 sizes.
* Exact BLE HID Host library (`NimBLE-Arduino` vs. ESP-IDF `esp_hidh`) and pairing UX details.
* Exact EPUB decompression & XHTML stripping library (`miniz` / `uzlib` + streaming parser) fitting comfortably in 8 MB PSRAM.
* Exact CrowPanel 5.79" dual-SSD1683 driver integration (adapting Elecrow's official GitHub driver into `hal/esp32/`).
* Exact macOS simulator frontend (SDL2 or lightweight native window) and unit test framework for the Markdown engine, EPUB parser, and layout pagination.
