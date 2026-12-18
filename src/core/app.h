#pragma once

#include <string>

#include "gfx/framebuffer.h"
#include "hal/hal.h"

namespace eink {

class StateStore;

enum class AppId {
    Launcher,
    Reader,
    Writer,
    Notes,
    Desk,
    Stats,
    WifiDrop,
    Settings
};

struct AppContext {
    hal::Platform platform;
    StateStore* state = nullptr;
    void (*switchApp)(void* user, AppId target, const std::string& arg) = nullptr;
    void (*enterSleep)(void* user) = nullptr;
    void (*requestFullRefresh)(void* user) = nullptr;
    void* osUser = nullptr;

    void navigate(AppId target, const std::string& arg = "") const {
        if (switchApp) switchApp(osUser, target, arg);
    }
    void sleepNow() const {
        if (enterSleep) enterSleep(osUser);
    }
    void forceFullRefresh() const {
        if (requestFullRefresh) requestFullRefresh(osUser);
    }
};

class App {
public:
    virtual ~App() = default;
    virtual AppId id() const = 0;
    virtual const char* title() const = 0;
    virtual bool wantsTextInput() const { return false; }
    virtual void onEnter(const AppContext& ctx, const std::string& arg) { (void)ctx; (void)arg; }
    virtual bool canLeave(const AppContext&) { return true; }
    virtual void onSleep(const AppContext&) {}
    virtual void onWake(const AppContext&) {}
    virtual void onExit(const AppContext& ctx) { (void)ctx; }
    virtual bool onEvent(const AppContext& ctx, const hal::InputEvent& ev) = 0;
    virtual void render(const AppContext& ctx, Framebuffer& fb) = 0;
};

}  // namespace eink
