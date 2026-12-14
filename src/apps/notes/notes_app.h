#pragma once

#include <string>
#include <vector>

#include "core/app.h"
#include "markdown/document.h"
#include "markdown/renderer.h"

namespace eink {

class NotesApp : public App {
public:
    AppId id() const override { return AppId::Notes; }
    const char* title() const override { return "Notes"; }

    void onEnter(const AppContext& ctx, const std::string& arg) override;
    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;

    bool isViewing() const { return viewing_; }
    const std::string& currentDir() const { return currentDir_; }

private:
    void scanDir(const AppContext& ctx, const std::string& dir);
    void openFile(const AppContext& ctx, const std::string& path);

    bool viewing_ = false;
    bool pickForWriter_ = false;
    std::string rootDir_ = "/notes";
    std::string currentDir_ = "/notes";
    std::vector<hal::DirEntry> entries_;
    int selected_ = 0;

    std::string filePath_;
    md::MarkdownDocument doc_;
    md::MarkdownRenderer renderer_;
    int scrollY_ = 0;
    int firstCheckboxLine_ = -1;
};

}  // namespace eink
