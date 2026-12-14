#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace eink::md {

class MarkdownDocument {
public:
    MarkdownDocument();

    void load(std::string_view text);
    std::string serialize() const;

    void insertChar(std::string_view utf8);
    void backspace();
    void del();
    void enter();
    void tab(bool shift = false);
    bool toggleCheckbox();
    bool toggleCheckboxAtLine(int lineIdx);

    void moveLeft();
    void moveRight();
    void moveUp();
    void moveDown();
    void moveHome();
    void moveEnd();
    void movePageUp(int lines = 8);
    void movePageDown(int lines = 8);

    int cursorLine() const { return cursorLine_; }
    int cursorCol() const { return cursorCol_; }  // Byte offset within line
    int lineCount() const { return static_cast<int>(lines_.size()); }
    const std::string& lineText(int idx) const;
    bool isDirty() const { return dirty_; }
    void clearDirty() { dirty_ = false; }

private:
    void clampCursor();
    std::vector<std::string> lines_;
    int cursorLine_ = 0;
    int cursorCol_ = 0;
    bool dirty_ = false;
};

}  // namespace eink::md
