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
    const Font& titleF = getFont(FontFamily::Serif, FontWeight::Bold, FontSize::Medium);

    // Top bar: pixel wordmark + time/battery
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

    // Subtle El Faro coastal vignette on the right
    Rect coastRect{590, 46, 186, 94};
    art::drawElFaroCoast(fb, coastRect, 0);
    fb.drawRect(coastRect.x, coastRect.y, coastRect.w, coastRect.h, true);

    drawText(fb, titleF, 20, 48, "Mumeez E-Ink");
    drawText(fb, regF, 20, 74, "Paper-first reader & live Markdown typewriter.");
    drawText(fb, regF, 20, 98, "Rocker: Choose  ·  Push: Open  ·  Exit: Sleep");

    // Bottom horizontal app dock (7 crisp cards across 792px)
    constexpr int kCardW = 102;
    constexpr int kCardH = 88;
    constexpr int kGap = 8;
    int startX = 16;
    int startY = 156;

    for (int i = 0; i < kAppCount; ++i) {
        int x = startX + i * (kCardW + kGap);
        bool sel = (i == selected_);
        if (sel) {
            fb.drawRect(x - 2, startY - 2, kCardW + 4, kCardH + 4, true);
            fb.drawRect(x - 1, startY - 1, kCardW + 2, kCardH + 2, true);
            fb.fillRect(x, startY, kCardW, 24, true);
            // Crisp inverted pill header using border accent (stays paper-light overall)
            fb.fillRect(x + 2, startY + 2, kCardW - 4, 20, false);
        }
        fb.drawRect(x, startY, kCardW, kCardH, true);
        drawText(fb, sel ? boldF : regF, x + 8, startY + 12, kApps[i].name, kCardW - 14);
        fb.drawHLine(x + 8, startY + 34, kCardW - 16, true);
        drawText(fb, regF, x + 8, startY + 46, kApps[i].subtitle, kCardW - 14);
    }
}

}  // namespace eink
