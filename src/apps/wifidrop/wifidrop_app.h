#pragma once

#include <string>

#include "core/app.h"

namespace eink {

class WifiDropApp : public App {
public:
    AppId id() const override { return AppId::WifiDrop; }
    const char* title() const override { return "Wi-Fi Drop"; }

    void onEnter(const AppContext& ctx, const std::string& arg) override;
    void onExit(const AppContext& ctx) override;
    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;

private:
    bool active_ = false;
    std::string url_;
};

}  // namespace eink
