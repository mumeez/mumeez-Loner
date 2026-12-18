#include "hal/sim/sim_hal.h"

#include <SDL.h>
#ifdef __APPLE__
#include <CoreGraphics/CoreGraphics.h>
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace eink::sim {

namespace {
constexpr uint32_t kPaperColor = 0xFFF4F2ECu;  // Matte warm e-ink white
constexpr uint32_t kInkColor = 0xFF1A1A1Au;    // Crisp dark e-ink black
constexpr float kCrowPanelPitchMm = 0.1755f;   // CrowPanel 5.79" (792x272) active pixel pitch
constexpr float kCrowPanelWidthIn = (kScreenWidth * kCrowPanelPitchMm) / 25.4f;
constexpr float kCrowPanelHeightIn = (kScreenHeight * kCrowPanelPitchMm) / 25.4f;
}  // namespace

SimDisplay::SimDisplay(bool headless, int scale)
    : headless_(headless),
      scale_(scale),
      argb_(static_cast<size_t>(kScreenWidth * kScreenHeight), kPaperColor) {}

SimDisplay::~SimDisplay() {
    if (texture_) SDL_DestroyTexture(texture_);
    if (renderer_) SDL_DestroyRenderer(renderer_);
    if (window_) SDL_DestroyWindow(window_);
    if (!headless_) SDL_Quit();
}

bool SimDisplay::init() {
    if (headless_) return true;
    if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0) {
        return false;
    }

    int winW = kScreenWidth * (scale_ > 0 ? scale_ : 1);
    int winH = kScreenHeight * (scale_ > 0 ? scale_ : 1);
    std::string title = "Loner OS Simulator (792x272)";

    if (scale_ <= 0) {
        constexpr float kCrowPanelWidthMm = kScreenWidth * kCrowPanelPitchMm;   // 139.00 mm (5.47")
        constexpr float kCrowPanelHeightMm = kScreenHeight * kCrowPanelPitchMm; // 47.74 mm (1.88")
        bool sized = false;
#ifdef __APPLE__
        CGDirectDisplayID mainDisp = CGMainDisplayID();
        CGSize mm = CGDisplayScreenSize(mainDisp);
        size_t logicalW = CGDisplayPixelsWide(mainDisp);
        size_t logicalH = CGDisplayPixelsHigh(mainDisp);
        if (mm.width > 50.0 && mm.height > 50.0 && logicalW > 0 && logicalH > 0) {
            double ptPerMmX = static_cast<double>(logicalW) / mm.width;
            double ptPerMmY = static_cast<double>(logicalH) / mm.height;
            winW = std::max(1, static_cast<int>(std::lround(kCrowPanelWidthMm * ptPerMmX)));
            winH = std::max(1, static_cast<int>(std::lround(kCrowPanelHeightMm * ptPerMmY)));
            sized = true;
            std::cout << "CrowPanel 5.79\" 1:1 mode: " << winW << "x" << winH
                      << " pt (screen " << logicalW << "x" << logicalH << " pt, "
                      << mm.width << "x" << mm.height << " mm)\n";
        }
#endif
        if (!sized) {
            float ddpi = 0.0f, hdpi = 0.0f, vdpi = 0.0f;
            if (SDL_GetDisplayDPI(0, &ddpi, &hdpi, &vdpi) == 0 && hdpi > 30.0f && vdpi > 30.0f) {
                winW = std::max(1, static_cast<int>(std::lround(kCrowPanelWidthIn * hdpi)));
                winH = std::max(1, static_cast<int>(std::lround(kCrowPanelHeightIn * vdpi)));
                sized = true;
            }
        }
        if (sized) {
            title = "Loner OS — Actual Size (CrowPanel 5.79\": 5.47\" x 1.88\")";
        }
        SDL_SetHint(SDL_HINT_RENDER_SCALE_QUALITY, "1");
    }

    window_ = SDL_CreateWindow(
        title.c_str(),
        SDL_WINDOWPOS_CENTERED,
        SDL_WINDOWPOS_CENTERED,
        winW,
        winH,
        SDL_WINDOW_SHOWN | SDL_WINDOW_ALLOW_HIGHDPI);
    if (!window_) return false;
    renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_ACCELERATED | SDL_RENDERER_PRESENTVSYNC);
    if (!renderer_) {
        renderer_ = SDL_CreateRenderer(window_, -1, SDL_RENDERER_SOFTWARE);
    }
    if (!renderer_) return false;
    texture_ = SDL_CreateTexture(
        renderer_, SDL_PIXELFORMAT_ARGB8888, SDL_TEXTUREACCESS_STREAMING, kScreenWidth, kScreenHeight);
    SDL_StartTextInput();
    return texture_ != nullptr;
}

void SimDisplay::setTextInputMode(bool enabled) {
    textInputMode_ = enabled;
}

