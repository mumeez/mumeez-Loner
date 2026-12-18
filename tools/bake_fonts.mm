// macOS CoreText 1-bit bitmap font baker for Mumeez E-Ink OS
// Compile: clang++ -std=c++17 -O2 tools/bake_fonts.mm -framework CoreText -framework CoreGraphics -framework CoreFoundation -o build/bake_fonts

#include <CoreFoundation/CoreFoundation.h>
#include <CoreGraphics/CoreGraphics.h>
#include <CoreText/CoreText.h>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

struct FontSpec {
    std::string id;
    std::string displayName;
    std::string postscriptName;
    double sizePx;
    uint8_t threshold;
};

struct BakedGlyph {
    uint32_t cp;
    uint16_t w;
    uint16_t h;
    int16_t xOff;
    int16_t yOff;
    uint16_t xAdv;
    uint32_t bmpOff;
};

static std::vector<uint32_t> buildCodepoints() {
    std::vector<uint32_t> cps;
    for (uint32_t cp = 0x20; cp <= 0x7E; ++cp) cps.push_back(cp);
    for (uint32_t cp = 0xA0; cp <= 0xFF; ++cp) cps.push_back(cp);
    uint32_t extras[] = {
        0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D,
        0x2022, 0x2026, 0x2610, 0x2611
    };
    for (uint32_t cp : extras) cps.push_back(cp);
    std::sort(cps.begin(), cps.end());
    return cps;
}

