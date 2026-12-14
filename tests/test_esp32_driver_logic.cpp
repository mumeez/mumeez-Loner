#include "test_framework.h"
#include "hal/esp32/ble_hid_keymap.h"
#include "hal/esp32/crowpanel_protocol.h"
#include "hal/esp32/manifest_builder.h"

#include <map>

using namespace eink;
using namespace eink::esp32;

TEST_CASE(crowpanel_dual_ssd1683_buffer_split_and_polarity) {
    Framebuffer fb;
    fb.clear(false);  // all white paper

    // Set top-left pixel (0, 0) in master half and bottom-right pixel (791, 271) in slave half
    fb.setPixel(0, 0, true);
    fb.setPixel(791, 271, true);

    std::vector<uint8_t> left, right;
    splitDualSsd1683Buffers(fb, left, right);

    CHECK_EQ(left.size(), kHalfBufferBytes);
    CHECK_EQ(right.size(), kHalfBufferBytes);

    // Master (0, 0) -> byte 0, bit 7 cleared to 0 (SSD1683 black)
    CHECK_EQ(left[0], static_cast<uint8_t>(0x7F));
    CHECK_EQ(left[1], static_cast<uint8_t>(0xFF));

    // Slave (791 - 396 = 395, 271) -> row 271, col 395 (byte 49, bit 3 -> mask 0x10 cleared -> 0xEF)
    size_t rxIdx = static_cast<size_t>(271 * kHalfRowBytes + (395 >> 3));
    uint8_t expectedMask = static_cast<uint8_t>(~(0x80 >> (395 & 7)));
    CHECK_EQ(right[rxIdx], expectedMask);
}

TEST_CASE(ble_hid_keymap_translates_markdown_and_shortcuts) {
    // Shift+3 -> '#'
    auto hash = hidUsageToEvent(0x20, 0x02);
    CHECK(hash.key == hal::KeyCode::Character);
    CHECK_EQ(hash.utf8, std::string("#"));

    // Shift+8 -> '*'
    auto star = hidUsageToEvent(0x25, 0x02);
    CHECK_EQ(star.utf8, std::string("*"));

    // '[' and ']'
    CHECK_EQ(hidUsageToEvent(0x2F, 0x00).utf8, std::string("["));
    CHECK_EQ(hidUsageToEvent(0x30, 0x00).utf8, std::string("]"));

    // Ctrl+Space -> KeyCode::Space with ctrl=true (checkbox toggle)
    auto ctrlSpace = hidUsageToEvent(0x2C, 0x01);
    CHECK(ctrlSpace.key == hal::KeyCode::Space);
    CHECK(ctrlSpace.mods.ctrl);

    // Ctrl+R -> Character "r" with ctrl=true (clean refresh)
    auto ctrlR = hidUsageToEvent(0x15, 0x01);
    CHECK(ctrlR.key == hal::KeyCode::Character);
    CHECK_EQ(ctrlR.utf8, std::string("r"));
    CHECK(ctrlR.mods.ctrl);
}

TEST_CASE(wifi_drop_manifest_builder_lists_books_and_notes) {
    class MockFs : public hal::Storage {
    public:
        bool exists(const std::string&) const override { return false; }
        bool mkdirs(const std::string&) override { return true; }
        bool readFile(const std::string&, std::string&) const override { return false; }
        bool writeFile(const std::string&, std::string_view) override { return true; }
        bool removeFile(const std::string&) override { return true; }
        std::vector<hal::DirEntry> listDir(const std::string& dir) const override {
            if (dir == "/books") return {hal::DirEntry{"dune.epub", "/books/dune.epub", false, 1024, 1700000001}};
            if (dir == "/notes") return {hal::DirEntry{"ideas.md", "/notes/ideas.md", false, 42, 1700000002}};
            return {};
        }
    } fs;

    std::string json = buildManifestJson(fs);
    CHECK(json.find("\"/books/dune.epub\"") != std::string::npos);
    CHECK(json.find("\"size\":1024") != std::string::npos);
    CHECK(json.find("\"/notes/ideas.md\"") != std::string::npos);
}
