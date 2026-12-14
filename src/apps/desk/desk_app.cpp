#include "apps/desk/desk_app.h"

#include <cstdio>
#include <string>

#include "art/coast.h"
#include "core/state.h"
#include "gfx/font.h"

namespace eink {

bool DeskApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    if (ev.type == hal::EventType::RockerUp || ev.type == hal::EventType::RockerDown) {
        widgetMode_ = (widgetMode_ + 1) % 2;
        return true;
    }
    if (ev.type == hal::EventType::RockerPush) {
        ++wavePhase_;
        ctx.forceFullRefresh();
        return true;
    }
    if (ev.type == hal::EventType::Exit || ev.type == hal::EventType::MenuShort) {
        ctx.navigate(AppId::Launcher);
        return false;
    }
    return false;
}

void DeskApp::render(const AppContext& ctx, Framebuffer& fb) {
    fb.clear(false);
    // Left panoramic El Faro scene
    Rect artRect{10, 10, 500, 252};
    art::drawElFaroCoast(fb, artRect, wavePhase_);
    fb.drawRect(artRect.x, artRect.y, artRect.w, artRect.h, true);

    // Right typographic companion panel
    int px = 526;
    int pw = kScreenWidth - px - 14;
    const Font& h1 = getFont(FontFamily::Serif, FontWeight::Bold, FontSize::H1);
    const Font& med = getFont(FontFamily::Serif, FontWeight::Regular, FontSize::Medium);
    const Font& sm = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);
    const Font& boldSm = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);

    art::drawMumeezWordmark(fb, px, 14, 2);
    fb.drawHLine(px, 34, pw, true);

    if (ctx.platform.clock && ctx.platform.clock->isSynced()) {
        auto dt = ctx.platform.clock->now();
        char timeBuf[16];
        std::snprintf(timeBuf, sizeof(timeBuf), "%02d:%02d", dt.hour, dt.minute);
        drawText(fb, h1, px, 48, timeBuf);
        drawText(fb, sm, px, 84, StateStore::formatDateYmd(dt) + " · Mazatlán");
    } else {
        drawText(fb, med, px, 54, "Time unsynced");
        drawText(fb, sm, px, 84, "Set time in Settings or Wi-Fi");
    }

    fb.drawHLine(px, 112, pw, true);
    if (widgetMode_ == 0) {
        drawText(fb, boldSm, px, 122, "EL FARO");
        drawText(fb, med, px, 144, "Warm and still.", pw);
        drawText(fb, sm, px, 174, "Plain text, paper light.", pw);
    } else {
        drawText(fb, boldSm, px, 122, "READING");
        int pages = ctx.state ? ctx.state->totalPagesRead() : 0;
        drawText(fb, med, px, 144, std::to_string(pages) + " pages read", pw);
    }

    int bat = ctx.platform.power ? ctx.platform.power->batteryPercent() : 100;
    drawText(fb, sm, px, kScreenHeight - 28, "Battery " + std::to_string(bat) + "% · Exit: Home", pw);
}

}  // namespace eink
