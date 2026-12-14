#include "test_framework.h"
#include "markdown/document.h"
#include "markdown/parser.h"
#include "markdown/renderer.h"

using namespace eink;
using namespace eink::md;

TEST_CASE(markdown_live_headers_and_prefix_hiding) {
    auto p = parseMarkdownLine("# El Faro", 5);
    CHECK(p.block == BlockType::H1);
    CHECK(!p.showRawPrefix);
    CHECK_EQ(p.displayText, std::string("El Faro"));

    // Cursor inside prefix reveals raw '#' for editing
    auto pEdit = parseMarkdownLine("# El Faro", 0);
    CHECK(pEdit.block == BlockType::H1);
    CHECK(pEdit.showRawPrefix);
    CHECK_EQ(pEdit.displayText, std::string("# El Faro"));

    auto h2 = parseMarkdownLine("## Subheading", -1);
    CHECK(h2.block == BlockType::H2);
    CHECK_EQ(h2.displayText, std::string("Subheading"));

    auto h3 = parseMarkdownLine("### Notes", -1);
    CHECK(h3.block == BlockType::H3);
    CHECK_EQ(h3.displayText, std::string("Notes"));
}

TEST_CASE(markdown_bullets_numbers_checkboxes_and_inline_spans) {
    auto b = parseMarkdownLine("- Buy paper", 5);
    CHECK(b.block == BlockType::Bullet);
    CHECK_EQ(b.displayText, std::string("Buy paper"));

    auto n = parseMarkdownLine("1. First item", 5);
    CHECK(n.block == BlockType::Numbered);
    CHECK_EQ(n.listNumber, 1);
    CHECK_EQ(n.displayText, std::string("First item"));

    auto cb = parseMarkdownLine("- [ ] Read chapter", 10);
    CHECK(cb.block == BlockType::CheckboxUnchecked);
    CHECK_EQ(cb.displayText, std::string("Read chapter"));

    // Inline styles hide delimiters when cursor is outside
    auto inl = parseMarkdownLine("Use **bold**, *it*, `code`", 0);
    CHECK_EQ(inl.displayText, std::string("Use bold, it, code"));

    // Cursor inside **bold** reveals **
    auto inlEdit = parseMarkdownLine("Use **bold**, *it*, `code`", 6);
    CHECK(inlEdit.displayText.find("**bold**") != std::string::npos);
}

TEST_CASE(markdown_document_list_continuation_and_checkbox_toggle) {
    MarkdownDocument doc;
    doc.load("- Item 1");
    doc.moveEnd();
    doc.enter();
    CHECK_EQ(doc.lineCount(), 2);
    CHECK_EQ(doc.lineText(1), std::string("- "));

    // Enter on empty bullet exits list
    doc.enter();
    CHECK_EQ(doc.lineCount(), 2);
    CHECK_EQ(doc.lineText(1), std::string(""));

    // Numbered list auto-increments
    doc.load("1. First");
    doc.moveEnd();
    doc.enter();
    CHECK_EQ(doc.lineText(1), std::string("2. "));

    // Checkbox toggle
    doc.load("- [ ] Ship firmware");
    CHECK(doc.toggleCheckbox());
    CHECK_EQ(doc.lineText(0), std::string("- [x] Ship firmware"));
    CHECK(doc.toggleCheckbox());
    CHECK_EQ(doc.lineText(0), std::string("- [ ] Ship firmware"));
}

TEST_CASE(markdown_edge_cases_long_word_backspacing_and_bad_utf8) {
    // Review Focus #1: invalid UTF-8 bytes don't crash
    std::string bad = "Hello ";
    bad.push_back(static_cast<char>(0xFF));
    bad += " world";
    MarkdownDocument doc;
    doc.load(bad);
    CHECK(doc.lineText(0).find("Hello") != std::string::npos);
    CHECK(doc.lineText(0).find("world") != std::string::npos);

    // Review Focus #3: backspacing across prefix and wrapping 200-char unspaced word
    doc.load("# Title");
    doc.moveEnd();
    for (int i = 0; i < 20; ++i) doc.backspace();
    CHECK_EQ(doc.lineText(0), std::string(""));
    CHECK_EQ(doc.cursorCol(), 0);

    std::string longWord(200, 'w');
    doc.load(longWord);
    Framebuffer fb;
    MarkdownRenderer renderer;
    auto res = renderer.render(fb, doc, Rect{16, 16, 760, 240}, 0, false);
    CHECK(res.totalContentHeight > 30);
    CHECK(!res.activeLineBand.empty());
}
