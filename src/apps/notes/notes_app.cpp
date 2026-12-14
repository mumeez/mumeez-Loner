#include "apps/notes/notes_app.h"

#include <algorithm>

#include "gfx/font.h"

namespace eink {

namespace {

std::string parentInRoot(const std::string& dir, const std::string& root) {
    if (dir == root || dir.size() <= root.size()) return "";
    std::string d = dir;
    while (d.size() > 1 && d.back() == '/') d.pop_back();
    size_t slash = d.rfind('/');
    if (slash == std::string::npos || slash < root.size()) return root;
    return d.substr(0, slash);
}

}  // namespace

void NotesApp::onEnter(const AppContext& ctx, const std::string& arg) {
    viewing_ = false;
    pickForWriter_ = (arg == "pick");
    rootDir_ = (arg == "/cheatsheets") ? "/cheatsheets" : "/notes";
    if (ctx.platform.storage) {
        ctx.platform.storage->mkdirs("/notes");
        ctx.platform.storage->mkdirs("/cheatsheets");
    }
    scanDir(ctx, rootDir_);
}

void NotesApp::scanDir(const AppContext& ctx, const std::string& dir) {
    currentDir_ = dir;
    entries_.clear();
    selected_ = 0;
    if (!ctx.platform.storage) return;
    entries_ = ctx.platform.storage->listDir(dir);
    std::sort(entries_.begin(), entries_.end(), [](const hal::DirEntry& a, const hal::DirEntry& b) {
        if (a.isDir != b.isDir) return a.isDir > b.isDir;
        return a.name < b.name;
    });
}

void NotesApp::openFile(const AppContext& ctx, const std::string& path) {
    if (!ctx.platform.storage) return;
    std::string text;
    if (!ctx.platform.storage->readFile(path, text)) return;
    filePath_ = path;
    doc_.load(text);
    scrollY_ = 0;
    firstCheckboxLine_ = -1;
    viewing_ = true;
}

bool NotesApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    if (!viewing_) {
        if (ev.type == hal::EventType::RockerUp && !entries_.empty()) {
            selected_ = (selected_ + static_cast<int>(entries_.size()) - 1) % static_cast<int>(entries_.size());
            return true;
        }
        if (ev.type == hal::EventType::RockerDown && !entries_.empty()) {
            selected_ = (selected_ + 1) % static_cast<int>(entries_.size());
            return true;
        }
        if (ev.type == hal::EventType::RockerPush && !entries_.empty()) {
            const auto& e = entries_[static_cast<size_t>(selected_)];
            if (e.isDir) {
                scanDir(ctx, e.fullPath);
            } else if (pickForWriter_) {
                ctx.navigate(AppId::Writer, e.fullPath);
                return false;
            } else {
                openFile(ctx, e.fullPath);
            }
            return true;
        }
        if (ev.type == hal::EventType::MenuShort) {
            // Quick switch between /notes and /cheatsheets
            rootDir_ = (rootDir_ == "/notes") ? "/cheatsheets" : "/notes";
            scanDir(ctx, rootDir_);
            return true;
        }
        if (ev.type == hal::EventType::Exit) {
            std::string parent = parentInRoot(currentDir_, rootDir_);
            if (!parent.empty()) {
                scanDir(ctx, parent);
                return true;
            }
            ctx.navigate(pickForWriter_ ? AppId::Writer : AppId::Launcher);
            return false;
        }
        return false;
    }

    // Viewing note/cheatsheet
    if (ev.type == hal::EventType::RockerUp) {
        scrollY_ = std::max(0, scrollY_ - 160);
        return true;
    }
    if (ev.type == hal::EventType::RockerDown) {
        scrollY_ += 160;
        return true;
    }
    if (ev.type == hal::EventType::RockerPush) {
        // Toggle visible checkbox in place and persist
        if (firstCheckboxLine_ >= 0 && doc_.toggleCheckboxAtLine(firstCheckboxLine_)) {
            if (ctx.platform.storage) {
                ctx.platform.storage->writeFile(filePath_, doc_.serialize());
            }
            return true;
        }
        return false;
    }
    if (ev.type == hal::EventType::MenuShort) {
        // Open current note in Writer for editing
        ctx.navigate(AppId::Writer, filePath_);
        return false;
    }
    if (ev.type == hal::EventType::Exit) {
        viewing_ = false;
        scanDir(ctx, currentDir_);
        return true;
    }
    return false;
}

void NotesApp::render(const AppContext&, Framebuffer& fb) {
    fb.clear(false);
    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& regF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    if (!viewing_) {
        drawText(fb, boldF, 16, 8, (pickForWriter_ ? "OPEN NOTE  " : "NOTES  ") + currentDir_ + "/");
        std::string hint = pickForWriter_
            ? "Push: Open in Writer · Exit: Back to Writer"
            : ("Menu: Switch " + std::string(rootDir_ == "/notes" ? "Cheatsheets" : "Notes") + " · Exit: Back");
        int hw = measureText(regF, hint);
        drawText(fb, regF, kScreenWidth - hw - 16, 8, hint);
        fb.drawHLine(16, 28, kScreenWidth - 32, true);

        if (entries_.empty()) {
            drawText(fb, regF, 24, 60, "Empty folder. Create a note in Writer or drop .md files via Wi-Fi Drop.");
            return;
        }
        int visible = 8;
        int first = std::max(0, selected_ - visible + 1);
        for (int i = 0; i < visible && (first + i) < static_cast<int>(entries_.size()); ++i) {
            int idx = first + i;
            const auto& e = entries_[static_cast<size_t>(idx)];
            int y = 38 + i * 27;
            bool sel = (idx == selected_);
            if (sel) fb.drawRect(16, y - 2, kScreenWidth - 32, 24, true);
            std::string label = (sel ? "> " : "  ") + std::string(e.isDir ? "[DIR] " : "") + e.name;
            drawText(fb, sel ? boldF : regF, 24, y + 1, label, kScreenWidth - 64);
        }
        return;
    }

    drawText(fb, boldF, 16, 6, filePath_, 480);
    std::string hint = firstCheckboxLine_ >= 0 ? "Push: Toggle [x] · Menu: Edit · Exit: Back"
                                               : "Rocker: Scroll · Menu: Edit · Exit: Back";
    int hw = measureText(regF, hint);
    drawText(fb, regF, kScreenWidth - hw - 16, 6, hint);
    fb.drawHLine(16, 26, kScreenWidth - 32, true);

    Rect vp{24, 34, kScreenWidth - 48, kScreenHeight - 42};
    auto res = renderer_.render(fb, doc_, vp, scrollY_, true, FontFamily::Sans, FontSize::Medium);
    firstCheckboxLine_ = res.firstCheckboxLine;
}

}  // namespace eink
