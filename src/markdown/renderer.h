#pragma once

#include "gfx/font.h"
#include "gfx/framebuffer.h"
#include "markdown/document.h"

namespace eink::md {

struct RenderResult {
    Rect activeLineBand;
    int totalContentHeight = 0;
    int cursorScreenY = 0;
    int firstCheckboxLine = -1;
};

class MarkdownRenderer {
public:
    RenderResult render(
        Framebuffer& fb,
        const MarkdownDocument& doc,
        Rect viewport,
        int scrollY,
        bool readOnly,
        FontFamily family = FontFamily::Sans,
        FontSize size = FontSize::Medium) const;
};

}  // namespace eink::md
