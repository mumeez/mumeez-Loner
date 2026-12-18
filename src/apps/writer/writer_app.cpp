#include "apps/writer/writer_app.h"

#include <algorithm>

#include "core/state.h"
#include "gfx/font.h"

namespace eink {

void WriterApp::onEnter(const AppContext& ctx, const std::string& arg) {
    if (doc_.isDirty() && !saveNote(ctx)) return;
    drawerOpen_ = false;
    drawerSelected_ = 0;
    if (ctx.platform.storage) ctx.platform.storage->mkdirs("/notes");

    if (!arg.empty() && arg != "new" && ctx.platform.storage) {
        std::string text;
        if (ctx.platform.storage->readFile(arg, text)) {
            if (arg == notePath_ && text == doc_.serialize()) return;
            bool resume = ctx.state && ctx.state->lastNote() == arg;
            scrollY_ = 0;
            notePath_ = arg;
            if (ctx.state) ctx.state->remember(*ctx.platform.storage, arg, false);
            doc_.load(text);
            if (resume) {
                doc_.movePageDown(doc_.lineCount());
                doc_.moveEnd();
            }
        } else {
            newNote(ctx);
        }
    } else if (notePath_.empty() || arg == "new") {
        newNote(ctx);
    }
}

void WriterApp::onExit(const AppContext& ctx) {
    saveNote(ctx);
}

void WriterApp::newNote(const AppContext& ctx) {
    if (!saveNote(ctx)) return;
    if (ctx.platform.storage && ctx.platform.clock) {
        notePath_ = StateStore::nextNotePath(*ctx.platform.storage, *ctx.platform.clock);
    } else {
        notePath_ = "/notes/note-001.md";
    }
    doc_.load("");
    scrollY_ = 0;
}

bool WriterApp::saveNote(const AppContext& ctx) {
    if (!doc_.isDirty()) return true;
    saveFailed_ = !ctx.platform.storage || notePath_.empty() ||
                  !ctx.platform.storage->writeFile(notePath_, doc_.serialize());
    if (saveFailed_) {
        drawerOpen_ = false;
        return false;
    }
    confirmDiscard_ = false;
    doc_.clearDirty();
    if (ctx.state) ctx.state->remember(*ctx.platform.storage, notePath_, false);
    return true;
}

bool WriterApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    using E = hal::EventType;
    bool back = ev.type == E::Exit ||
                (ev.type == E::KeyPress && ev.key == hal::KeyCode::Escape);
    if (confirmDiscard_) {
        if (back) confirmDiscard_ = false;
        else if (ev.type == E::RockerPush) {
            confirmDiscard_ = false;
            saveNote(ctx);
        } else if (ev.type == E::MenuShort) {
            confirmDiscard_ = false;
            saveFailed_ = false;
            doc_.load("");
            notePath_.clear();
            ctx.navigate(AppId::Launcher);
            return false;
        }
        return true;
    }
    if (saveFailed_ && back) {
        drawerOpen_ = false;
        confirmDiscard_ = true;
        return true;
    }
    if (saveFailed_ && ev.type == E::RockerPush) {
        saveNote(ctx);
        return true;
    }
    constexpr int kDrawerItems = 6;
    if (drawerOpen_) {
        if (ev.type == hal::EventType::Exit || ev.type == hal::EventType::MenuShort) {
            drawerOpen_ = false;
            return true;
        }
        if (ev.type == hal::EventType::RockerUp) {
            drawerSelected_ = (drawerSelected_ + kDrawerItems - 1) % kDrawerItems;
            return true;
        }
        if (ev.type == hal::EventType::RockerDown) {
            drawerSelected_ = (drawerSelected_ + 1) % kDrawerItems;
            return true;
        }
        if (ev.type == hal::EventType::RockerPush) {
            switch (drawerSelected_) {
                case 0: newNote(ctx); drawerOpen_ = false; return true;
                case 1: saveNote(ctx); drawerOpen_ = false; ctx.navigate(AppId::Notes, "pick"); return false;
                case 2: saveNote(ctx); drawerOpen_ = false; return true;
                case 3: font_ = (font_ == FontFamily::Sans) ? FontFamily::Serif : FontFamily::Sans; return true;
                case 4: drawerOpen_ = false; ctx.forceFullRefresh(); return true;
                case 5: saveNote(ctx); drawerOpen_ = false; ctx.navigate(AppId::Launcher); return false;
            }
        }
        return false;
    }

    if (ev.type == hal::EventType::MenuShort) {
        drawerOpen_ = true;
        drawerSelected_ = 0;
        return true;
    }
    if (ev.type == hal::EventType::Exit) {
        saveNote(ctx);
        ctx.navigate(AppId::Launcher);
        return false;
    }
    if (ev.type == hal::EventType::RockerUp) {
        scrollY_ = std::max(0, scrollY_ - 48);
        return true;
    }
    if (ev.type == hal::EventType::RockerDown) {
        scrollY_ += 48;
        return true;
    }
    if (ev.type == hal::EventType::RockerPush) {
        bool bleReady = !ctx.platform.net || ctx.platform.net->isBleKeyboardConnected();
        if (!bleReady) {
            saveNote(ctx);
            ctx.navigate(AppId::Settings);
            return false;
        }
        saveNote(ctx);
        return true;
    }

