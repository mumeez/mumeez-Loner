# Mumeez E-Ink OS Implementation Plan

> **For agentic workers:** Implement this plan task-by-task using the orchestrator agent and its existing subagents, with the code-reviewer subagent before moving on. Steps use checkbox (`- [ ]`) syntax for tracking. The heavyweight `subagent-driven-development` skill is intentionally not installed here — do not add a separate review loop per task.

**Goal:** Build a personal, light-mode-only landscape (`792 × 272`) e-ink mini-OS in C++ for the Elecrow CrowPanel 5.79" (ESP32-S3) with an identical macOS SDL2 simulator, featuring an E-Reader (with cached 1-bit library covers, Serif/Sans-Serif typography, Focused Reading toggle, and per-book settings), a single-cursor Obsidian-style Live-Markdown Writer (BLE keyboard), Notes/Cheatsheets viewer, procedural 1-bit El Faro ambient/sleep mode, Wi-Fi Drop, and Reading Stats.

**Architecture:** Hardware-independent C++17 core (`src/core`, `src/gfx`, `src/art`, `src/markdown`, `src/epub`, `src/apps`) renders to a pure `792 × 272` 1-bit monochrome framebuffer (`1` = ink/black, `0` = paper/white) behind a thin HAL (`src/hal/hal.h`). The macOS build (`CMake` + `SDL2` + unit tests) and the ESP32-S3 firmware build (`PlatformIO` + Arduino-ESP32/ESP-IDF + CrowPanel dual-SSD1683 driver) compile the exact same core and app code.

**Tech Stack:** C++17, CMake + SDL2 (macOS simulator & unit tests), PlatformIO + ESP32-S3 (`esp32-s3-devkitc-1` / N8R8 8 MB Flash + 8 MB OPI PSRAM), Python 3 (offline font baking script for crisp 1-bit Serif/Sans-Serif/Mono bitmap fonts), `stb_image` (EPUB cover decoding), `miniz` (EPUB ZIP extraction), `ArduinoJson` or minimal JSON serializer, NimBLE / ESP-IDF BLE HID Host.

