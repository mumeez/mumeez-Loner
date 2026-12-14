#include "markdown/renderer.h"
#include "markdown/parser.h"

#include <algorithm>
#include <string>

namespace eink::md {

namespace {

const Font& fontForBlockAndSpan(
    BlockType block,
    SpanStyle span,
    FontFamily family,
    FontSize baseSize) {
    if (block == BlockType::H1) return getFont(family, FontWeight::Bold, FontSize::H1);
    if (block == BlockType::H2) return getFont(family, FontWeight::Bold, FontSize::H2);
    if (block == BlockType::H3) return getFont(family, FontWeight::Bold, FontSize::H3);
    if (span == SpanStyle::Code) return getFont(FontFamily::Mono, FontWeight::Regular, FontSize::Small);
    if (span == SpanStyle::Bold) return getFont(family, FontWeight::Bold, baseSize);
    if (span == SpanStyle::Italic) return getFont(family, FontWeight::Italic, baseSize);
    return getFont(family, FontWeight::Regular, baseSize);
}

void drawCheckbox(Framebuffer& fb, int x, int y, int boxSize, bool checked) {
    fb.drawRect(x, y, boxSize, boxSize, true);
    if (checked) {
        // Crisp inner checkmark
        for (int i = 0; i < boxSize / 3; ++i) {
            fb.setPixel(x + 2 + i, y + boxSize / 2 + i, true);
            fb.setPixel(x + 2 + i, y + boxSize / 2 + i + 1, true);
        }
        for (int i = 0; i < boxSize / 2; ++i) {
            fb.setPixel(x + 2 + boxSize / 3 + i, y + boxSize - 3 - i, true);
            fb.setPixel(x + 2 + boxSize / 3 + i, y + boxSize - 4 - i, true);
        }
    }
}

void drawBullet(Framebuffer& fb, int x, int y) {
    fb.fillRect(x, y, 4, 4, true);
}

}  // namespace

RenderResult MarkdownRenderer::render(
    Framebuffer& fb,
    const MarkdownDocument& doc,
    Rect viewport,
    int scrollY,
    bool readOnly,
    FontFamily family,
    FontSize size) const {
    RenderResult result;
    fb.fillRect(viewport.x, viewport.y, viewport.w, viewport.h, false);

    int y = viewport.y - scrollY;
    int topContentY = y;

    for (int lineIdx = 0; lineIdx < doc.lineCount(); ++lineIdx) {
        bool isActive = (!readOnly && lineIdx == doc.cursorLine());
        int cursorCol = isActive ? doc.cursorCol() : -1;
        const std::string& raw = doc.lineText(lineIdx);
        ParsedLine parsed = parseMarkdownLine(raw, cursorCol);

        const Font& baseFont = fontForBlockAndSpan(parsed.block, SpanStyle::Plain, family, size);
        int lineHeight = baseFont.lineHeight + 3;
        int indentPx = (parsed.indentSpaces / 2) * 14;
        int leftMargin = viewport.x + indentPx;
        int gutterPx = 0;

        if (!parsed.showRawPrefix) {
            if (parsed.block == BlockType::Bullet) gutterPx = 16;
            else if (parsed.block == BlockType::CheckboxUnchecked ||
                     parsed.block == BlockType::CheckboxChecked) gutterPx = 20;
            else if (parsed.block == BlockType::Numbered) gutterPx = 24;
        }

        int lineStartY = y;
        int textX = leftMargin + gutterPx;
        int maxX = viewport.x + viewport.w - 4;
        int curX = textX;

        if (parsed.block == BlockType::CheckboxUnchecked || parsed.block == BlockType::CheckboxChecked) {
            if (result.firstCheckboxLine < 0 && y + lineHeight > viewport.y && y < viewport.y + viewport.h) {
                result.firstCheckboxLine = lineIdx;
            }
        }

        // Draw list/checkbox marker on first visual row of this line
        if (!parsed.showRawPrefix && y + lineHeight > viewport.y && y < viewport.y + viewport.h) {
            if (parsed.block == BlockType::Bullet) {
                drawBullet(fb, leftMargin + 4, y + baseFont.ascent - 5);
            } else if (parsed.block == BlockType::CheckboxUnchecked ||
                       parsed.block == BlockType::CheckboxChecked) {
                drawCheckbox(fb, leftMargin + 2, y + baseFont.ascent - 10, 12,
                             parsed.block == BlockType::CheckboxChecked);
            } else if (parsed.block == BlockType::Numbered) {
                std::string numStr = std::to_string(parsed.listNumber) + ".";
                drawText(fb, baseFont, leftMargin, y, numStr, gutterPx - 2);
            }
        }

        bool cursorDrawn = false;
        int cursorDrawX = curX;
        int cursorDrawY = y;

        auto drawCursorIfNeeded = [&](int cx, int cy) {
            if (isActive && !cursorDrawn) {
                cursorDrawX = cx;
                cursorDrawY = cy;
                cursorDrawn = true;
            }
        };

        // Render spans with word/character wrapping (hard-breaks long unspaced words)
        for (const auto& sp : parsed.spans) {
            const Font& f = fontForBlockAndSpan(parsed.block, sp.style, family, size);
            int hiddenLead = 0;
            if (!sp.showDelimiters) {
                if (sp.style == SpanStyle::Bold) hiddenLead = 2;
                else if (sp.style == SpanStyle::Italic || sp.style == SpanStyle::Code) hiddenLead = 1;
            }

            std::string_view sv(sp.text);
            int spanByteOffset = 0;
            while (!sv.empty()) {
                int rawBytePos = sp.rawStart + hiddenLead + spanByteOffset;
                if (isActive && !cursorDrawn && cursorCol <= rawBytePos) {
                    drawCursorIfNeeded(curX, y);
                }

                // Extract next UTF-8 codepoint
                std::string_view prevSv = sv;
                uint32_t cp = nextUtf8Codepoint(sv);
                int cpBytes = static_cast<int>(prevSv.size() - sv.size());
                const Glyph* g = findGlyph(f, cp);
                int adv = g ? g->xAdvance : 6;

                // Soft wrap before drawing if exceeding viewport width
                if (curX > textX && curX + adv > maxX) {
                    y += lineHeight;
                    curX = textX;
                }

                if (y + lineHeight > viewport.y && y < viewport.y + viewport.h) {
                    drawText(fb, f, curX, y, prevSv.substr(0, static_cast<size_t>(cpBytes)));
                    if (sp.style == SpanStyle::Code) {
                        fb.drawHLine(curX, y + f.ascent + 2, adv, true);
                    }
                }
                curX += adv;
                spanByteOffset += cpBytes;
            }

            if (isActive && !cursorDrawn && cursorCol <= sp.rawEnd) {
                drawCursorIfNeeded(curX, y);
            }
        }

        if (isActive && !cursorDrawn) {
            drawCursorIfNeeded(curX, y);
        }

        if (isActive && cursorDrawY + lineHeight > viewport.y && cursorDrawY < viewport.y + viewport.h) {
            fb.fillRect(cursorDrawX, cursorDrawY + 1, 2, baseFont.lineHeight - 1, true);
        }

        y += lineHeight;
        if (parsed.block == BlockType::H1 || parsed.block == BlockType::H2) {
            // Subtle rule under H1
            if (parsed.block == BlockType::H1 && y > viewport.y && y < viewport.y + viewport.h) {
                fb.drawHLine(viewport.x, y - 2, viewport.w, true);
            }
            y += 4;
        }

        if (isActive) {
            result.cursorScreenY = cursorDrawY;
            int bandTop = std::max(viewport.y, lineStartY);
            int bandBot = std::min(viewport.y + viewport.h, y);
            if (bandBot > bandTop) {
                result.activeLineBand = Rect{viewport.x, bandTop, viewport.w, bandBot - bandTop};
            }
        }
    }

    result.totalContentHeight = y - topContentY;
    return result;
}

}  // namespace eink::md