void SimDisplay::present(const Framebuffer& fb, RefreshMode mode, const Rect&) {
    for (int y = 0; y < kScreenHeight; ++y) {
        for (int x = 0; x < kScreenWidth; ++x) {
            argb_[static_cast<size_t>(y * kScreenWidth + x)] = fb.getPixel(x, y) ? kInkColor : kPaperColor;
        }
    }
    if (headless_ || !renderer_ || !texture_) return;

    if (mode == RefreshMode::Full) {
        // Subtle 45ms e-ink full-refresh flash feel in simulator
        SDL_SetRenderDrawColor(renderer_, 0x26, 0x26, 0x26, 0xFF);
        SDL_RenderClear(renderer_);
        SDL_RenderPresent(renderer_);
        SDL_Delay(45);
    }
    SDL_UpdateTexture(texture_, nullptr, argb_.data(), kScreenWidth * static_cast<int>(sizeof(uint32_t)));
    SDL_RenderClear(renderer_);
    SDL_RenderCopy(renderer_, texture_, nullptr, nullptr);
    SDL_RenderPresent(renderer_);
}

bool SimDisplay::savePgm(const Framebuffer& fb, const std::string& path) const {
    std::ofstream out(path, std::ios::binary);
    if (!out) return false;
    out << "P5\n" << kScreenWidth << " " << kScreenHeight << "\n255\n";
    for (int y = 0; y < kScreenHeight; ++y) {
        for (int x = 0; x < kScreenWidth; ++x) {
            uint8_t v = fb.getPixel(x, y) ? 0x1A : 0xF4;
            out.put(static_cast<char>(v));
        }
    }
    return true;
}

hal::InputEvent SimDisplay::pollEvent() {
    hal::InputEvent ev;
    if (headless_) return ev;

    SDL_Event sdl;
    while (SDL_PollEvent(&sdl)) {
        if (sdl.type == SDL_QUIT) {
            ev.type = hal::EventType::Quit;
            return ev;
        }
        if (sdl.type == SDL_TEXTINPUT && textInputMode_) {
            SDL_Keymod mod = SDL_GetModState();
            if ((mod & KMOD_CTRL) || (mod & KMOD_GUI)) continue;
            ev.type = hal::EventType::KeyPress;
            ev.key = hal::KeyCode::Character;
            ev.utf8 = sdl.text.text;
            ev.mods.shift = (mod & KMOD_SHIFT) != 0;
            return ev;
        }
        if (sdl.type == SDL_KEYUP && sdl.key.keysym.sym == SDLK_F1 && f1DownMs_ != 0) {
            uint64_t held = SDL_GetTicks64() - f1DownMs_;
            f1DownMs_ = 0;
            ev.type = held >= 700 ? hal::EventType::MenuLong : hal::EventType::MenuShort;
            return ev;
        }
        if (sdl.type == SDL_KEYDOWN) {
            SDL_Keycode sym = sdl.key.keysym.sym;
            SDL_Keymod mod = static_cast<SDL_Keymod>(sdl.key.keysym.mod);
            bool shift = (mod & KMOD_SHIFT) != 0;
            bool ctrl = (mod & KMOD_CTRL) != 0 || (mod & KMOD_GUI) != 0;
            bool alt = (mod & KMOD_ALT) != 0;

            // Dedicated CrowPanel physical button bindings (always available)
            if (sym == SDLK_F1) {
                if (shift) {
                    f1DownMs_ = 0;
                    ev.type = hal::EventType::MenuLong;
                    return ev;
                }
                if (!sdl.key.repeat) f1DownMs_ = SDL_GetTicks64();
                continue;
            }
            if (sym == SDLK_F2) {
                ev.type = hal::EventType::Exit;
                return ev;
            }
            if (sym == SDLK_F3) {
                ev.type = hal::EventType::RockerUp;
                return ev;
            }
            if (sym == SDLK_F4) {
                ev.type = hal::EventType::RockerDown;
                return ev;
            }
            if (sym == SDLK_F5) {
                ev.type = hal::EventType::RockerPush;
                return ev;
            }

            if (!textInputMode_) {
                if (sym == SDLK_UP || sym == SDLK_k || sym == SDLK_LEFT) {
                    ev.type = hal::EventType::RockerUp;
                    return ev;
                }
                if (sym == SDLK_DOWN || sym == SDLK_j || sym == SDLK_RIGHT) {
                    ev.type = hal::EventType::RockerDown;
                    return ev;
                }
                if (sym == SDLK_RETURN || sym == SDLK_SPACE) {
                    ev.type = hal::EventType::RockerPush;
                    return ev;
                }
                if (sym == SDLK_m) {
                    ev.type = shift ? hal::EventType::MenuLong : hal::EventType::MenuShort;
                    return ev;
                }
                if (sym == SDLK_ESCAPE || sym == SDLK_BACKSPACE) {
                    ev.type = hal::EventType::Exit;
                    return ev;
                }
            }

            // Full keyboard events (Writer & shortcuts)
            ev.type = hal::EventType::KeyPress;
            ev.mods = {shift, ctrl, alt};
            switch (sym) {
                case SDLK_BACKSPACE: ev.key = hal::KeyCode::Backspace; return ev;
                case SDLK_DELETE: ev.key = hal::KeyCode::Delete; return ev;
                case SDLK_RETURN: ev.key = hal::KeyCode::Enter; return ev;
                case SDLK_TAB: ev.key = hal::KeyCode::Tab; return ev;
                case SDLK_ESCAPE: ev.key = hal::KeyCode::Escape; return ev;
                case SDLK_LEFT: ev.key = hal::KeyCode::Left; return ev;
                case SDLK_RIGHT: ev.key = hal::KeyCode::Right; return ev;
                case SDLK_UP: ev.key = hal::KeyCode::Up; return ev;
                case SDLK_DOWN: ev.key = hal::KeyCode::Down; return ev;
                case SDLK_HOME: ev.key = hal::KeyCode::Home; return ev;
                case SDLK_END: ev.key = hal::KeyCode::End; return ev;
                case SDLK_PAGEUP: ev.key = hal::KeyCode::PageUp; return ev;
                case SDLK_PAGEDOWN: ev.key = hal::KeyCode::PageDown; return ev;
                case SDLK_SPACE:
                    if (ctrl || alt) {
                        ev.key = hal::KeyCode::Space;
                        return ev;
                    }
                    continue;
                default:
                    if (ctrl && sym >= SDLK_a && sym <= SDLK_z) {
                        ev.key = hal::KeyCode::Character;
                        ev.utf8 = std::string(1, static_cast<char>('a' + (sym - SDLK_a)));
                        return ev;
                    }
                    continue;
            }
        }
    }
    return ev;
}

