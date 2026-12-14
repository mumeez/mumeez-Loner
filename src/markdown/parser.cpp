#include "markdown/parser.h"

#include <cctype>

namespace eink::md {

namespace {

void parseInlineSpans(
    std::string_view raw,
    int baseOffset,
    int cursorCol,
    std::vector<InlineSpan>& out) {
    int i = baseOffset;
    int n = static_cast<int>(raw.size());
    std::string plainBuf;
    int plainStart = i;

    auto flushPlain = [&](int endPos) {
        if (!plainBuf.empty()) {
            out.push_back(InlineSpan{SpanStyle::Plain, plainBuf, plainStart, endPos, false});
            plainBuf.clear();
        }
    };

    while (i < n) {
        // Inline code: `...`
        if (raw[static_cast<size_t>(i)] == '`') {
            size_t close = raw.find('`', static_cast<size_t>(i + 1));
            if (close != std::string_view::npos && close > static_cast<size_t>(i + 1)) {
                flushPlain(i);
                int rawEnd = static_cast<int>(close) + 1;
                bool active = (cursorCol >= i && cursorCol <= rawEnd);
                std::string text = active
                    ? std::string(raw.substr(static_cast<size_t>(i), static_cast<size_t>(rawEnd - i)))
                    : std::string(raw.substr(static_cast<size_t>(i + 1), close - static_cast<size_t>(i + 1)));
                out.push_back(InlineSpan{SpanStyle::Code, std::move(text), i, rawEnd, active});
                i = rawEnd;
                plainStart = i;
                continue;
            }
        }

        // Bold: **...**
        if (i + 1 < n && raw[static_cast<size_t>(i)] == '*' && raw[static_cast<size_t>(i + 1)] == '*') {
            size_t close = raw.find("**", static_cast<size_t>(i + 2));
            if (close != std::string_view::npos && close > static_cast<size_t>(i + 2)) {
                flushPlain(i);
                int rawEnd = static_cast<int>(close) + 2;
                bool active = (cursorCol >= i && cursorCol <= rawEnd);
                std::string text = active
                    ? std::string(raw.substr(static_cast<size_t>(i), static_cast<size_t>(rawEnd - i)))
                    : std::string(raw.substr(static_cast<size_t>(i + 2), close - static_cast<size_t>(i + 2)));
                out.push_back(InlineSpan{SpanStyle::Bold, std::move(text), i, rawEnd, active});
                i = rawEnd;
                plainStart = i;
                continue;
            }
        }

        // Italic: *...*
        if (raw[static_cast<size_t>(i)] == '*') {
            size_t close = raw.find('*', static_cast<size_t>(i + 1));
            if (close != std::string_view::npos && close > static_cast<size_t>(i + 1)) {
                flushPlain(i);
                int rawEnd = static_cast<int>(close) + 1;
                bool active = (cursorCol >= i && cursorCol <= rawEnd);
                std::string text = active
                    ? std::string(raw.substr(static_cast<size_t>(i), static_cast<size_t>(rawEnd - i)))
                    : std::string(raw.substr(static_cast<size_t>(i + 1), close - static_cast<size_t>(i + 1)));
                out.push_back(InlineSpan{SpanStyle::Italic, std::move(text), i, rawEnd, active});
                i = rawEnd;
                plainStart = i;
                continue;
            }
        }

        if (plainBuf.empty()) plainStart = i;
        plainBuf.push_back(raw[static_cast<size_t>(i)]);
        ++i;
    }
    flushPlain(n);
}

}  // namespace

ParsedLine parseMarkdownLine(std::string_view raw, int cursorCol) {
    ParsedLine out;
    int n = static_cast<int>(raw.size());
    int indent = 0;
    while (indent < n && raw[static_cast<size_t>(indent)] == ' ') ++indent;
    out.indentSpaces = indent;

    std::string_view rest = raw.substr(static_cast<size_t>(indent));

    // Headers (#, ##, ###)
    if (indent == 0 && rest.size() >= 2 && rest[0] == '#') {
        int hashes = 0;
        while (hashes < 3 && hashes < static_cast<int>(rest.size()) && rest[static_cast<size_t>(hashes)] == '#') {
            ++hashes;
        }
        if (hashes < static_cast<int>(rest.size()) && rest[static_cast<size_t>(hashes)] == ' ') {
            out.block = (hashes == 1) ? BlockType::H1 : (hashes == 2 ? BlockType::H2 : BlockType::H3);
            out.prefixLen = hashes + 1;
        }
    }

    // Checkboxes: - [ ]  or - [x]  / - [X]
    if (out.block == BlockType::Paragraph && rest.size() >= 6 &&
        (rest[0] == '-' || rest[0] == '*') && rest[1] == ' ' &&
        rest[2] == '[' && (rest[3] == ' ' || rest[3] == 'x' || rest[3] == 'X') &&
        rest[4] == ']' && rest[5] == ' ') {
        out.block = (rest[3] == ' ') ? BlockType::CheckboxUnchecked : BlockType::CheckboxChecked;
        out.prefixLen = indent + 6;
    }

    // Bullet list: -  or *
    if (out.block == BlockType::Paragraph && rest.size() >= 2 &&
        (rest[0] == '-' || rest[0] == '*') && rest[1] == ' ') {
        out.block = BlockType::Bullet;
        out.prefixLen = indent + 2;
    }

    // Numbered list: 1.
    if (out.block == BlockType::Paragraph && !rest.empty() && std::isdigit(static_cast<unsigned char>(rest[0]))) {
        int d = 0;
        int num = 0;
        while (d < static_cast<int>(rest.size()) && d < 4 && std::isdigit(static_cast<unsigned char>(rest[static_cast<size_t>(d)]))) {
            num = num * 10 + (rest[static_cast<size_t>(d)] - '0');
            ++d;
        }
        if (d > 0 && d + 1 < static_cast<int>(rest.size()) &&
            rest[static_cast<size_t>(d)] == '.' && rest[static_cast<size_t>(d + 1)] == ' ') {
            out.block = BlockType::Numbered;
            out.listNumber = num;
            out.prefixLen = indent + d + 2;
        }
    }

    // Reveal raw block prefix only if cursor is inside [0, prefixLen)
    if (out.prefixLen > 0 && cursorCol >= 0 && cursorCol < out.prefixLen) {
        out.showRawPrefix = true;
        out.spans.push_back(InlineSpan{
            SpanStyle::Plain,
            std::string(raw.substr(0, static_cast<size_t>(out.prefixLen))),
            0,
            out.prefixLen,
            true
        });
    }

    parseInlineSpans(raw, out.prefixLen, cursorCol, out.spans);

    for (const auto& sp : out.spans) {
        out.displayText += sp.text;
    }
    return out;
}

}  // namespace eink::md