    if (ev.type == hal::EventType::KeyPress) {
        if (ev.mods.ctrl) {
            if (ev.key == hal::KeyCode::Space) {
                doc_.toggleCheckbox();
                saveNote(ctx);
                return true;
            }
            if (ev.key == hal::KeyCode::Character) {
                if (ev.utf8 == "s") { saveNote(ctx); return true; }
                if (ev.utf8 == "n") { newNote(ctx); return true; }
                if (ev.utf8 == "o") { saveNote(ctx); ctx.navigate(AppId::Notes, "pick"); return false; }
            }
        }
        if (ev.mods.alt && ev.key == hal::KeyCode::Enter) {
            doc_.toggleCheckbox();
            saveNote(ctx);
            return true;
        }

        switch (ev.key) {
            case hal::KeyCode::Character: doc_.insertChar(ev.utf8); break;
            case hal::KeyCode::Backspace: doc_.backspace(); break;
            case hal::KeyCode::Delete: doc_.del(); break;
            case hal::KeyCode::Enter: doc_.enter(); saveNote(ctx); break;
            case hal::KeyCode::Tab: doc_.tab(ev.mods.shift); break;
            case hal::KeyCode::Left: doc_.moveLeft(); break;
            case hal::KeyCode::Right: doc_.moveRight(); break;
            case hal::KeyCode::Up: doc_.moveUp(); break;
            case hal::KeyCode::Down: doc_.moveDown(); break;
            case hal::KeyCode::Home: doc_.moveHome(); break;
            case hal::KeyCode::End: doc_.moveEnd(); break;
            case hal::KeyCode::PageUp: doc_.movePageUp(); break;
            case hal::KeyCode::PageDown: doc_.movePageDown(); break;
            case hal::KeyCode::Escape:
                saveNote(ctx);
                ctx.navigate(AppId::Launcher);
                return false;
            default:
                return false;
        }
        saveNote(ctx);
        return true;
    }
    return false;
}

void WriterApp::render(const AppContext& ctx, Framebuffer& fb) {
    fb.clear(false);
    const Font& barF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);
    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);

    // Top thin status bar
    std::string title = notePath_.empty() ? "Untitled.md" : notePath_;
    if (doc_.isDirty()) title += " *";

    bool bleConnected = !ctx.platform.net || ctx.platform.net->isBleKeyboardConnected();
    std::string right = bleConnected ? "BLE OK · Ctrl+Space: [x] · Menu: F1" : "No BLE KB · Push to Pair";
    if (saveFailed_) right = confirmDiscard_ ? "Unsaved" : "Unsaved · Push to retry · Exit for options";
    int rw = measureText(barF, right);
    drawText(fb, boldF, 16, 6, "WRITER  " + title, kScreenWidth - rw - 48);
    drawText(fb, barF, kScreenWidth - rw - 16, 6, right);
    fb.drawHLine(16, 26, kScreenWidth - 32, true);

    Rect viewport{24, 34, kScreenWidth - 48, kScreenHeight - 44};
    auto res = renderer_.render(fb, doc_, viewport, scrollY_, !bleConnected, font_, FontSize::Medium);

    // Keep active cursor inside viewport on next render
    if (res.cursorScreenY > viewport.y + viewport.h - 28) {
        scrollY_ += (res.cursorScreenY - (viewport.y + viewport.h - 28));
        renderer_.render(fb, doc_, viewport, scrollY_, !bleConnected, font_, FontSize::Medium);
    } else if (res.cursorScreenY < viewport.y && scrollY_ > 0) {
        scrollY_ = std::max(0, scrollY_ - (viewport.y - res.cursorScreenY));
        renderer_.render(fb, doc_, viewport, scrollY_, !bleConnected, font_, FontSize::Medium);
    }

    if (drawerOpen_) renderDrawer(fb);
    if (confirmDiscard_) {
        int y = kScreenHeight - 68;
        fb.fillRect(0, y, kScreenWidth, 68, false);
        fb.drawHLine(16, y, kScreenWidth - 32, true);
        drawText(fb, boldF, 20, y + 6, "Discard unsaved changes and leave Writer?");
        drawText(fb, barF, 20, y + 37, "Exit to keep editing    ·    Push to retry    ·    Menu to discard and leave");
    }
}

void WriterApp::renderDrawer(Framebuffer& fb) {
    // Sleek, box-free bottom ribbon with '|' separators and crisp underline
    int barH = 42;
    int barY = kScreenHeight - barH;
    fb.fillRect(0, barY, kScreenWidth, barH, false);
    fb.drawHLine(16, barY, kScreenWidth - 32, true);

    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& regF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    const std::string items[6] = {
        "New Note",
        "Open Note",
        "Save",
        std::string("Font:") + (font_ == FontFamily::Sans ? "Sans" : "Serif"),
        "Refresh",
        "Home"
    };
    int curX = 24;
    int rowY = barY + 12;
    for (int i = 0; i < 6; ++i) {
        bool sel = (i == drawerSelected_);
        const Font& f = sel ? boldF : regF;
        int w = measureText(f, items[i]);
        drawText(fb, f, curX, rowY, items[i]);
        if (sel) fb.fillRect(curX, rowY + f.lineHeight + 1, w, 2, true);
        curX += w;
        if (i + 1 < 6) {
            curX += 14;
            fb.drawVLine(curX, rowY + 2, f.lineHeight - 4, true);
            curX += 15;
        }
    }
}

}  // namespace eink
