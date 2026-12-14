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
                cfg.defaultTypo.font = (cfg.defaultTypo.font == FontFamily::Serif) ? FontFamily::Sans : FontFamily::Serif;
                break;
            case 1:
                if (cfg.defaultTypo.size == FontSize::Small) cfg.defaultTypo.size = FontSize::Medium;
                else if (cfg.defaultTypo.size == FontSize::Medium) cfg.defaultTypo.size = FontSize::Large;
                else cfg.defaultTypo.size = FontSize::Small;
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
    char timeBuf[32];
    if (editingTime_) {
        std::snprintf(timeBuf, sizeof(timeBuf), "[EDIT %02d:%02d] Up:+15m Down:+1h", editDt_.hour, editDt_.minute);
    } else if (ctx.platform.clock && ctx.platform.clock->isSynced()) {
        auto dt = ctx.platform.clock->now();
        std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d (Synced)", dt.hour, dt.minute);
    } else {
        std::snprintf(timeBuf, sizeof(timeBuf), "Unsynced (Push to set)");
    }

    std::string ble = (ctx.platform.net && ctx.platform.net->isBleKeyboardConnected())
        ? ("Connected: " + ctx.platform.net->bleKeyboardName())
        : "Off (Push to pair BLE KB)";

    std::vector<std::string> rows = {
        std::string("Default Reading Font: ") + (cfg.defaultTypo.font == FontFamily::Serif ? "Serif (Georgia)" : "Sans (Helvetica)"),
        std::string("Default Reading Size: ") + (cfg.defaultTypo.size == FontSize::Small ? "Small" : (cfg.defaultTypo.size == FontSize::Large ? "Large" : "Medium")),
        "Auto Sleep Timer: " + std::to_string(cfg.sleepMinutes) + " min",
        "Full Refresh Every: " + std::to_string(cfg.readerFullRefreshEvery) + " turns",
        std::string("Clock Time: ") + timeBuf,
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
