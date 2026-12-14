#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "gfx/framebuffer.h"

namespace eink::hal {

enum class EventType {
    None,
    RockerUp,
    RockerDown,
    RockerPush,
    MenuShort,
    MenuLong,
    Exit,
    KeyPress,
    Quit
};

enum class KeyCode {
    None,
    Character,
    Backspace,
    Delete,
    Enter,
    Tab,
    Escape,
    Left,
    Right,
    Up,
    Down,
    Home,
    End,
    PageUp,
    PageDown,
    Space
};

struct KeyModifiers {
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
};

struct InputEvent {
    EventType type = EventType::None;
    KeyCode key = KeyCode::None;
    KeyModifiers mods;
    std::string utf8;  // Valid when key == KeyCode::Character
};

struct DirEntry {
    std::string name;
    std::string fullPath;
    bool isDir = false;
    uint64_t size = 0;
    int64_t mtime = 0;
};

struct DateTime {
    int year = 1970;
    int month = 1;
    int day = 1;
    int hour = 0;
    int minute = 0;
    int second = 0;
};

class Display {
public:
    virtual ~Display() = default;
    virtual void present(const Framebuffer& fb, RefreshMode mode, const Rect& dirty) = 0;
};

class Storage {
public:
    virtual ~Storage() = default;
    virtual bool exists(const std::string& path) const = 0;
    virtual bool mkdirs(const std::string& path) = 0;
    virtual bool readFile(const std::string& path, std::string& out) const = 0;
    virtual bool writeFile(const std::string& path, std::string_view data) = 0;
    virtual bool removeFile(const std::string& path) = 0;
    virtual std::vector<DirEntry> listDir(const std::string& path) const = 0;
};

class Clock {
public:
    virtual ~Clock() = default;
    virtual uint64_t millis() const = 0;
    virtual bool isSynced() const = 0;
    virtual DateTime now() const = 0;
    virtual void setManualTime(const DateTime& dt) = 0;
};

class Power {
public:
    virtual ~Power() = default;
    virtual int batteryPercent() const = 0;
    virtual bool isCharging() const = 0;
    virtual void enterDeepSleep(uint32_t wakeAfterSeconds) = 0;
};

class Net {
public:
    virtual ~Net() = default;
    virtual bool isWifiActive() const = 0;
    virtual bool startWifiDrop(const std::string& ssid, const std::string& pass, std::string& outUrl) = 0;
    virtual void stopWifiDrop() = 0;
    virtual bool isBleKeyboardConnected() const = 0;
    virtual std::string bleKeyboardName() const = 0;
    virtual void startBleScan() = 0;
    virtual void stopBle() = 0;
};

struct Platform {
    Display* display = nullptr;
    Storage* storage = nullptr;
    Clock* clock = nullptr;
    Power* power = nullptr;
    Net* net = nullptr;
};

}  // namespace eink::hal
