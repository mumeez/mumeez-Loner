#include "apps/launcher/launcher_app.h"

#include <cstdio>
#include <string>

#include "art/coast.h"
#include "core/state.h"
#include "gfx/font.h"

namespace eink {

namespace {

struct LauncherEntry {
    AppId id;
    const char* name;
};

constexpr LauncherEntry secondary[] = {
    {AppId::Reader, "Library"}, {AppId::Notes, "Notes"}, {AppId::Desk, "El Faro"},
    {AppId::Launcher, "Tools"}, {AppId::Settings, "Settings"}
};
constexpr LauncherEntry tools[] = {
    {AppId::Stats, "Stats"}, {AppId::WifiDrop, "Wi-Fi Drop"}
};

std::string shortTitle(const std::string& path) {
    auto name = path.substr(path.rfind('/') + 1);
    auto dot = name.rfind('.');
    if (dot != std::string::npos) name.resize(dot);
    return name;
}

}  // namespace

void LauncherApp::onEnter(const AppContext& ctx, const std::string&) {
    selected_ = 0;
    tools_ = false;
    auto exists = [&](const std::string& path) {
        return !path.empty() && ctx.platform.storage && ctx.platform.storage->exists(path);
    };
    hasBook_ = ctx.state && exists(ctx.state->lastBook());
    hasNote_ = ctx.state && exists(ctx.state->lastNote());
    cover_ = {};
    if (hasBook_) epub::CoverCache::loadCached(*ctx.platform.storage, ctx.state->lastBook(), cover_);
}

bool LauncherApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    const int first = hasBook_ ? 0 : 1;
    const int count = tools_ ? 2 : 7 - first;
    if (ev.type == hal::EventType::RockerUp || ev.type == hal::EventType::RockerDown) {
        selected_ = (selected_ + count + (ev.type == hal::EventType::RockerUp ? -1 : 1)) % count;
        return true;
    }
    if (ev.type == hal::EventType::RockerPush) {
        if (tools_) ctx.navigate(tools[selected_].id);
        else if (selected_ == 0) ctx.navigate(AppId::Reader, hasBook_ ? ctx.state->lastBook() : "");
        else if (selected_ == 1) ctx.navigate(AppId::Writer, hasNote_ ? ctx.state->lastNote() : "new");
        else {
            auto id = secondary[selected_ - 2 + first].id;
            if (id == AppId::Launcher) {
                tools_ = true;
                selected_ = 0;
                return true;
            }
            ctx.navigate(id);
        }
    } else if (ev.type == hal::EventType::Exit) {
        if (tools_) {
            tools_ = false;
            selected_ = 5 - first;
            return true;
        }
        ctx.sleepNow();
    } else if (ev.type == hal::EventType::MenuShort) {
        ctx.navigate(AppId::Settings);
    }
    return false;
}

void LauncherApp::render(const AppContext& ctx, Framebuffer& fb) {
    fb.clear(false);
    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& regF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    // Top bar: pixelated "mumeez" wordmark + crisp sans-serif status
    art::drawMumeezWordmark(fb, 18, 12, 2);

    std::string status;
    if (ctx.platform.clock && ctx.platform.clock->isSynced()) {
        auto dt = ctx.platform.clock->now();
        status += StateStore::formatTime12h(dt);
        status += "  ·  ";
    }
    if (ctx.platform.net && ctx.platform.net->isBleKeyboardConnected()) {
        status += "BLE  ·  ";
    }
    if (ctx.platform.power) {
        status += std::to_string(ctx.platform.power->batteryPercent()) + "%";
    }
    int sw = measureText(regF, status);
    drawText(fb, regF, kScreenWidth - sw - 18, 12, status);
    fb.drawHLine(16, 36, kScreenWidth - 32, true);

    Rect coastRect{508, 41, 268, 144};
    art::drawElFaroCoast(fb, coastRect, 0);
    fb.drawRect(coastRect.x, coastRect.y, coastRect.w, coastRect.h, true);

    art::drawLonerWordmark(fb, 22, 60, 7);
    if (!cover_.bits.empty()) {
        int x = 446 - cover_.width / 2;
        int y = 113 - cover_.height / 2;
        fb.blit1Bit(cover_.bits.data(), cover_.width, cover_.height, x, y);
        fb.drawRect(x, y, cover_.width, cover_.height, true);
    }
    const auto& action = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Large);
    auto choice = [&](int index, const std::string& label, int y) {
        bool active = !tools_ && selected_ == index;
        if (active) fb.fillRect(21, y + 5, 4, 16, true);
        drawText(fb, action, 34, y, label, cover_.bits.empty() ? 455 : 353);
    };
    choice(0, hasBook_ ? "Continue " + shortTitle(ctx.state->lastBook()) : "Open library", 110);
    choice(1, hasNote_ ? "Resume writing" : "New note", 143);

    fb.drawHLine(16, 190, kScreenWidth - 32, true);
    const auto* entries = tools_ ? tools : secondary;
    int first = !tools_ && !hasBook_ ? 1 : 0;
    int x = 24;
    for (int i = first; i < (tools_ ? 2 : 5); ++i) {
        bool active = selected_ == (tools_ ? i : i - first + 2);
        const auto& font = active ? boldF : regF;
        int width = drawText(fb, font, x, 200, entries[i].name);
        if (active) fb.fillRect(x, 225, width, 2, true);
        x += width + 32;
    }
    std::string hint = tools_ ? "Tools   /   Exit to return" : "Rocker to choose    ·    Push to open    ·    Exit to sleep";
    if (!tools_ && selected_ == 1 && hasNote_) hint = shortTitle(ctx.state->lastNote());
    drawText(fb, regF, 24, 239, hint, kScreenWidth - 48);
}

}  // namespace eink
