#pragma once

#include <map>
#include <memory>
#include <string>

#include "core/app.h"
#include "core/state.h"

namespace eink {

class MumeezOS {
public:
    MumeezOS(hal::Platform platform, StateStore& state);

    void registerApp(std::unique_ptr<App> app);
    void start(AppId initialApp = AppId::Launcher);
    void handleEvent(const hal::InputEvent& ev);
    void tick();

    AppId activeAppId() const { return activeId_; }
    bool isSleeping() const { return sleeping_; }
    bool activeWantsTextInput() const;
    const Framebuffer& framebuffer() const { return fb_; }

    void switchTo(AppId target, const std::string& arg = "");
    void enterSleep();
    void renderNow(bool forceFull = false);

private:
    static void switchTrampoline(void* user, AppId target, const std::string& arg);
    static void sleepTrampoline(void* user);
    static void fullRefreshTrampoline(void* user);

    hal::Platform platform_;
    StateStore& state_;
    AppContext ctx_{};
    std::map<AppId, std::unique_ptr<App>> apps_;
    AppId activeId_ = AppId::Launcher;
    Framebuffer fb_;
    RefreshPolicy refreshPolicy_{8};
    uint64_t lastActivityMs_ = 0;
    bool sleeping_ = false;
    bool forceFullNext_ = false;
};

}  // namespace eink
