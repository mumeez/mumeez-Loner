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
    const char* subtitle;
};

constexpr LauncherEntry kApps[] = {
    {AppId::Reader,   "Reader",     "EPUB & Books"},
    {AppId::Writer,   "Writer",     "Live Markdown"},
    {AppId::Notes,    "Notes",      "Docs & Sheets"},
    {AppId::Desk,     "El Faro",    "Desk Mode"},
    {AppId::WifiDrop, "Wi-Fi Drop", "Transfer Files"},
    {AppId::Stats,    "Stats",      "Reading Log"},
    {AppId::Settings, "Settings",   "BLE & Time"},
};
constexpr int kAppCount = static_cast<int>(sizeof(kApps) / sizeof(kApps[0]));

}  // namespace

bool LauncherApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    if (ev.type == hal::EventType::RockerUp) {
        selected_ = (selected_ + kAppCount - 1) % kAppCount;
        return true;
    }
    if (ev.type == hal::EventType::RockerDown) {
        selected_ = (selected_ + 1) % kAppCount;
        return true;
    }
    if (ev.type == hal::EventType::RockerPush) {
        ctx.navigate(kApps[selected_].id);
        return false;
    }
    if (ev.type == hal::EventType::Exit) {
        ctx.sleepNow();
        return false;
    }
    if (ev.type == hal::EventType::MenuShort) {
        ctx.navigate(AppId::Settings);
        return false;
    }
    return false;
}

void LauncherApp::render(const AppContext& ctx, Framebuffer& fb) {
    fb.clear(false);
    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& regF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);
    const Font& titleF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Display);

    // Top bar: pixelated "mumeez" wordmark + crisp sans-serif status
    art::drawMumeezWordmark(fb, 18, 12, 2);

    std::string status;
    if (ctx.platform.clock && ctx.platform.clock->isSynced()) {
        auto dt = ctx.platform.clock->now();
        char tb[16];
        std::snprintf(tb, sizeof(tb), "%02d:%02d", dt.hour, dt.minute);
        status += tb;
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

    // Full-height El Faro coastal vignette filling the middle dividing section (y=36..166)
    Rect coastRect{508, 41, 268, 120};
    art::drawElFaroCoast(fb, coastRect, 0);
    fb.drawRect(coastRect.x, coastRect.y, coastRect.w, coastRect.h, true);

    drawText(fb, titleF, 20, 46, "Loner");
    drawText(fb, regF, 22, 108, "Paper-first reader & live Markdown typewriter.");
    drawText(fb, regF, 22, 132, "Rocker: Choose  |  Push: Open  |  Exit: Sleep");

    // Clean, box-free bottom navigation strip with '|' separators & crisp underline
    fb.drawHLine(16, 166, kScreenWidth - 32, true);
    int curX = 24;
    int labelY = 186;
    int subY = 218;

    for (int i = 0; i < kAppCount; ++i) {
        bool sel = (i == selected_);
        const Font& f = sel ? boldF : regF;
        int w = measureText(f, kApps[i].name);
        drawText(fb, f, curX, labelY, kApps[i].name);
        if (sel) {
            fb.fillRect(curX, labelY + f.lineHeight + 2, w, 2, true);
        }
        curX += w;
        if (i + 1 < kAppCount) {
            curX += 14;
            fb.drawVLine(curX, labelY + 2, f.lineHeight - 4, true);
            curX += 15;
        }
    }

    // Active app subtitle cleanly underneath
    drawText(fb, regF, 24, subY, std::string(kApps[selected_].name) + " — " + kApps[selected_].subtitle);
}

}  // namespace eink
