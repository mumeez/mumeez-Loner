#pragma once

#include <string>

#include "core/app.h"
#include "markdown/document.h"
#include "markdown/renderer.h"

namespace eink {

class WriterApp : public App {
public:
    AppId id() const override { return AppId::Writer; }
    const char* title() const override { return "Writer"; }
    bool wantsTextInput() const override { return !drawerOpen_; }

    void onEnter(const AppContext& ctx, const std::string& arg) override;
    void onExit(const AppContext& ctx) override;
    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;

    const std::string& currentNotePath() const { return notePath_; }
    const md::MarkdownDocument& document() const { return doc_; }

private:
    void saveNote(const AppContext& ctx);
    void newNote(const AppContext& ctx);
    void renderDrawer(Framebuffer& fb);

    std::string notePath_;
    md::MarkdownDocument doc_;
    md::MarkdownRenderer renderer_;
    FontFamily font_ = FontFamily::Sans;
    int scrollY_ = 0;
    bool drawerOpen_ = false;
    int drawerSelected_ = 0;
};

}  // namespace eink
