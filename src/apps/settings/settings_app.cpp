#include "apps/settings/settings_app.h"

#include <cstdio>
#include <string>
#include <vector>

#include "core/state.h"
#include "gfx/font.h"

namespace eink {

void SettingsApp::onEnter(const AppContext& ctx, const std::string&) {
    selected_ = 0;
    editingTime_ = false;
    if (ctx.platform.clock) editDt_ = ctx.platform.clock->now();
}

bool SettingsApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    constexpr int kItems = 6;
    if (editingTime_) {
        if (ev.type == hal::EventType::RockerUp) {
            editDt_.minute = (editDt_.minute + 15) % 60;
            if (editDt_.minute == 0) editDt_.hour = (editDt_.hour + 1) % 24;
            return true;
        }
        if (ev.type == hal::EventType::RockerDown) {
            editDt_.hour = (editDt_.hour + 1) % 24;
            return true;
        }
        if (ev.type == hal::EventType::RockerPush) {
            if (ctx.platform.clock) ctx.platform.clock->setManualTime(editDt_);
            editingTime_ = false;
            return true;
        }
        if (ev.type == hal::EventType::Exit) {
            editingTime_ = false;
            return true;
        }
        return false;
    }

    if (ev.type == hal::EventType::RockerUp) {
        selected_ = (selected_ + kItems - 1) % kItems;
        return true;
    }
    if (ev.type == hal::EventType::RockerDown) {
        selected_ = (selected_ + 1) % kItems;
        return true;
    }
    if (ev.type == hal::EventType::RockerPush && ctx.state) {
        auto& cfg = ctx.state->mutableConfig();
        switch (selected_) {
            case 0:
                cfg.defaultTypo.font = nextReadingFont(cfg.defaultTypo.font);
                break;
            case 1:
                cfg.defaultTypo.size = nextReadingSize(cfg.defaultTypo.size);
                break;
            case 2:
                cfg.sleepMinutes = (cfg.sleepMinutes == 5) ? 10 : (cfg.sleepMinutes == 10 ? 30 : 5);
                break;
            case 3:
                cfg.readerFullRefreshEvery = (cfg.readerFullRefreshEvery == 4) ? 8 : (cfg.readerFullRefreshEvery == 8 ? 16 : 4);
                break;
            case 4:
                editingTime_ = true;
                return true;
            case 5:
                if (ctx.platform.net) {
                    if (ctx.platform.net->isBleKeyboardConnected()) ctx.platform.net->stopBle();
                    else ctx.platform.net->startBleScan();
                }
                return true;
        }
        if (ctx.platform.storage) ctx.state->saveConfig(*ctx.platform.storage);
        return true;
    }
    if (ev.type == hal::EventType::Exit || ev.type == hal::EventType::MenuShort) {
        if (ctx.state && ctx.platform.storage) ctx.state->saveConfig(*ctx.platform.storage);
        ctx.navigate(AppId::Launcher);
        return false;
    }
    return false;
}

void SettingsApp::render(const AppContext& ctx, Framebuffer& fb) {
    fb.clear(false);
    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& regF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    drawText(fb, boldF, 16, 8, "SETTINGS");
    drawText(fb, regF, kScreenWidth - 220, 8, "Push: Change · Exit: Save & Home");
    fb.drawHLine(16, 28, kScreenWidth - 32, true);

    GlobalConfig cfg = ctx.state ? ctx.state->config() : GlobalConfig{};
    std::string timeStr;
    if (editingTime_) {
        timeStr = "[EDIT " + StateStore::formatTime12h(editDt_) + "] Up:+15m Down:+1h";
    } else if (ctx.platform.clock && ctx.platform.clock->isSynced()) {
        auto dt = ctx.platform.clock->now();
        timeStr = StateStore::formatTime12h(dt) + " (Synced)";
    } else {
        timeStr = "Unsynced (Push to set)";
    }

    std::string ble = (ctx.platform.net && ctx.platform.net->isBleKeyboardConnected())
        ? ("Connected: " + ctx.platform.net->bleKeyboardName())
        : "Off (Push to pair BLE KB)";

    std::vector<std::string> rows = {
        std::string("Default Reading Font: ") + (cfg.defaultTypo.font == FontFamily::Serif ? "Serif (Georgia)" :
            cfg.defaultTypo.font == FontFamily::Atkinson ? "Atkinson Hyperlegible" : "Sans (Helvetica)"),
        std::string("Default Reading Size: ") + readingSizeName(cfg.defaultTypo.size),
        "Auto Sleep Timer: " + std::to_string(cfg.sleepMinutes) + " min",
        "Full Refresh Every: " + std::to_string(cfg.readerFullRefreshEvery) + " turns",
        std::string("Clock Time: ") + timeStr,
        std::string("BLE Keyboard: ") + ble
    };

    for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
        int y = 42 + i * 34;
        bool sel = (i == selected_);
        if (sel) fb.drawRect(18, y - 3, kScreenWidth - 36, 28, true);
        drawText(fb, sel ? boldF : regF, 28, y + 2, (sel ? "> " : "  ") + rows[static_cast<size_t>(i)]);
    }
}

}  // namespace eink
