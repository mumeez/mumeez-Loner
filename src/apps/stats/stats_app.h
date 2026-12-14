#pragma once

#include "core/app.h"

namespace eink {

class StatsApp : public App {
public:
    AppId id() const override { return AppId::Stats; }
    const char* title() const override { return "Stats"; }

    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;
};

}  // namespace eink
