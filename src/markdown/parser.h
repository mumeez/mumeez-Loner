#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace eink::md {

enum class BlockType {
    Paragraph,
    H1,
    H2,
    H3,
    Bullet,
    Numbered,
    CheckboxUnchecked,
    CheckboxChecked
};

enum class SpanStyle {
    Plain,
    Bold,
    Italic,
    Code
};

struct InlineSpan {
    SpanStyle style = SpanStyle::Plain;
    std::string text;
    int rawStart = 0;  // Byte offset in original raw line
    int rawEnd = 0;
    bool showDelimiters = false;
};

struct ParsedLine {
    BlockType block = BlockType::Paragraph;
    int indentSpaces = 0;
    int prefixLen = 0;         // Raw prefix byte length (including leading indent)
    bool showRawPrefix = false;
    int listNumber = 0;
    std::string displayText;   // Concatenated visible text after prefix handling
    std::vector<InlineSpan> spans;
};

// Parses one raw Markdown line. Pass cursorCol >= 0 when this is the active editing line,
// or -1 for read-only / inactive lines (all supported syntax hidden).
ParsedLine parseMarkdownLine(std::string_view raw, int cursorCol = -1);

}  // namespace eink::md
