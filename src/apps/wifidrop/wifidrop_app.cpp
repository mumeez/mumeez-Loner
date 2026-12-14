#include "apps/wifidrop/wifidrop_app.h"

#include "core/state.h"
#include "gfx/font.h"

namespace eink {

void WifiDropApp::onEnter(const AppContext& ctx, const std::string&) {
    active_ = false;
    url_.clear();
    if (ctx.platform.net && ctx.state) {
        active_ = ctx.platform.net->startWifiDrop(
            ctx.state->config().wifiSsid, ctx.state->config().wifiPass, url_);
    }
}

void WifiDropApp::onExit(const AppContext& ctx) {
    if (ctx.platform.net && active_) {
        ctx.platform.net->stopWifiDrop();
    }
    active_ = false;
}

bool WifiDropApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    if (ev.type == hal::EventType::RockerPush && ctx.platform.net && ctx.state) {
        if (active_) {
            ctx.platform.net->stopWifiDrop();
            active_ = false;
        } else {
            active_ = ctx.platform.net->startWifiDrop(
                ctx.state->config().wifiSsid, ctx.state->config().wifiPass, url_);
        }
        return true;
    }
    if (ev.type == hal::EventType::Exit || ev.type == hal::EventType::MenuShort) {
        onExit(ctx);
        ctx.navigate(AppId::Launcher);
        return false;
    }
    return false;
}

void WifiDropApp::render(const AppContext&, Framebuffer& fb) {
    fb.clear(false);
    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& h2 = getFont(FontFamily::Serif, FontWeight::Bold, FontSize::H2);
    const Font& regF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    drawText(fb, boldF, 16, 8, "WI-FI DROP · LOCAL FILE PORTAL");
    drawText(fb, regF, kScreenWidth - 190, 8, "Push: Toggle · Exit: Stop");
    fb.drawHLine(16, 28, kScreenWidth - 32, true);

    if (active_) {
        drawText(fb, h2, 24, 52, url_.empty() ? "http://192.168.4.1" : url_);
        drawText(fb, regF, 24, 96, "Open this address in any browser to drop books (/books) or notes (/notes).");
        drawText(fb, regF, 24, 124, "Seeker manifest endpoint: GET /api/manifest");
        drawText(fb, regF, 24, 162, "Wi-Fi shuts off automatically when you press Exit.");
    } else {
        drawText(fb, h2, 24, 60, "Wi-Fi Drop is OFF");
        drawText(fb, regF, 24, 106, "Press Rocker Push to start local transfer portal.");
    }
}

}  // namespace eink
