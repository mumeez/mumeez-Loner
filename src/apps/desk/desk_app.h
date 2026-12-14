#pragma once

#include "core/app.h"

namespace eink {

class DeskApp : public App {
public:
    AppId id() const override { return AppId::Desk; }
    const char* title() const override { return "El Faro"; }

    bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) override;
    void render(const AppContext& ctx, Framebuffer& fb) override;

private:
    int widgetMode_ = 0;  // 0 = Clock + Quote, 1 = Clock + Reading Stats
    int wavePhase_ = 0;
};

}  // namespace eink
