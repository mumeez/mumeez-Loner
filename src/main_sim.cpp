#include <SDL.h>

#include <iostream>
#include <string>

#include "gfx/framebuffer.h"
#include "hal/sim/sim_hal.h"

int main(int argc, char** argv) {
    std::string snapshotPath;
    for (int i = 1; i + 1 < argc; ++i) {
        if (std::string(argv[i]) == "--snapshot") {
            snapshotPath = argv[i + 1];
        }
    }

    bool headless = !snapshotPath.empty();
    eink::sim::SimDisplay display(headless, 2);
    if (!display.init()) {
        std::cerr << "Failed to initialize SDL2 simulator display\n";
        return 1;
    }

    eink::Framebuffer fb;
    fb.clear(false);
    fb.drawRect(8, 8, eink::kScreenWidth - 16, eink::kScreenHeight - 16, true);
    display.present(fb, eink::RefreshMode::Full, fb.dirtyRect());

    if (!snapshotPath.empty()) {
        display.savePgm(fb, snapshotPath);
        return 0;
    }

    bool running = true;
    while (running) {
        auto ev = display.pollEvent();
        if (ev.type == eink::hal::EventType::Quit || ev.type == eink::hal::EventType::Exit) {
            running = false;
        }
        SDL_Delay(16);
    }
    return 0;
}
