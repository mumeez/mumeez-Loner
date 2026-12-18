# Loner reading, writing and home screen implementation plan

**Goal** — Return to a book or draft quickly, keep unsaved work recoverable and make reading progress accurate.

**Architecture** — Keep chapter traversal in Reader, save recovery in Writer and recent paths in StateStore. The OS signals sleep and wake and checks for pending writes before leaving Writer.

**Tech stack** — C++17, CMake, SDL2 simulator, ESP32-S3, existing storage and test doubles.

**Spec** — [E-ink design](../specs/2026-12-13-mumeez-eink-design.md) with the approved changes below.

## Global constraints

Keep the 792 × 272 monochrome layout, El Faro art, existing controls and local files. Preserve in-progress clock edits. Use no new dependencies. Keep personal books out of Git. No commits or pushes.

## Review focus

1. Old bookmarks have no chapter. Preserve their offsets under the saved chapter, the only available hint.
2. An image-only last section must leave the current page intact.
3. A sleep and wake cycle must not add sleeping time.
4. A failed SD write must leave the only draft recoverable even after a long Menu press.
5. A missing recent file must not be silently recreated.

## Verification loop

Configure once with `cmake -S . -B build`. For each task run `cmake --build build -j 4 && ctest --test-dir build --output-on-failure` after adding tests and again after implementing. Expect the new assertions to fail initially and the complete suite to pass afterward.

### 1. Reader navigation and marks

- [ ] Extend the stored ZIP fixture in tests/test_epub_and_covers.cpp with leading, intervening and trailing images. Check forward, reverse and Next Chapter. Mark both text openings and reload with `CHECK_EQ(got.bookmarks.size(), 2u)`. Test legacy data in tests/test_state_and_os.cpp.
- [ ] Verify the failures.
- [ ] In src/core/state.{h,cpp} pair each bookmark offset with the spine index. Persist a companion integer array alongside the old offsets. Use both values for toggling and rendering in src/apps/reader/reader_app.cpp.
- [ ] Replace loadCurrentChapter in src/apps/reader/reader_app.{h,cpp} with `bool loadReadableChapter(int start, int direction)`. Search within bounds, committing position only after finding text. Preserve offsets on direct resume. Distinguish extraction failures from image pages in src/epub/epub_reader.{h,cpp}.
- [ ] Run the suite and check the local copy of The Stand using temporary state.

### 2. Reading time

- [ ] In tests/test_state_and_os.cpp use MockClock for 30 seconds reading, 10 minutes sleeping and 30 seconds reading. Check `CHECK_EQ(state.sessions().front().minutes, 1)` and zero minutes for rapid initial turns.
- [ ] Verify the failures.
- [ ] Add default `void onSleep(const AppContext&)` and `void onWake(const AppContext&)` hooks in src/core/app.h and dispatch from src/core/os.cpp. In Reader checkpoint elapsed milliseconds on turn, exit and sleep. Restart at open and wake. Preserve sub-minute remainders per book and date in StateStore. Count forward turns independently.
- [ ] Run the suite.

### 3. Writer recovery

- [ ] In tests/test_writer_and_notes.cpp simulate a refused write, new note, picker, long Menu and retry. Check `CHECK(writer.document().isDirty())` until successful retry, then verify the exact saved text.
- [ ] Verify the failures.
- [ ] Make `bool saveNote(const AppContext&)` in src/apps/writer/writer_app.{h,cpp} clear dirty state only on success. Show a persistent retry action on failure. Guard replacement and navigation including keyboard shortcuts. Add a default `bool canLeave(const AppContext&)` in src/core/app.h and check in src/core/os.cpp before app changes or deep sleep. In src/hal/esp32/esp32_hal.cpp compare the SD write count with data.size() and return false on short writes. Check the simulator storage result too.
- [ ] Run the suite.

### 4. Resume shortcuts and Tools

- [ ] In tests/test_state_and_os.cpp capture navigation targets. Check fresh start, reboot, missing paths, long titles, Tools and Back. Verify `CHECK_EQ(target, AppId::Reader)` with the actual last book path.
- [ ] Verify the failures.
- [ ] Persist recent book and note paths in src/core/state.{h,cpp} only after successful open or save. Validate paths under /books and /notes. Avoid redundant writes. Pass paths through AppContext::navigate.
- [ ] In src/apps/launcher/launcher_app.{h,cpp} lead with Continue and Resume writing when available. Fall back to Library and New note. Keep Library, Notes, El Faro and Settings reachable. Put Stats and Wi-Fi Drop under Tools with Exit returning home.
- [ ] Run the suite and inspect fresh and returning simulator snapshots at native size. Run `git diff --check`. Record hardware checks separately when a device is available.

## December 14 simulator results

The four changes above are implemented. The added reader options are Atkinson Hyperlegible in three sizes and independent Focus and Hide bar switches. Focus uses a one-pixel overstrike on the first half of Latin words, capped at four letters. The rocker still toggles the footer.

All 32 desktop tests passed. A separate read-only book test using temporary simulator state opened The Stand at its first text section, skipped an intervening illustration and restored the saved section. The ESP32 build and device behavior remain unverified. Test real SD failures, sleep, page refresh and character weight on the CrowPanel next.

## December 14 firmware verification

The reader now offers 8, 10 and 12 pt, defaulting to 10 pt. Writer keeps unsaved edits after a failed write. Exit opens confirmation, Exit again returns to editing, rocker press retries and a short Menu press discards the unsaved draft.

The desktop suite now passes 37 tests. PlatformIO built crowpanel579 using Espressif32 9.0.0 and NimBLE-Arduino 2.6.0. Static RAM usage was 61,244 of 327,680 bytes, and program usage was 1,823,979 of 3,342,336 bytes. The ESP32-S3 image checksum and validation hash passed. No device was flashed. Verify SD recovery, BLE pairing, available heap with a large EPUB and Focus at 8 and 10 pt on hardware next.
