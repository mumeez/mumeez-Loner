#include "apps/stats/stats_app.h"

#include <map>
#include <string>

#include "core/state.h"
#include "gfx/font.h"

namespace eink {

bool StatsApp::onEvent(const AppContext& ctx, const hal::InputEvent& ev) {
    if (ev.type == hal::EventType::Exit || ev.type == hal::EventType::MenuShort) {
        ctx.navigate(AppId::Launcher);
        return false;
    }
    return false;
}

void StatsApp::render(const AppContext& ctx, Framebuffer& fb) {
    fb.clear(false);
    const Font& boldF = getFont(FontFamily::Sans, FontWeight::Bold, FontSize::Small);
    const Font& h2 = getFont(FontFamily::Serif, FontWeight::Bold, FontSize::H2);
    const Font& regF = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);

    drawText(fb, boldF, 16, 8, "READING LOG & STATS");
    drawText(fb, regF, kScreenWidth - 110, 8, "Exit: Home");
    fb.drawHLine(16, 28, kScreenWidth - 32, true);

    int totalPages = ctx.state ? ctx.state->totalPagesRead() : 0;
    bool synced = ctx.platform.clock && ctx.platform.clock->isSynced();
    int streak = 0;
    if (ctx.state && synced) {
        streak = ctx.state->currentStreakDays(StateStore::formatDateYmd(ctx.platform.clock->now()));
    }

    drawText(fb, h2, 24, 42, std::to_string(totalPages) + " pages");
    if (synced) {
        drawText(fb, regF, 24, 76, "Active days: " + std::to_string(streak));
    } else {
        drawText(fb, regF, 24, 76, "Time unsynced");
    }

    // 12-week x 7-day crisp 1-bit pixel heatmap
    int gx = 240, gy = 48, cell = 14, gap = 4;
    drawText(fb, boldF, gx, 30, "ACTIVITY (12 WEEKS)");
    int activeCount = ctx.state ? static_cast<int>(ctx.state->sessions().size()) : 0;
    for (int col = 0; col < 12; ++col) {
        for (int row = 0; row < 7; ++row) {
            int cx = gx + col * (cell + gap);
            int cy = gy + row * (cell + gap);
            fb.drawRect(cx, cy, cell, cell, true);
            int idx = col * 7 + row;
            if (idx >= 84 - activeCount) {
                fb.fillRect(cx + 3, cy + 3, cell - 6, cell - 6, true);
            }
        }
    }
}

}  // namespace eink
