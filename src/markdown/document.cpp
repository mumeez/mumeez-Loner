#include "markdown/document.h"
#include "markdown/parser.h"

#include <algorithm>

namespace eink::md {

namespace {

bool isUtf8Continuation(unsigned char c) {
    return (c & 0xC0) == 0x80;
}

std::string sanitizeUtf8(std::string_view in) {
    std::string out;
    out.reserve(in.size());
    size_t i = 0;
    while (i < in.size()) {
        unsigned char c = static_cast<unsigned char>(in[i]);
        if (c == '\r') {
            ++i;
            continue;
        }
        if (c < 0x80) {
            out.push_back(static_cast<char>(c));
            ++i;
        } else if ((c & 0xE0) == 0xC0 && i + 1 < in.size() &&
                   isUtf8Continuation(static_cast<unsigned char>(in[i + 1]))) {
            out.append(in.substr(i, 2));
            i += 2;
        } else if ((c & 0xF0) == 0xE0 && i + 2 < in.size() &&
                   isUtf8Continuation(static_cast<unsigned char>(in[i + 1])) &&
                   isUtf8Continuation(static_cast<unsigned char>(in[i + 2]))) {
            out.append(in.substr(i, 3));
            i += 3;
        } else if ((c & 0xF8) == 0xF0 && i + 3 < in.size() &&
                   isUtf8Continuation(static_cast<unsigned char>(in[i + 1])) &&
                   isUtf8Continuation(static_cast<unsigned char>(in[i + 2])) &&
                   isUtf8Continuation(static_cast<unsigned char>(in[i + 3]))) {
            out.append(in.substr(i, 4));
            i += 4;
        } else {
            out.push_back('?');
            ++i;
        }
    }
    return out;
}

int prevCharBoundary(const std::string& s, int col) {
    if (col <= 0) return 0;
    int i = std::min(col, static_cast<int>(s.size())) - 1;
    while (i > 0 && isUtf8Continuation(static_cast<unsigned char>(s[static_cast<size_t>(i)]))) {
        --i;
    }
    return i;
}

int nextCharBoundary(const std::string& s, int col) {
    int n = static_cast<int>(s.size());
    if (col >= n) return n;
    int i = col + 1;
    while (i < n && isUtf8Continuation(static_cast<unsigned char>(s[static_cast<size_t>(i)]))) {
        ++i;
    }
    return i;
}

}  // namespace

MarkdownDocument::MarkdownDocument() : lines_(1, "") {}

void MarkdownDocument::load(std::string_view text) {
    lines_.clear();
    std::string clean = sanitizeUtf8(text);
    size_t start = 0;
    while (start <= clean.size()) {
        size_t nl = clean.find('\n', start);
        if (nl == std::string::npos) {
            lines_.push_back(clean.substr(start));
            break;
        }
        lines_.push_back(clean.substr(start, nl - start));
        start = nl + 1;
    }
    if (lines_.empty()) lines_.push_back("");
    cursorLine_ = 0;
    cursorCol_ = 0;
    dirty_ = false;
}

std::string MarkdownDocument::serialize() const {
    std::string out;
    for (size_t i = 0; i < lines_.size(); ++i) {
        out += lines_[i];
        if (i + 1 < lines_.size()) out.push_back('\n');
    }
    return out;
}

const std::string& MarkdownDocument::lineText(int idx) const {
    static const std::string kEmpty;
    if (idx < 0 || idx >= static_cast<int>(lines_.size())) return kEmpty;
    return lines_[static_cast<size_t>(idx)];
}

void MarkdownDocument::clampCursor() {
    if (lines_.empty()) lines_.push_back("");
    cursorLine_ = std::clamp(cursorLine_, 0, static_cast<int>(lines_.size()) - 1);
    int len = static_cast<int>(lines_[static_cast<size_t>(cursorLine_)].size());
    cursorCol_ = std::clamp(cursorCol_, 0, len);
    while (cursorCol_ > 0 && cursorCol_ < len &&
           isUtf8Continuation(static_cast<unsigned char>(lines_[static_cast<size_t>(cursorLine_)][static_cast<size_t>(cursorCol_)]))) {
        --cursorCol_;
    }
}

void MarkdownDocument::insertChar(std::string_view utf8) {
    if (utf8.empty()) return;
    clampCursor();
    std::string clean = sanitizeUtf8(utf8);
    auto& line = lines_[static_cast<size_t>(cursorLine_)];
    line.insert(static_cast<size_t>(cursorCol_), clean);
    cursorCol_ += static_cast<int>(clean.size());
    dirty_ = true;
}

void MarkdownDocument::backspace() {
    clampCursor();
    if (cursorCol_ > 0) {
        auto& line = lines_[static_cast<size_t>(cursorLine_)];
        int prev = prevCharBoundary(line, cursorCol_);
        line.erase(static_cast<size_t>(prev), static_cast<size_t>(cursorCol_ - prev));
        cursorCol_ = prev;
        dirty_ = true;
    } else if (cursorLine_ > 0) {
        int prevLen = static_cast<int>(lines_[static_cast<size_t>(cursorLine_ - 1)].size());
        lines_[static_cast<size_t>(cursorLine_ - 1)] += lines_[static_cast<size_t>(cursorLine_)];
        lines_.erase(lines_.begin() + cursorLine_);
        --cursorLine_;
        cursorCol_ = prevLen;
        dirty_ = true;
    }
}

void MarkdownDocument::del() {
    clampCursor();
    auto& line = lines_[static_cast<size_t>(cursorLine_)];
    if (cursorCol_ < static_cast<int>(line.size())) {
        int next = nextCharBoundary(line, cursorCol_);
        line.erase(static_cast<size_t>(cursorCol_), static_cast<size_t>(next - cursorCol_));
        dirty_ = true;
    } else if (cursorLine_ + 1 < static_cast<int>(lines_.size())) {
        line += lines_[static_cast<size_t>(cursorLine_ + 1)];
        lines_.erase(lines_.begin() + cursorLine_ + 1);
        dirty_ = true;
    }
}

void MarkdownDocument::enter() {
    clampCursor();
    auto& line = lines_[static_cast<size_t>(cursorLine_)];
    auto parsed = parseMarkdownLine(line, -1);

    // If pressing Enter on an empty list/checkbox item, clear its prefix to exit the list
    bool isList = parsed.block == BlockType::Bullet ||
                  parsed.block == BlockType::Numbered ||
                  parsed.block == BlockType::CheckboxUnchecked ||
                  parsed.block == BlockType::CheckboxChecked;
    if (isList && static_cast<int>(line.size()) == parsed.prefixLen && cursorCol_ == parsed.prefixLen) {
        line.clear();
        cursorCol_ = 0;
        dirty_ = true;
        return;
    }

    std::string tail = line.substr(static_cast<size_t>(cursorCol_));
    line.erase(static_cast<size_t>(cursorCol_));

    std::string nextPrefix;
    if (isList && cursorCol_ >= parsed.prefixLen) {
        std::string indent(static_cast<size_t>(parsed.indentSpaces), ' ');
        if (parsed.block == BlockType::Bullet) {
            char marker = (parsed.indentSpaces < static_cast<int>(line.size()) && line[static_cast<size_t>(parsed.indentSpaces)] == '*') ? '*' : '-';
            nextPrefix = indent + marker + " ";
        } else if (parsed.block == BlockType::Numbered) {
            nextPrefix = indent + std::to_string(parsed.listNumber + 1) + ". ";
        } else {
            nextPrefix = indent + "- [ ] ";
        }
    }

    lines_.insert(lines_.begin() + cursorLine_ + 1, nextPrefix + tail);
    ++cursorLine_;
    cursorCol_ = static_cast<int>(nextPrefix.size());
    dirty_ = true;
}

void MarkdownDocument::tab(bool shift) {
    clampCursor();
    auto& line = lines_[static_cast<size_t>(cursorLine_)];
    if (!shift) {
        line.insert(0, "  ");
        cursorCol_ += 2;
        dirty_ = true;
    } else {
        int removed = 0;
        while (removed < 2 && !line.empty() && line[0] == ' ') {
            line.erase(0, 1);
            ++removed;
        }
        cursorCol_ = std::max(0, cursorCol_ - removed);
        if (removed > 0) dirty_ = true;
    }
}

bool MarkdownDocument::toggleCheckbox() {
    return toggleCheckboxAtLine(cursorLine_);
}

bool MarkdownDocument::toggleCheckboxAtLine(int lineIdx) {
    if (lineIdx < 0 || lineIdx >= static_cast<int>(lines_.size())) return false;
    auto& line = lines_[static_cast<size_t>(lineIdx)];
    auto parsed = parseMarkdownLine(line, -1);
    if (parsed.block != BlockType::CheckboxUnchecked && parsed.block != BlockType::CheckboxChecked) {
        return false;
    }
    int boxIdx = parsed.indentSpaces + 3;  // "- [" -> index of space/x
    if (boxIdx >= 0 && boxIdx < static_cast<int>(line.size())) {
        line[static_cast<size_t>(boxIdx)] =
            (parsed.block == BlockType::CheckboxUnchecked) ? 'x' : ' ';
        dirty_ = true;
        return true;
    }
    return false;
}

void MarkdownDocument::moveLeft() {
    clampCursor();
    if (cursorCol_ > 0) {
        cursorCol_ = prevCharBoundary(lines_[static_cast<size_t>(cursorLine_)], cursorCol_);
    } else if (cursorLine_ > 0) {
        --cursorLine_;
        cursorCol_ = static_cast<int>(lines_[static_cast<size_t>(cursorLine_)].size());
    }
}

void MarkdownDocument::moveRight() {
    clampCursor();
    const auto& line = lines_[static_cast<size_t>(cursorLine_)];
    if (cursorCol_ < static_cast<int>(line.size())) {
        cursorCol_ = nextCharBoundary(line, cursorCol_);
    } else if (cursorLine_ + 1 < static_cast<int>(lines_.size())) {
        ++cursorLine_;
        cursorCol_ = 0;
    }
}

void MarkdownDocument::moveUp() {
    if (cursorLine_ > 0) {
        --cursorLine_;
        clampCursor();
    }
}

void MarkdownDocument::moveDown() {
    if (cursorLine_ + 1 < static_cast<int>(lines_.size())) {
        ++cursorLine_;
        clampCursor();
    }
}

void MarkdownDocument::moveHome() {
    cursorCol_ = 0;
}

void MarkdownDocument::moveEnd() {
    clampCursor();
    cursorCol_ = static_cast<int>(lines_[static_cast<size_t>(cursorLine_)].size());
}

void MarkdownDocument::movePageUp(int lines) {
    cursorLine_ = std::max(0, cursorLine_ - lines);
    clampCursor();
}

void MarkdownDocument::movePageDown(int lines) {
    cursorLine_ = std::min(static_cast<int>(lines_.size()) - 1, cursorLine_ + lines);
    clampCursor();
}

}  // namespace eink::md
