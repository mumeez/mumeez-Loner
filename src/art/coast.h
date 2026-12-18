#pragma once

#include "gfx/framebuffer.h"

namespace eink::art {

// Renders a 1-bit light-mode procedural El Faro (Cerro del Crestón, Mazatlán)
// composition ported from mumeez-site/coast.js inside `bounds`.
void drawElFaroCoast(Framebuffer& fb, Rect bounds, int wavePhase = 0);

// Renders the crisp pixel-art "mumeez" wordmark at (x, y) with pixel scale.
void drawLonerWordmark(Framebuffer& fb, int x, int y, int scale);
void drawMumeezWordmark(Framebuffer& fb, int x, int y, int scale = 2);

}  // namespace eink::art
