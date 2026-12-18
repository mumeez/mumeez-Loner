#pragma once

#include "core/app.h"
#include "epub/cover_cache.h"

namespace eink {

class LauncherApp : public App {
public:
    AppId id() const override { return AppId::Launcher; }
    const char* title() const override { return "Launcher"; }

    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;

private:
    int selected_ = 0;
    bool tools_ = false;
    epub::CachedCover cover_;
    bool hasBook_ = false;
    bool hasNote_ = false;
    void onEnter(const AppContext& ctx, const std::string&) override;
};

}  // namespace eink