**Spec:** [design.md](file:///Users/mumeez/.gemini/antigravity/brain/c35a0d6d-9dbc-4aea-a1e5-f726c321be5e/design.md)

**Target Repo Path:** `/Users/mumeez/Projects/mumeez-eink`

---

## Global Constraints

- Display resolution is fixed landscape **792 × 272** 1-bit monochrome (`kScreenWidth = 792`, `kScreenHeight = 272`).
- **Light-mode only:** dark ink on matte white e-ink; no dark/inverted UI theme.
- **No portrait orientation** in v1.
- **No Undo/Redo or text selection/copy-paste** in v1 Writer (single-cursor editing only).
- **Character set:** ASCII + Latin-1 + common book typography (`á/é/í/ó/ú/ñ`, smart quotes `“”‘’`, em-dash `—`, ellipsis `…`, `•`, `☐`, `☑`) on US QWERTY BLE HID layout.
- **User-owned plain storage:** `/books/`, `/notes/`, `/cheatsheets/`, `/state/{covers/,reading.json,stats.json,config.json}` on MicroSD (or local sandbox dir in simulator).
- **Verified CrowPanel 5.79" pinout:** `CLK=12, MOSI=11, CS=45, DC=46, RST=47, BUSY=48, PWR=7, MENU=2, EXIT=1, ROTARY_UP=6, ROTARY_DOWN=4, ROTARY_PUSH=5`.
- **Conflict-free 5-button navigation:** `Exit` always goes back / up one folder / closes drawer; `Menu` short-press toggles context drawer; `Menu` long-press (≥700 ms) returns to Launcher (or sleeps from Launcher); `Rocker Up/Down` scrolls/turns/adjusts; `Rocker Push` confirms/opens/toggles (and quick-toggles Focused Reading inside Reader).
- **ESP32-S3 BLE only** (no Bluetooth Classic); Wi-Fi and BLE stay off by default unless needed.
- **Partial refresh discipline:** partial refresh for page turns, cursor movement, and active-line typing; full refresh every *N* updates (default 8 page turns / 25 line commits), on `Ctrl+R`, and before sleep.

---

## Review Focus

1. **Malformed or truncated UTF-8 / EPUB ZIPs on MicroSD:** Corrupted `.epub` archives, missing `META-INF/container.xml`, or invalid UTF-8 bytes in `.md`/`.txt` files must never crash or hang—return a clean error card or replace invalid bytes with `?`. *(Pinned in Task 4 & Task 5 tests.)*
2. **Unset wall-clock time after battery drain:** When `hal::Clock::isSynced()` is false, new Writer notes must fall back to sequential `note-001.md` without overwriting existing files, and Desk/Stats must render `"Time unsynced"` instead of `1970-01-01`. *(Pinned in Task 6 & Task 8 tests.)*
3. **Rapid typing & line-wrap boundary in Live-Markdown:** Typing or backspacing across `# ` / `- [ ] ` / `**bold**` markers, or wrapping a single 200-character unspaced word on a `792 px` line, must never underflow cursor indices, loop infinitely, or leave stale dirty rects. *(Pinned in Task 4 tests.)*
4. **Coverless, oversized, or non-JPEG EPUB covers:** An EPUB with a missing cover, a 4000×6000 PNG cover, or a broken cover path must either downscale safely within PSRAM budget or fall back to the generated typographic cover card without crashing. *(Pinned in Task 5 tests.)*
5. **Partial-refresh alignment & ghosting counter:** SSD1683 partial-refresh X-coordinates must be byte-aligned (multiples of 8 px) and clamped to `[0, 792) × [0, 272)`; crossing the anti-ghosting threshold must escalate to a full refresh and reset the counter. *(Pinned in Task 1 & Task 9 tests.)*

---

## File Structure

```
/Users/mumeez/Projects/mumeez-eink/
├── CMakeLists.txt                     # macOS simulator + CTest unit test suite
├── platformio.ini                     # ESP32-S3 CrowPanel 5.79" firmware build
├── docs/superpowers/
│   ├── specs/2026-12-13-mumeez-eink-design.md
│   └── plans/2026-12-13-mumeez-eink-plan.md
├── tools/
│   └── bake_fonts.py                  # Renders crisp 1-bit bitmap font tables (Serif, Sans, Mono)
├── src/
│   ├── hal/
│   │   ├── hal.h                      # Display, InputEvent, Storage, Clock, Power, Net interfaces
│   │   ├── sim/                       # SDL2 792x272 simulator + local FS + keyboard/button map
│   │   └── esp32/                     # CrowPanel dual-SSD1683, GPIO, SD, RTC, BLE HID, Wi-Fi Drop
│   ├── gfx/
│   │   ├── framebuffer.h/.cpp         # 792x272 1-bit buffer, primitives, dirty-rect tracking
│   │   ├── font.h/.cpp                # UTF-8 glyph lookup, metrics, crisp 1-bit text draw
│   │   ├── fonts_generated.h          # Baked Serif (3 sizes+bold/italic), Sans (3 sizes+bold), Mono
│   │   └── dither.h/.cpp              # Atkinson & Bayer 1-bit dithering + cover downscaler
│   ├── art/
│   │   └── coast.h/.cpp               # Procedural 1-bit El Faro port from mumeez-site/coast.js
│   ├── core/
│   │   ├── app.h                      # App interface, AppContext, AppId
│   │   ├── state.h/.cpp               # reading.json, stats.json, config.json persistence
│   │   └── os.h/.cpp                  # Main event loop, refresh policy, sleep timer, app switching
│   ├── markdown/
│   │   ├── document.h/.cpp            # Line-based UTF-8 Markdown document + single-cursor editing
│   │   ├── parser.h/.cpp              # Block (#, -, *, 1., - [ ]) & inline (**bold**, *it*, `code`)
│   │   └── renderer.h/.cpp            # Live-preview 1-bit layout & active-line dirty-band render
│   ├── epub/
│   │   ├── epub_reader.h/.cpp         # ZIP + OPF/spine/TOC + streaming XHTML text extractor
│   │   └── cover_cache.h/.cpp         # Cover extraction, downscale, Atkinson dither -> /state/covers/
│   └── apps/
│       ├── launcher/launcher_app.h/.cpp
│       ├── reader/reader_app.h/.cpp
│       ├── writer/writer_app.h/.cpp
│       ├── notes/notes_app.h/.cpp
│       ├── desk/desk_app.h/.cpp
│       ├── stats/stats_app.h/.cpp
│       ├── wifidrop/wifidrop_app.h/.cpp
│       └── settings/settings_app.h/.cpp
└── tests/
    ├── test_main.cpp                  # Minimal zero-dependency C++ test runner
    ├── test_framebuffer.cpp
    ├── test_font.cpp
    ├── test_coast.cpp
    ├── test_markdown.cpp
    ├── test_epub_and_covers.cpp
    ├── test_reader_app.cpp
    ├── test_writer_and_notes.cpp
    ├── test_state_and_os.cpp
    └── test_esp32_driver_logic.cpp
```

---

### Task 1: Project Scaffolding, 1-Bit Framebuffer, Dirty-Rect Refresh Policy & macOS SDL2 Simulator Shell

**Files:**
- Create: `CMakeLists.txt`, `src/hal/hal.h`, `src/gfx/framebuffer.h`, `src/gfx/framebuffer.cpp`, `src/hal/sim/sim_hal.h`, `src/hal/sim/sim_hal.cpp`, `src/main_sim.cpp`, `tests/test_main.cpp`, `tests/test_framebuffer.cpp`
- Copy: `design.md` → `docs/superpowers/specs/2026-12-13-mumeez-eink-design.md`, `plan.md` → `docs/superpowers/plans/2026-12-13-mumeez-eink-plan.md`

**Interfaces:**
- Produces:
  - `constexpr int kScreenWidth = 792; constexpr int kScreenHeight = 272;`
  - `struct Rect { int x, y, w, h; bool empty() const; Rect unionWith(const Rect&) const; Rect alignTo8Px() const; };`
  - `class Framebuffer`: `clear(bool ink = false)`, `setPixel(int x, int y, bool ink)`, `getPixel(int x, int y) const`, `drawHLine`, `drawVLine`, `drawRect`, `fillRect`, `blit1Bit`, `dirtyRect() const`, `clearDirty()`, `data() const` (`99 * 272` bytes).
  - `class RefreshPolicy`: `RefreshMode decide(bool forceFull, int threshold)` tracking partial-refresh count and escalating to `RefreshMode::Full` at threshold (Review Focus #5).
  - `hal::Display`, `hal::InputEvent` (rocker Up/Down/Push, MenuShort, MenuLong, Exit, KeyPress with UTF-8/KeyCode/modifiers), `hal::Storage`, `hal::Clock`, `hal::Power`, `hal::Net`.

- [ ] **Step 1: Initialize `/Users/mumeez/Projects/mumeez-eink` git repo, copy spec/plan docs, and write `tests/test_main.cpp` + `tests/test_framebuffer.cpp`**

Assert:
- `Framebuffer` starts white (`getPixel(0,0) == false`), `setPixel(10, 5, true)` sets ink and expands `dirtyRect()` to contain `(10, 5, 1, 1)`.
- Out-of-bounds `setPixel(-1, 0, true)` and `setPixel(792, 272, true)` are safely ignored without corrupting memory or dirty rect.
- `Rect{3, 10, 10, 20}.alignTo8Px()` returns `Rect{0, 10, 16, 20}` clamped to `792 × 272`.
- `RefreshPolicy(8)` returns `Partial` for calls 1–7, `Full` on call 8, resets counter, and returns `Full` immediately when `forceFull == true`.

- [ ] **Step 2: Run CMake + CTest to verify the test fails**

Run: `cmake -B build && cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL (missing `framebuffer.cpp` implementation).

- [ ] **Step 3: Implement `Framebuffer`, `RefreshPolicy`, `hal.h`, and the SDL2 `SimHal` window (`792 × 272` scaled 2× with optional `--snapshot out.png` flag)**

Map macOS keys in `SimHal`: `Up/Down` or `J/K` (when not in text mode) for Rocker Up/Down, `Return` for Push, `F1` for Menu, `Escape` for Exit, `Ctrl+R` for Clean Refresh, and pass full keyboard events cleanly to apps.

- [ ] **Step 4: Run tests and verify simulator launches cleanly**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: All `test_framebuffer` assertions PASS and `build/mumeez_sim` builds cleanly.

- [ ] **Step 5: Commit**

```bash
git add -A && git commit -m "feat: scaffold project, 792x272 1-bit framebuffer, and SDL2 simulator"
```

---

### Task 2: Crisp 1-Bit Typography Engine (Serif, Sans-Serif & Mono)

**Files:**
- Create: `tools/bake_fonts.py`, `src/gfx/font.h`, `src/gfx/font.cpp`, `src/gfx/fonts_generated.h`, `tests/test_font.cpp`

**Interfaces:**
- Consumes: `Framebuffer` (Task 1)
- Produces:
  - `enum class FontFamily { Serif, Sans, Mono };`
  - `enum class FontWeight { Regular, Bold, Italic };`
  - `enum class FontSize { Small, Medium, Large, H1, H2, H3 };`
  - `const Font& getFont(FontFamily, FontWeight, FontSize);`
  - `int measureText(const Font&, std::string_view utf8);`
  - `int drawText(Framebuffer&, const Font&, int x, int y, std::string_view utf8, int maxWidth = -1);`
  - `uint32_t nextUtf8Codepoint(std::string_view& s);`

- [ ] **Step 1: Write `tools/bake_fonts.py` to rasterize crisp 1-bit bitmap font headers**

Use macOS/bundled clean fonts (e.g., **Georgia / Charter / Literata** for Serif, **Atkinson Hyperlegible / Helvetica Neue / Inter** for Sans-Serif, **Menlo / JetBrains Mono** for Mono) via `Pillow` / `CoreText` with tuned 1-bit thresholding so glyphs are razor-sharp at 14px (Small), 17px (Medium), 21px (Large), and H3/H2/H1 sizes, covering ASCII `0x20–0x7E`, Latin-1 `0xA0–0xFF`, and book typography (`“”‘’—–…•☐☑`).

- [ ] **Step 2: Write failing test `tests/test_font.cpp`**

Assert:
- `getFont(FontFamily::Serif, Regular, Medium)` and `getFont(FontFamily::Sans, Regular, Medium)` return distinct non-empty font tables with `lineHeight > 0`.
- `measureText` returns positive width for `"El Faro — Mazatlán “Hola”"` (testing Latin-1 `á` and smart quotes/em-dash).
- `nextUtf8Codepoint` handles truncated/invalid UTF-8 bytes without infinite loop and returns `U'?'`.
- `drawText` inks pixels inside `[x, x + measureText]` and stays within `maxWidth` when clipped.

- [ ] **Step 3: Run test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 4: Generate `src/gfx/fonts_generated.h` and implement `src/gfx/font.cpp`**

- [ ] **Step 5: Run tests to verify pass and commit**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: PASS.

```bash
git add tools/ src/gfx/font.* src/gfx/fonts_generated.h tests/test_font.cpp CMakeLists.txt
git commit -m "feat: add crisp 1-bit Serif, Sans-Serif, and Mono font engine"
```

---

### Task 3: 1-Bit Dithering & Procedural El Faro Coast Art (Ported from `mumeez-site/coast.js`)

**Files:**
- Create: `src/gfx/dither.h`, `src/gfx/dither.cpp`, `src/art/coast.h`, `src/art/coast.cpp`, `tests/test_coast.cpp`

**Interfaces:**
- Consumes: `Framebuffer` (Task 1)
- Produces:
  - `void ditherGrayTo1Bit(const uint8_t* gray, int srcW, int srcH, Framebuffer& fb, int dstX, int dstY, int dstW, int dstH, DitherMode mode = DitherMode::Atkinson);`
  - `void drawElFaroCoast(Framebuffer& fb, Rect bounds, int wavePhase = 0);` (1-bit light-mode port of `/Users/mumeez/Projects/mumeez-site/coast.js` — Cerro del Crestón, El Faro lighthouse, Mazatlán bay, islands, sailboat, clouds, birds).
  - `void drawMumeezWordmark(Framebuffer& fb, int x, int y, int scale = 2);`

- [ ] **Step 1: Write failing test `tests/test_coast.cpp`**

Assert:
- `ditherGrayTo1Bit` on a 50% gray buffer produces a balanced black/white pattern (ink ratio between 35% and 65%) and on 255 (white) produces 0 ink pixels.
- `drawElFaroCoast(fb, Rect{0, 0, 792, 272}, 0)` draws non-trivial 1-bit art (ink coverage between 10% and 60%), stays strictly inside `bounds`, and is deterministic for the same `wavePhase`.
- `drawMumeezWordmark` inks pixels inside expected bounding box.

- [ ] **Step 2: Run test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Implement `dither.cpp` (bilinear downscale + Atkinson/Bayer 1-bit dither) and `coast.cpp` (porting `coast.js` daylight palette to luminance + Atkinson dithering with crisp 1-bit ink outlines for lighthouse, sailboat, and birds)**

- [ ] **Step 4: Run tests to verify pass and commit**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: PASS.

```bash
git add src/gfx/dither.* src/art/coast.* tests/test_coast.cpp CMakeLists.txt
git commit -m "feat: add 1-bit Atkinson dithering and procedural El Faro coast renderer"
```

---

### Task 4: Live-Preview Markdown Engine (Document Model, Parser & Partial-Refresh Renderer)

**Files:**
- Create: `src/markdown/document.h`, `src/markdown/document.cpp`, `src/markdown/parser.h`, `src/markdown/parser.cpp`, `src/markdown/renderer.h`, `src/markdown/renderer.cpp`, `tests/test_markdown.cpp`

**Interfaces:**
- Consumes: `Framebuffer`, `Font` (Tasks 1–2)
- Produces:
  - `class MarkdownDocument`: `load(std::string_view)`, `serialize() const`, `insertChar(std::string_view utf8)`, `backspace()`, `del()`, `enter()` (auto-continues `- `, `* `, `1. `, `- [ ] `; exits list on empty item), `tab(bool shift)`, `toggleCheckbox()`, `moveLeft/Right/Up/Down/Home/End/PageUp/PageDown`, `cursorLine()`, `cursorCol()`, `lineCount()`, `lineText(int)`.
  - `struct ParsedLine` (`BlockType`: `Paragraph, H1, H2, H3, Bullet, Numbered, CheckboxUnchecked, CheckboxChecked`, `prefixLen`, `indentLevel`, `std::vector<InlineSpan>` with `Plain, Bold, Italic, Code` and syntax-visibility flag based on cursor column).
  - `ParsedLine parseMarkdownLine(std::string_view raw, int cursorCol = -1);`
  - `class MarkdownRenderer`: `render(Framebuffer&, const MarkdownDocument&, Rect viewport, int scrollY, bool readOnly, FontFamily font, FontSize size)` returning `Rect dirtyBand` for partial refresh.

- [ ] **Step 1: Write failing test `tests/test_markdown.cpp`**

Assert:
- `parseMarkdownLine("# Hello", /*cursorCol=*/5)` returns `BlockType::H1`, hides `# ` (`displayText == "Hello"`).
- `parseMarkdownLine("# Hello", /*cursorCol=*/0)` reveals raw `# ` for editing.
- `parseMarkdownLine("- [ ] Buy ink", 10)` returns `CheckboxUnchecked`; `doc.toggleCheckbox()` mutates raw line to `"- [x] Buy ink"`.
- `parseMarkdownLine("Use **bold**, *it*, `code`", /*cursorCol=*/0)` hides `**`, `*`, `` ` `` delimiters; moving `cursorCol` inside `**bold**` reveals `**`.
- `doc.enter()` on `"- Item 1"` inserts `"- "` on next line; `doc.enter()` on `"1. First"` inserts `"2. "`; `doc.enter()` on empty `"- "` clears the prefix.
- Review Focus #3: Backspacing across `# `, `- [ ] `, and `**bold**`, and rendering a 200-character unspaced word on a `792 px` viewport completes cleanly with valid cursor bounds and no infinite loop.
- Review Focus #1: Loading a buffer containing invalid UTF-8 bytes does not crash and preserves valid surrounding text.

- [ ] **Step 2: Run test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Implement `document.cpp`, `parser.cpp`, and `renderer.cpp`**

Keep single-cursor model lean (line vector, byte-safe UTF-8 cursor movement); compute exact dirty horizontal band when only the active line changes so e-ink partial refresh is minimal.

- [ ] **Step 4: Run tests to verify pass and commit**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: PASS.

```bash
git add src/markdown/ tests/test_markdown.cpp CMakeLists.txt
git commit -m "feat: add Obsidian-style live-preview Markdown engine and renderer"
```

---

### Task 5: EPUB Streaming Reader & Cached 1-Bit Library Cover Extractor

**Files:**
- Create: `src/epub/epub_reader.h`, `src/epub/epub_reader.cpp`, `src/epub/cover_cache.h`, `src/epub/cover_cache.cpp`, `third_party/miniz/` (or single-header `miniz.c/.h`), `third_party/stb_image.h`, `tests/test_epub_and_covers.cpp`

**Interfaces:**
- Consumes: `hal::Storage`, `ditherGrayTo1Bit` (Tasks 1, 3)
- Produces:
  - `struct BookMeta { std::string path, title, author, coverCachePath; bool isEpub; };`
  - `struct TocEntry { std::string title; int spineIndex; };`
  - `class EpubReader`: `open(hal::Storage&, const std::string& path)`, `meta()`, `toc()`, `spineCount()`, `extractChapterText(int spineIndex)` (strips XHTML tags/images cleanly, decodes HTML entities `&amp;`, `&mdash;`, `&ldquo;`, etc.).
  - `class CoverCache`: `ensureCover(hal::Storage&, const BookMeta&, int thumbW = 96, int thumbH = 144)` → decodes EPUB cover JPEG/PNG via `stb_image`, downscales + Atkinson-dithers into `/state/covers/<hash>.1bit`, or returns `false` so UI draws a typographic fallback card.

- [ ] **Step 1: Write failing test `tests/test_epub_and_covers.cpp`**

Create a tiny in-test valid `.epub` ZIP (with `container.xml`, `content.opf`, 2 XHTML chapters, and a tiny valid PNG cover) plus a corrupted `.epub` and a coverless `.epub`.
Assert:
- `EpubReader::open` parses title, author, TOC, and extracts clean plain text from both chapters (HTML tags stripped, entities decoded, inline `<img>` skipped).
- `CoverCache::ensureCover` writes a cached `96 × 144` 1-bit cover file on first call and hits cache on second call.
- Review Focus #1 & #4: Corrupted ZIP returns `false` cleanly; coverless EPUB or invalid cover image returns `false` from `ensureCover` without crashing.

- [ ] **Step 2: Run test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Vendor `miniz` + `stb_image.h` (with `STBI_ONLY_JPEG`, `STBI_ONLY_PNG` to stay tiny) and implement `epub_reader.cpp` & `cover_cache.cpp`**

- [ ] **Step 4: Run tests to verify pass and commit**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: PASS.

```bash
git add third_party/ src/epub/ tests/test_epub_and_covers.cpp CMakeLists.txt
git commit -m "feat: add streaming EPUB reader and cached 1-bit cover extractor"
```

---

### Task 6: Persistence Layer (`reading.json`, `stats.json`, `config.json`) & Core OS Event Loop

**Files:**
- Create: `src/core/app.h`, `src/core/state.h`, `src/core/state.cpp`, `src/core/os.h`, `src/core/os.cpp`, `tests/test_state_and_os.cpp`

**Interfaces:**
- Consumes: `hal::*`, `Framebuffer`, `RefreshPolicy`, `FontFamily`, `FontSize` (Tasks 1–2)
- Produces:
  - `struct BookTypography { FontFamily font = Serif; FontSize size = Medium; int lineSpacing = 1; int margin = 1; bool focusedMode = false; };`
  - `struct BookProgress { int spineIndex = 0; int charOffset = 0; std::vector<int> bookmarks; BookTypography typo; };`
  - `struct GlobalConfig { std::string wifiSsid, wifiPass; int sleepMinutes = 10; int deskRefreshMinutes = 30; int readerFullRefreshEvery = 8; BookTypography defaultTypo; };`
  - `struct ReadingSession { std::string dateYmd; std::string bookPath; int pagesTurned; int minutes; };`
  - `class StateStore`: load/save `reading.json`, `stats.json`, `config.json` atomically; `nextFallbackNotePath(hal::Storage&)` returning `YYYY-MM-DD-HHMM.md` when clock synced or non-colliding `note-001.md` when unsynced (Review Focus #2).
  - `class MumeezOS`: registers apps, dispatches `hal::InputEvent`, enforces `RefreshPolicy`, triggers idle sleep → El Faro screen.

- [ ] **Step 1: Write failing test `tests/test_state_and_os.cpp`**

Assert:
- Round-trip save/load of `BookProgress` (including per-book `BookTypography`: Serif/Sans, size, spacing, margins, `focusedMode`), `GlobalConfig`, and `ReadingSession` list.
- Review Focus #2: When `Clock::isSynced() == false` and `/notes/note-001.md` already exists, `nextFallbackNotePath` returns `/notes/note-002.md` without overwriting.
- Idle timeout in `MumeezOS` transitions cleanly to sleep with a full refresh.

- [ ] **Step 2: Run test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Implement `state.cpp` and `os.cpp`**

- [ ] **Step 4: Run tests to verify pass and commit**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: PASS.

```bash
git add src/core/ tests/test_state_and_os.cpp CMakeLists.txt
git commit -m "feat: add JSON state store, per-book typography config, and OS loop"
```

---

### Task 7: E-Reader App (Library Cover Shelf, Pagination, Focused Reading Toggle & Per-Book Typography Drawer)

**Files:**
- Create: `src/apps/reader/reader_app.h`, `src/apps/reader/reader_app.cpp`, `tests/test_reader_app.cpp`

**Interfaces:**
- Consumes: `EpubReader`, `CoverCache`, `StateStore`, `Font`, `Framebuffer`, `App` (Tasks 1, 2, 5, 6)
- Produces:
  - `class ReaderApp : public App` supporting Library View (horizontal cover shelf showing cached 1-bit covers + typographic fallback cards) and Reading View (`.epub`, `.md`, `.txt` pagination, Rocker Up/Down page turns, Menu drawer with: **Focused Reading** toggle, **Font** Serif/Sans, **Size** Small/Medium/Large, **Spacing** Compact/Normal/Relaxed, **Margins** Narrow/Medium/Wide, **Bookmarks**, **TOC**, **Clean Refresh**, **Library**).

- [ ] **Step 1: Write failing test `tests/test_reader_app.cpp`**

Assert:
- Opening a book paginates text deterministically; turning forward and back returns to exact character offset 0.
- `Rocker Push` in Reading View quick-toggles `focusedMode` (hiding the bottom progress strip and reclaiming its vertical rows for text) and persists per-book in `StateStore`; `MenuShort` opens/closes the Reader Drawer without conflicting with `Rocker Push`; `Exit` closes the drawer first and only returns to Library when no drawer is open.
- Nested folders inside `/books/` (e.g. `/books/sci-fi/book.epub`) traverse cleanly: `Rocker Push` enters folder, breadcrumb displays `/books/sci-fi/`, and `Exit` pops back to `/books/` before returning to Launcher.
- Changing Font Family (Serif ↔ Sans), Size, Spacing, or Margins re-paginates while preserving current `charOffset` and saves per-book overrides without mutating other books.
- Library view renders cached 1-bit cover when present and typographic fallback card when absent.

- [ ] **Step 2: Run test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Implement `reader_app.cpp`**

- [ ] **Step 4: Run tests to verify pass and commit**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: PASS.

```bash
git add src/apps/reader/ tests/test_reader_app.cpp CMakeLists.txt
git commit -m "feat: add E-Reader app with cover shelf, focused mode, and per-book typography"
```

---

### Task 8: Writer, Notes/Cheatsheets, El Faro Desk/Sleep, Reading Stats, Launcher & Settings Apps (Full Interactive macOS Simulator)

**Files:**
- Create: `src/apps/writer/writer_app.h/.cpp`, `src/apps/notes/notes_app.h/.cpp`, `src/apps/desk/desk_app.h/.cpp`, `src/apps/stats/stats_app.h/.cpp`, `src/apps/launcher/launcher_app.h/.cpp`, `src/apps/settings/settings_app.h/.cpp`, `src/apps/wifidrop/wifidrop_app.h/.cpp`, `tests/test_writer_and_notes.cpp`
- Modify: `src/main_sim.cpp` (wire full `MumeezOS` with all apps + sample `/books/`, `/notes/`, `/cheatsheets/` fixture folder)

**Interfaces:**
- Consumes: `MarkdownDocument`, `MarkdownRenderer`, `drawElFaroCoast`, `drawMumeezWordmark`, `StateStore`, `MumeezOS` (Tasks 1–7)
- Produces: Complete interactive `792 × 272` OS running end-to-end in `build/mumeez_sim`.

- [ ] **Step 1: Write failing test `tests/test_writer_and_notes.cpp`**

Assert:
- `WriterApp` creates a new note, accepts keystrokes `# Title\n- [ ] Task`, renders live Markdown, autosaves plain `.md` to `/notes/`.
- `NotesApp` opens `/notes/` and `/cheatsheets/` with rocker navigation only, and toggling a checkbox with Rocker Push updates `- [ ]` → `- [x]` on disk.
- Review Focus #2: `DeskApp` and `StatsApp` render `"Time unsynced"` cleanly when `Clock::isSynced() == false`, and render date/time + 12-week 1-bit pixel heatmap when synced.

- [ ] **Step 2: Run test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Implement all 7 apps (`WriterApp`, `NotesApp`, `DeskApp`, `StatsApp`, `LauncherApp`, `SettingsApp`, `WifiDropApp` UI shell) and wire into `src/main_sim.cpp`**

- [ ] **Step 4: Run full unit test suite AND render PNG snapshots of Launcher, E-Reader (Normal + Focused), Live-Markdown Writer, and El Faro Desk Mode from `mumeez_sim --snapshot` for visual verification**

Run: `cmake --build build && ctest --test-dir build --output-on-failure`
Expected: All tests PASS; simulator window runs interactively with Mac keyboard.

- [ ] **Step 5: Commit**

```bash
git add src/apps/ src/main_sim.cpp tests/test_writer_and_notes.cpp CMakeLists.txt
git commit -m "feat: add Writer, Notes, El Faro Desk, Stats, Launcher, Settings apps"
```

---

### Task 9: ESP32-S3 CrowPanel 5.79" Hardware Backend (Dual-SSD1683 E-Ink, GPIO Buttons, MicroSD, Deep Sleep & Internal RTC)

**Files:**
- Create: `platformio.ini`, `src/hal/esp32/crowpanel_display.h/.cpp`, `src/hal/esp32/esp32_hal.h/.cpp`, `src/main_esp32.cpp`, `tests/test_esp32_driver_logic.cpp`

**Interfaces:**
- Consumes: `hal.h`, `MumeezOS` (Tasks 1, 6, 8)
- Produces:
  - Pure host-testable dual-SSD1683 framebuffer split helper (`splitDualSsd1683Buffers(const Framebuffer&, uint8_t* left400, uint8_t* right400)` handling the 5.79" 272×792 side-by-side controller geometry).
  - Full PlatformIO firmware target compiling cleanly for ESP32-S3-N8R8 (`8 MB Flash`, `8 MB OPI PSRAM`), using verified pins (`CLK=12, MOSI=11, CS=45, DC=46, RST=47, BUSY=48, PWR=7, MENU=2, EXIT=1, ROTARY_UP=6, ROTARY_DOWN=4, ROTARY_PUSH=5`), MicroSD FAT32, internal RTC + timer/GPIO deep-sleep wakeup.

- [ ] **Step 1: Write failing host test `tests/test_esp32_driver_logic.cpp`**

Assert:
- `splitDualSsd1683Buffers` maps pixel `(0, 0)` and `(791, 271)` to the exact expected byte/bit offsets in the left and right SSD1683 halves (matching Elecrow's CrowPanel 5.79" dual-controller memory layout).
- Partial-refresh window calculation clamps and byte-aligns X coordinates per Review Focus #5.

- [ ] **Step 2: Run host test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Implement `crowpanel_display.cpp`, `esp32_hal.cpp`, `main_esp32.cpp`, and `platformio.ini`**

- [ ] **Step 4: Verify host tests pass and PlatformIO ESP32-S3 firmware compiles**

Run: `ctest --test-dir build --output-on-failure && pio run` *(install `platformio` via Homebrew if not yet present)*
Expected: Host tests PASS and `pio run` produces `.pio/build/crowpanel579/firmware.bin` with 0 errors.

- [ ] **Step 5: Commit**

```bash
git add platformio.ini src/hal/esp32/ src/main_esp32.cpp tests/test_esp32_driver_logic.cpp CMakeLists.txt
git commit -m "feat: add ESP32-S3 CrowPanel 5.79 dual-SSD1683 HAL and PlatformIO build"
```

---

### Task 10: ESP32-S3 BLE HID Keyboard Host & Wi-Fi Drop HTTP Server (`/api/manifest` + Light-Mode Web UI)

**Files:**
- Create: `src/hal/esp32/ble_keyboard.h/.cpp`, `src/hal/esp32/wifi_drop_server.h/.cpp`
- Modify: `src/hal/esp32/esp32_hal.cpp`, `src/apps/wifidrop/wifidrop_app.cpp`, `src/apps/settings/settings_app.cpp`, `tests/test_esp32_driver_logic.cpp`

**Interfaces:**
- Consumes: `hal::InputEvent`, `hal::Storage`, `hal::Clock`, `StateStore` (Tasks 1, 6, 9)
- Produces:
  - Pure host-testable USB/BLE HID usage-code → US QWERTY `hal::InputEvent` translator (`hidUsageToEvent(uint8_t usage, uint8_t modifiers)`).
  - Pure host-testable `/api/manifest` JSON builder (`buildManifestJson(hal::Storage&)`) listing `/books/`, `/notes/`, `/cheatsheets/` with `path`, `size`, `mtime`.
  - ESP32-S3 BLE HID Host (scan, bond/pair, auto-reconnect in Writer mode, off otherwise) and on-demand Wi-Fi STA/fallback-AP `mumeez-ereader` + NTP clock sync + minimal light-mode upload/download/delete web portal on port 80.

- [ ] **Step 1: Write failing host tests in `tests/test_esp32_driver_logic.cpp`**

Assert:
- `hidUsageToEvent` maps letters, Shift+`3` → `#`, Shift+`8` → `*`, `[`, `]`, arrows, Backspace, Enter, Tab, `Ctrl+Space`, `Ctrl+R`, `Esc` accurately.
- `buildManifestJson` outputs valid JSON with `path`, `size`, `mtime` for files under `/books/`, `/notes/`, `/cheatsheets/`.

- [ ] **Step 2: Run host test to verify failure**

Run: `cmake --build build --target test_eink && ctest --test-dir build --output-on-failure`
Expected: FAIL.

- [ ] **Step 3: Implement `ble_keyboard.cpp` (NimBLE / ESP-IDF HID Host) and `wifi_drop_server.cpp` (ESPAsyncWebServer / WebServer + NTP sync + `/api/manifest`)**

- [ ] **Step 4: Run full host test suite and PlatformIO ESP32-S3 build**

Run: `ctest --test-dir build --output-on-failure && pio run`
Expected: All host tests PASS and `pio run` succeeds cleanly.

- [ ] **Step 5: Commit**

```bash
git add src/hal/esp32/ src/apps/wifidrop/ src/apps/settings/ tests/test_esp32_driver_logic.cpp
git commit -m "feat: add ESP32-S3 BLE HID keyboard host and Wi-Fi Drop server"
```
