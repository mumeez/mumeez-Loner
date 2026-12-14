#pragma once

#include "core/app.h"

namespace eink {

class SettingsApp : public App {
public:
    AppId id() const override { return AppId::Settings; }
    const char* title() const override { return "Settings"; }

    void onEnter(const AppContext& ctx, const std::string& arg) override;
    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;

private:
    int selected_ = 0;
    bool editingTime_ = false;
    hal::DateTime editDt_{2026, 12, 13, 12, 0, 0};
};

}  // namespace eink
