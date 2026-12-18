#include "core/os.h"

#include "art/coast.h"
#include "gfx/font.h"

namespace eink {

MumeezOS::MumeezOS(hal::Platform platform, StateStore& state)
    : platform_(platform), state_(state) {
    ctx_.platform = platform_;
    ctx_.state = &state_;
    ctx_.switchApp = &MumeezOS::switchTrampoline;
    ctx_.enterSleep = &MumeezOS::sleepTrampoline;
    ctx_.requestFullRefresh = &MumeezOS::fullRefreshTrampoline;
    ctx_.osUser = this;
}

void MumeezOS::switchTrampoline(void* user, AppId target, const std::string& arg) {
    static_cast<MumeezOS*>(user)->switchTo(target, arg);
}

void MumeezOS::sleepTrampoline(void* user) {
    static_cast<MumeezOS*>(user)->enterSleep();
}

void MumeezOS::fullRefreshTrampoline(void* user) {
    static_cast<MumeezOS*>(user)->forceFullNext_ = true;
}

void MumeezOS::registerApp(std::unique_ptr<App> app) {
    if (!app) return;
    AppId id = app->id();
    apps_[id] = std::move(app);
}

void MumeezOS::start(AppId initialApp) {
    if (platform_.storage) state_.loadAll(*platform_.storage);
    refreshPolicy_.setThreshold(state_.config().readerFullRefreshEvery);
    if (platform_.clock) lastActivityMs_ = platform_.clock->millis();
    switchTo(initialApp);
}

bool MumeezOS::activeWantsTextInput() const {
    if (sleeping_) return false;
    auto it = apps_.find(activeId_);
    return it != apps_.end() && it->second->wantsTextInput();
}

void MumeezOS::switchTo(AppId target, const std::string& arg) {
    auto cur = apps_.find(activeId_);
    if (cur != apps_.end()) {
        if (!cur->second->canLeave(ctx_)) { renderNow(true); return; }
        cur->second->onExit(ctx_);
    }

    sleeping_ = false;
    activeId_ = target;
    auto next = apps_.find(activeId_);
    if (next != apps_.end()) {
        next->second->onEnter(ctx_, arg);
    }
    renderNow(true);
}

void MumeezOS::enterSleep() {
    if (sleeping_) return;
    auto cur = apps_.find(activeId_);
    if (cur != apps_.end()) {
        if (!cur->second->canLeave(ctx_)) {
            if (platform_.clock) lastActivityMs_ = platform_.clock->millis();
            renderNow(true);
            return;
        }
        cur->second->onSleep(ctx_);
    }
    sleeping_ = true;
    fb_.clear(false);
    art::drawElFaroCoast(fb_, Rect{0, 0, kScreenWidth, kScreenHeight - 24}, 0);
    fb_.drawHLine(0, kScreenHeight - 24, kScreenWidth, true);
    const Font& f = getFont(FontFamily::Sans, FontWeight::Regular, FontSize::Small);
    drawText(fb_, f, 14, kScreenHeight - 20, "El Faro · Press any button to wake");
    if (platform_.power) {
        std::string bat = std::to_string(platform_.power->batteryPercent()) + "%";
        int bw = measureText(f, bat);
        drawText(fb_, f, kScreenWidth - bw - 14, kScreenHeight - 20, bat);
    }
    if (platform_.display) {
        platform_.display->present(fb_, RefreshMode::Full, Rect{0, 0, kScreenWidth, kScreenHeight});
    }
    fb_.clearDirty();
    if (platform_.power) {
        platform_.power->enterDeepSleep(0);
    }
}

void MumeezOS::renderNow(bool forceFull) {
    auto it = apps_.find(activeId_);
    if (it == apps_.end()) return;
    fb_.clearDirty();
    it->second->render(ctx_, fb_);
    if (fb_.dirtyRect().empty() && !forceFull && !forceFullNext_) return;

    RefreshMode mode = refreshPolicy_.decide(forceFull || forceFullNext_);
    forceFullNext_ = false;
    if (platform_.display) {
        platform_.display->present(fb_, mode, fb_.dirtyRect().alignTo8Px());
    }
    fb_.clearDirty();
}

void MumeezOS::handleEvent(const hal::InputEvent& ev) {
    if (ev.type == hal::EventType::None || ev.type == hal::EventType::Quit) return;
    if (platform_.clock) lastActivityMs_ = platform_.clock->millis();

    if (sleeping_) {
        sleeping_ = false;
        auto cur = apps_.find(activeId_);
        if (cur != apps_.end()) cur->second->onWake(ctx_);
        renderNow(true);
        return;
    }

    // Universal conflict-free MenuLong shortcut: back to Launcher (or Sleep from Launcher)
    if (ev.type == hal::EventType::MenuLong) {
        if (activeId_ == AppId::Launcher) {
            enterSleep();
        } else {
            switchTo(AppId::Launcher);
        }
        return;
    }

    // Global Ctrl+R clean refresh shortcut
    if (ev.type == hal::EventType::KeyPress && ev.mods.ctrl &&
        ev.key == hal::KeyCode::Character && ev.utf8 == "r") {
        renderNow(true);
        return;
    }

    auto it = apps_.find(activeId_);
    if (it != apps_.end()) {
        bool dirty = it->second->onEvent(ctx_, ev);
        if (dirty && !sleeping_) {
            renderNow(false);
        }
    }
}

void MumeezOS::tick() {
    if (sleeping_ || !platform_.clock) return;
    int sleepMins = state_.config().sleepMinutes;
    if (sleepMins <= 0) return;
    uint64_t now = platform_.clock->millis();
    uint64_t limitMs = static_cast<uint64_t>(sleepMins) * 60ULL * 1000ULL;
    if (now >= lastActivityMs_ && (now - lastActivityMs_) >= limitMs) {
        enterSleep();
    }
}

}  // namespace eink