static void encodeUtf16(uint32_t cp, UniChar out[2], int& len) {
    if (cp <= 0xFFFF) {
        out[0] = static_cast<UniChar>(cp);
        len = 1;
    } else {
        cp -= 0x10000;
        out[0] = static_cast<UniChar>(0xD800 + (cp >> 10));
        out[1] = static_cast<UniChar>(0xDC00 + (cp & 0x3FF));
        len = 2;
    }
}

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cerr << "Usage: bake_fonts <output_header.h>\n";
        return 1;
    }

    std::vector<FontSpec> specs = {
        {"serif_reg_sm",  "Georgia Regular 15", "Georgia",             15.0, 118},
        {"serif_reg_md",  "Georgia Regular 18", "Georgia",             18.0, 118},
        {"serif_reg_lg",  "Georgia Regular 22", "Georgia",             22.0, 118},
        {"serif_bold_md", "Georgia Bold 18",    "Georgia-Bold",        18.0, 114},
        {"serif_bold_h3", "Georgia Bold 20",    "Georgia-Bold",        20.0, 114},
        {"serif_bold_h2", "Georgia Bold 23",    "Georgia-Bold",        23.0, 114},
        {"serif_bold_h1", "Georgia Bold 27",    "Georgia-Bold",        27.0, 114},
        {"serif_ital_md", "Georgia Italic 18",  "Georgia-Italic",      18.0, 118},
        {"sans_reg_sm",   "Helvetica Regular 14","HelveticaNeue",      14.0, 120},
        {"sans_reg_md",   "Helvetica Regular 17","HelveticaNeue",      17.0, 120},
        {"sans_reg_lg",   "Helvetica Regular 21","HelveticaNeue",      21.0, 120},
        {"sans_bold_md",  "Helvetica Bold 17",   "HelveticaNeue-Medium", 17.0, 116},
        {"sans_bold_h3",  "Helvetica Bold 19",   "HelveticaNeue-Bold", 19.0, 114},
        {"sans_bold_h2",  "Helvetica Bold 22",   "HelveticaNeue-Bold", 22.0, 114},
        {"sans_bold_h1",  "Helvetica Bold 26",   "HelveticaNeue-Bold", 26.0, 114},
        {"sans_display",  "Helvetica Bold 46",   "HelveticaNeue-Bold", 46.0, 112},
        {"sans_ital_md",  "Helvetica Italic 17", "HelveticaNeue-Italic",17.0, 120},
        // CrowPanel 5.79, 0.1755 mm pitch, approximately two pixels per point.
        {"serif_6pt", "Georgia 6 pt", "Georgia", 12.0, 118},
        {"serif_8pt", "Georgia 8 pt", "Georgia", 16.0, 118},
        {"serif_10pt", "Georgia 10 pt", "Georgia", 20.0, 118},
        {"sans_6pt", "Helvetica 6 pt", "HelveticaNeue", 12.0, 120},
        {"sans_8pt", "Helvetica 8 pt", "HelveticaNeue", 16.0, 120},
        {"sans_10pt", "Helvetica 10 pt", "HelveticaNeue", 20.0, 120},
        {"atkinson_6pt", "Atkinson Hyperlegible 6 pt", "Atkinson", 12.0, 112},
        {"atkinson_8pt", "Atkinson Hyperlegible 8 pt", "Atkinson", 16.0, 112},
        {"atkinson_10pt", "Atkinson Hyperlegible 10 pt", "Atkinson", 20.0, 112},
        {"mono_reg_sm",   "Menlo Regular 13",    "Menlo-Regular",      13.0, 118},
        {"mono_reg_md",   "Menlo Regular 15",    "Menlo-Regular",      15.0, 118},
    };

    auto provider = CGDataProviderCreateWithFilename("assets/atkinson/Atkinson.ttf");
    if (!provider) return 1;
    auto atkinson = CGFontCreateWithDataProvider(provider);
    CGDataProviderRelease(provider);
    if (!atkinson) return 1;
    auto cps = buildCodepoints();
    std::ofstream out(argv[1]);
    if (!out) {
        std::cerr << "Cannot open output file: " << argv[1] << "\n";
        return 1;
    }

    out << "#pragma once\n#include \"gfx/font.h\"\n\nnamespace eink::fonts {\n\n";

    CGColorSpaceRef cs = CGColorSpaceCreateDeviceGray();
    constexpr int kCanvas = 64;
    std::vector<uint8_t> gray(kCanvas * kCanvas, 0);

    for (const auto& spec : specs) {
        CFStringRef name = CFStringCreateWithCString(kCFAllocatorDefault, spec.postscriptName.c_str(), kCFStringEncodingUTF8);
        CTFontRef ctFont = spec.postscriptName == "Atkinson"
            ? CTFontCreateWithGraphicsFont(atkinson, spec.sizePx, nullptr, nullptr)
            : CTFontCreateWithName(name, spec.sizePx, nullptr);
        CFRelease(name);

        int ascent = static_cast<int>(std::ceil(CTFontGetAscent(ctFont)));
        int descent = static_cast<int>(std::ceil(CTFontGetDescent(ctFont)));
        int lineHeight = ascent + descent + 3;

        std::vector<BakedGlyph> glyphs;
        std::vector<uint8_t> bitmap;

        for (uint32_t cp : cps) {
            UniChar u16[2];
            int ulen = 0;
            encodeUtf16(cp, u16, ulen);
            CGGlyph cgGlyph[2] = {0, 0};
            CTFontGetGlyphsForCharacters(ctFont, u16, cgGlyph, ulen);

            CGSize adv{};
            CTFontGetAdvancesForGlyphs(ctFont, kCTFontOrientationHorizontal, &cgGlyph[0], &adv, 1);
            int xAdv = std::max(1, static_cast<int>(std::round(adv.width)));

            std::fill(gray.begin(), gray.end(), 0);
            CGContextRef ctx = CGBitmapContextCreate(
                gray.data(), kCanvas, kCanvas, 8, kCanvas, cs, kCGImageAlphaNone);
            CGContextSetAllowsAntialiasing(ctx, true);
            CGContextSetShouldAntialias(ctx, true);
            CGContextSetAllowsFontSmoothing(ctx, false);
            CGContextSetGrayFillColor(ctx, 1.0, 1.0);

            int originX = 12;
            int originY = 16;  // baseline from bottom in CG coordinates
            CGPoint pos = CGPointMake(originX, originY);
            if (cgGlyph[0] != 0) {
                CTFontDrawGlyphs(ctFont, &cgGlyph[0], &pos, 1, ctx);
            }
            CGContextRelease(ctx);

            // Find tight bounding box of inked pixels
            int minX = kCanvas, minY = kCanvas, maxX = -1, maxY = -1;
            for (int y = 0; y < kCanvas; ++y) {
                for (int x = 0; x < kCanvas; ++x) {
                    if (gray[y * kCanvas + x] >= spec.threshold) {
                        minX = std::min(minX, x);
                        minY = std::min(minY, y);
                        maxX = std::max(maxX, x);
                        maxY = std::max(maxY, y);
                    }
                }
            }

            BakedGlyph g{};
            g.cp = cp;
            g.xAdv = static_cast<uint16_t>(xAdv);
            g.bmpOff = static_cast<uint32_t>(bitmap.size());

            if (maxX >= minX && maxY >= minY) {
                g.w = static_cast<uint16_t>(maxX - minX + 1);
                g.h = static_cast<uint16_t>(maxY - minY + 1);
                // In top-down bitmap coords, baseline is at y = (kCanvas - 1 - originY)
                int baselineTopDown = kCanvas - 1 - originY;
                g.xOff = static_cast<int16_t>(minX - originX);
                g.yOff = static_cast<int16_t>(minY - baselineTopDown);

                int rowBytes = (g.w + 7) / 8;
                for (int ry = 0; ry < g.h; ++ry) {
                    for (int rb = 0; rb < rowBytes; ++rb) {
                        uint8_t byte = 0;
                        for (int bit = 0; bit < 8; ++bit) {
                            int rx = rb * 8 + bit;
                            if (rx < g.w && gray[(minY + ry) * kCanvas + (minX + rx)] >= spec.threshold) {
                                byte |= static_cast<uint8_t>(0x80 >> bit);
                            }
                        }
                        bitmap.push_back(byte);
                    }
                }
            }
            glyphs.push_back(g);
        }

        CFRelease(ctFont);

        out << "static const uint8_t " << spec.id << "_bmp[] = {\n";
        for (size_t i = 0; i < bitmap.size(); ++i) {
            if (i % 16 == 0) out << "    ";
            char buf[8];
            std::snprintf(buf, sizeof(buf), "0x%02X,", bitmap[i]);
            out << buf;
            if (i % 16 == 15 || i + 1 == bitmap.size()) out << "\n";
        }
        if (bitmap.empty()) out << "    0x00\n";
        out << "};\n\n";

        out << "static const Glyph " << spec.id << "_glyphs[] = {\n";
        for (const auto& g : glyphs) {
            out << "    {" << g.cp << "u, " << g.w << ", " << g.h << ", "
                << g.xOff << ", " << g.yOff << ", " << g.xAdv << ", " << g.bmpOff << "u},\n";
        }
        out << "};\n\n";

        out << "inline const Font " << spec.id << " = {\n"
            << "    \"" << spec.displayName << "\", " << lineHeight << ", " << ascent << ",\n"
            << "    " << spec.id << "_glyphs, " << glyphs.size() << ", " << spec.id << "_bmp\n};\n\n";
    }

    CGFontRelease(atkinson);
    CGColorSpaceRelease(cs);
    out << "}  // namespace eink::fonts\n";
    return 0;
}