SimStorage::SimStorage(std::string rootDir) : rootDir_(std::move(rootDir)) {
    std::error_code ec;
    fs::create_directories(rootDir_, ec);
}

std::string SimStorage::resolve(const std::string& virtualPath) const {
    std::string clean = virtualPath;
    while (!clean.empty() && clean.front() == '/') clean.erase(clean.begin());
    return (fs::path(rootDir_) / clean).string();
}

bool SimStorage::exists(const std::string& path) const {
    std::error_code ec;
    return fs::exists(resolve(path), ec);
}

bool SimStorage::mkdirs(const std::string& path) {
    std::error_code ec;
    fs::create_directories(resolve(path), ec);
    return !ec;
}

bool SimStorage::readFile(const std::string& path, std::string& out) const {
    std::ifstream in(resolve(path), std::ios::binary);
    if (!in) return false;
    std::ostringstream ss;
    ss << in.rdbuf();
    out = ss.str();
    return true;
}

bool SimStorage::writeFile(const std::string& path, std::string_view data) {
    fs::path p(resolve(path));
    std::error_code ec;
    if (p.has_parent_path()) fs::create_directories(p.parent_path(), ec);
    std::ofstream out(p, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(data.data(), static_cast<std::streamsize>(data.size()));
    out.close();
    return static_cast<bool>(out);
}

bool SimStorage::removeFile(const std::string& path) {
    std::error_code ec;
    return fs::remove(resolve(path), ec);
}

std::vector<hal::DirEntry> SimStorage::listDir(const std::string& path) const {
    std::vector<hal::DirEntry> entries;
    std::error_code ec;
    fs::path dir(resolve(path));
    if (!fs::exists(dir, ec) || !fs::is_directory(dir, ec)) return entries;
    std::string prefix = path;
    if (prefix.empty() || prefix.back() != '/') prefix += '/';

    for (const auto& item : fs::directory_iterator(dir, ec)) {
        std::string name = item.path().filename().string();
        if (name.empty() || name[0] == '.') continue;
        hal::DirEntry e;
        e.name = name;
        e.fullPath = prefix + name;
        e.isDir = item.is_directory(ec);
        e.size = e.isDir ? 0 : item.file_size(ec);
        auto ftime = item.last_write_time(ec);
        e.mtime = std::chrono::duration_cast<std::chrono::seconds>(ftime.time_since_epoch()).count();
        entries.push_back(std::move(e));
    }
    std::sort(entries.begin(), entries.end(), [](const hal::DirEntry& a, const hal::DirEntry& b) {
        if (a.isDir != b.isDir) return a.isDir > b.isDir;
        return a.name < b.name;
    });
    return entries;
}

uint64_t SimClock::millis() const {
    using namespace std::chrono;
    return static_cast<uint64_t>(duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count());
}

hal::DateTime SimClock::now() const {
    if (hasManual_) return manual_;
    std::time_t t = std::time(nullptr);
    std::tm tm{};
    localtime_r(&t, &tm);
    return hal::DateTime{tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday, tm.tm_hour, tm.tm_min, tm.tm_sec};
}

void SimClock::setManualTime(const hal::DateTime& dt) {
    manual_ = dt;
    hasManual_ = true;
    synced_ = true;
}

}  // namespace eink::sim
