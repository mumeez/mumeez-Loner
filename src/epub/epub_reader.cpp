#include "epub/epub_reader.h"

#include <algorithm>
#include <cctype>
#include <unordered_map>

namespace eink::epub {

namespace {

std::string getAttr(std::string_view tag, std::string_view attrName) {
    size_t pos = 0;
    while ((pos = tag.find(attrName, pos)) != std::string_view::npos) {
        size_t after = pos + attrName.size();
        while (after < tag.size() && std::isspace(static_cast<unsigned char>(tag[after]))) ++after;
        if (after < tag.size() && tag[after] == '=') {
            ++after;
            while (after < tag.size() && std::isspace(static_cast<unsigned char>(tag[after]))) ++after;
            if (after < tag.size() && (tag[after] == '"' || tag[after] == '\'')) {
                char q = tag[after++];
                size_t end = tag.find(q, after);
                if (end != std::string_view::npos) {
                    return std::string(tag.substr(after, end - after));
                }
            }
        }
        pos += attrName.size();
    }
    return {};
}

std::string extractTagInnerText(std::string_view xml, std::string_view tagName) {
    std::string openNeedle = "<" + std::string(tagName);
    size_t start = xml.find(openNeedle);
    if (start == std::string_view::npos) return {};
    size_t gt = xml.find('>', start);
    if (gt == std::string_view::npos) return {};
    std::string closeNeedle = "</" + std::string(tagName) + ">";
    size_t end = xml.find(closeNeedle, gt + 1);
    if (end == std::string_view::npos) return {};
    return EpubReader::stripXhtmlToPlainText(xml.substr(gt + 1, end - (gt + 1)));
}

std::string dirOf(const std::string& path) {
    size_t slash = path.rfind('/');
    if (slash == std::string::npos) return {};
    return path.substr(0, slash + 1);
}

std::string joinZipPath(const std::string& baseDir, const std::string& href) {
    if (href.empty()) return {};
    std::string clean = href;
    size_t hash = clean.find('#');
    if (hash != std::string::npos) clean.resize(hash);
    if (clean.empty()) return {};
    std::string combined = (clean[0] == '/') ? clean.substr(1) : (baseDir + clean);
    // Normalize "./" and "../" segments
    std::vector<std::string> parts;
    size_t pos = 0;
    while (pos <= combined.size()) {
        size_t slash = combined.find('/', pos);
        std::string seg = (slash == std::string::npos) ? combined.substr(pos) : combined.substr(pos, slash - pos);
        if (seg == "..") {
            if (!parts.empty()) parts.pop_back();
        } else if (!seg.empty() && seg != ".") {
            parts.push_back(seg);
        }
        if (slash == std::string::npos) break;
        pos = slash + 1;
    }
    std::string out;
    for (size_t i = 0; i < parts.size(); ++i) {
        if (i > 0) out.push_back('/');
        out += parts[i];
    }
    return out;
}

std::string decodeEntity(std::string_view ent) {
    if (ent == "amp") return "&";
    if (ent == "lt") return "<";
    if (ent == "gt") return ">";
    if (ent == "quot") return "\"";
    if (ent == "apos") return "'";
    if (ent == "nbsp") return " ";
    if (ent == "mdash") return "\xE2\x80\x94";
    if (ent == "ndash") return "\xE2\x80\x93";
    if (ent == "ldquo") return "\xE2\x80\x9C";
    if (ent == "rdquo") return "\xE2\x80\x9D";
    if (ent == "lsquo") return "\xE2\x80\x98";
    if (ent == "rsquo") return "\xE2\x80\x99";
    if (ent == "hellip") return "\xE2\x80\xA6";
    if (!ent.empty() && ent[0] == '#') {
        uint32_t cp = 0;
        if (ent.size() > 1 && (ent[1] == 'x' || ent[1] == 'X')) {
            for (size_t i = 2; i < ent.size(); ++i) {
                char c = ent[i];
                if (c >= '0' && c <= '9') cp = cp * 16 + (c - '0');
                else if (c >= 'a' && c <= 'f') cp = cp * 16 + 10 + (c - 'a');
                else if (c >= 'A' && c <= 'F') cp = cp * 16 + 10 + (c - 'A');
            }
        } else {
            for (size_t i = 1; i < ent.size(); ++i) {
                if (ent[i] >= '0' && ent[i] <= '9') cp = cp * 10 + (ent[i] - '0');
            }
        }
        if (cp > 0 && cp < 0x80) return std::string(1, static_cast<char>(cp));
        if (cp >= 0x80 && cp < 0x800) {
            return std::string{static_cast<char>(0xC0 | (cp >> 6)), static_cast<char>(0x80 | (cp & 0x3F))};
        }
        if (cp >= 0x800 && cp < 0x10000) {
            return std::string{
                static_cast<char>(0xE0 | (cp >> 12)),
                static_cast<char>(0x80 | ((cp >> 6) & 0x3F)),
                static_cast<char>(0x80 | (cp & 0x3F))};
        }
    }
    return "";
}

}  // namespace

std::string EpubReader::stripXhtmlToPlainText(std::string_view xhtml) {
    std::string out;
    out.reserve(xhtml.size() / 2);

    bool inTag = false;
    bool skipBlock = false;
    std::string skipTagName;
    std::string tagBuf;
    bool lastWasSpace = true;

    for (size_t i = 0; i < xhtml.size(); ++i) {
        char ch = xhtml[i];
        if (inTag) {
            if (ch == '>') {
                inTag = false;
                // Extract lowercase tag name
                std::string name;
                bool closing = false;
                size_t k = 0;
                while (k < tagBuf.size() && std::isspace(static_cast<unsigned char>(tagBuf[k]))) ++k;
                if (k < tagBuf.size() && tagBuf[k] == '/') {
                    closing = true;
                    ++k;
                }
                while (k < tagBuf.size() && !std::isspace(static_cast<unsigned char>(tagBuf[k])) && tagBuf[k] != '/') {
                    name.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(tagBuf[k]))));
                    ++k;
                }
                if (skipBlock) {
                    if (closing && name == skipTagName) skipBlock = false;
                } else {
                    if (!closing && (name == "script" || name == "style" || name == "head")) {
                        skipBlock = true;
                        skipTagName = name;
                    } else if (name == "br") {
                        out.push_back('\n');
                        lastWasSpace = true;
                    } else if (closing && (name == "p" || name == "div" || name == "li" ||
                                           name == "h1" || name == "h2" || name == "h3" ||
                                           name == "h4" || name == "blockquote")) {
                        if (!out.empty() && out.back() != '\n') out += "\n\n";
                        lastWasSpace = true;
                    }
                }
                tagBuf.clear();
            } else {
                tagBuf.push_back(ch);
            }
            continue;
        }

        if (ch == '<') {
            inTag = true;
            tagBuf.clear();
            continue;
        }
        if (skipBlock) continue;

        if (ch == '&') {
            size_t semi = xhtml.find(';', i + 1);
            if (semi != std::string_view::npos && semi - i <= 10) {
                std::string dec = decodeEntity(xhtml.substr(i + 1, semi - i - 1));
                if (!dec.empty()) {
                    out += dec;
                    lastWasSpace = (dec == " ");
                }
                i = semi;
                continue;
            }
        }

        if (std::isspace(static_cast<unsigned char>(ch))) {
            if (!lastWasSpace) {
                out.push_back(' ');
                lastWasSpace = true;
            }
        } else {
            out.push_back(ch);
            lastWasSpace = false;
        }
    }

    // Trim leading/trailing whitespace
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.front()))) out.erase(out.begin());
    while (!out.empty() && std::isspace(static_cast<unsigned char>(out.back()))) out.pop_back();
    return out;
}

bool EpubReader::open(const hal::Storage& storage, const std::string& path) {
    open_ = false;
    meta_ = BookMeta{};
    meta_.path = path;
    meta_.isEpub = true;
    spinePaths_.clear();
    toc_.clear();

    std::string raw;
    if (!storage.readFile(path, raw)) return false;
    if (!zip_.openFromBuffer(std::move(raw))) return false;

    std::string containerXml;
    if (!zip_.extractEntry("META-INF/container.xml", containerXml)) return false;

    std::string opfPath;
    size_t rf = containerXml.find("<rootfile ");
    if (rf == std::string::npos) rf = containerXml.find("<rootfile\t");
    if (rf != std::string::npos) {
        size_t gt = containerXml.find('>', rf);
        if (gt != std::string::npos) {
            opfPath = getAttr(std::string_view(containerXml).substr(rf, gt - rf), "full-path");
        }
    }
    if (opfPath.empty()) return false;

    std::string opfXml;
    if (!zip_.extractEntry(opfPath, opfXml)) return false;

    meta_.title = extractTagInnerText(opfXml, "dc:title");
    if (meta_.title.empty()) meta_.title = extractTagInnerText(opfXml, "title");
    if (meta_.title.empty()) {
        size_t slash = path.rfind('/');
        meta_.title = (slash == std::string::npos) ? path : path.substr(slash + 1);
    }
    meta_.author = extractTagInnerText(opfXml, "dc:creator");
    if (meta_.author.empty()) meta_.author = extractTagInnerText(opfXml, "creator");

    std::string opfDir = dirOf(opfPath);
    std::string coverMetaId;

    // Scan <meta name="cover" content="..."/>
    size_t pos = 0;
    while ((pos = opfXml.find("<meta", pos)) != std::string::npos) {
        size_t gt = opfXml.find('>', pos);
        if (gt == std::string::npos) break;
        std::string_view tag(opfXml.data() + pos, gt - pos + 1);
        if (getAttr(tag, "name") == "cover") {
            coverMetaId = getAttr(tag, "content");
        }
        pos = gt + 1;
    }

    // Parse manifest <item id="..." href="..." media-type="..." properties="..."/>
    std::unordered_map<std::string, std::string> idToHref;
    std::string navPath;
    std::string ncxPath;
    pos = 0;
    while ((pos = opfXml.find("<item", pos)) != std::string::npos) {
        if (pos + 5 < opfXml.size() && opfXml[pos + 5] == 'r') {
            pos += 5;
            continue;  // skip <itemref>
        }
        size_t gt = opfXml.find('>', pos);
        if (gt == std::string::npos) break;
        std::string_view tag(opfXml.data() + pos, gt - pos + 1);
        std::string id = getAttr(tag, "id");
        std::string href = getAttr(tag, "href");
        std::string props = getAttr(tag, "properties");
        std::string mediaType = getAttr(tag, "media-type");
        if (!id.empty() && !href.empty()) {
            std::string full = joinZipPath(opfDir, href);
            idToHref[id] = full;
            if (props.find("cover-image") != std::string::npos || (!coverMetaId.empty() && id == coverMetaId)) {
                meta_.coverZipPath = full;
            }
            if (props.find("nav") != std::string::npos) {
                navPath = full;
            }
            if (mediaType == "application/x-dtbncx+xml") {
                ncxPath = full;
            }
        }
        pos = gt + 1;
    }

    // Check <spine toc="..."> for EPUB 2 NCX reference
    size_t spinePos = opfXml.find("<spine");
    if (spinePos != std::string::npos) {
        size_t spineGt = opfXml.find('>', spinePos);
        if (spineGt != std::string::npos) {
            std::string tocId = getAttr(std::string_view(opfXml.data() + spinePos, spineGt - spinePos + 1), "toc");
            if (!tocId.empty() && idToHref.count(tocId)) {
                ncxPath = idToHref[tocId];
            }
        }
    }

    // Parse spine <itemref idref="..."/>
    std::unordered_map<std::string, int> pathToSpine;
    pos = 0;
    while ((pos = opfXml.find("<itemref", pos)) != std::string::npos) {
        size_t gt = opfXml.find('>', pos);
        if (gt == std::string::npos) break;
        std::string_view tag(opfXml.data() + pos, gt - pos + 1);
        std::string idref = getAttr(tag, "idref");
        auto it = idToHref.find(idref);
        if (it != idToHref.end()) {
            int idx = static_cast<int>(spinePaths_.size());
            spinePaths_.push_back(it->second);
            if (!pathToSpine.count(it->second)) {
                pathToSpine[it->second] = idx;
            }
        }
        pos = gt + 1;
    }

    // Parse EPUB 3 NAV document if present
    if (!navPath.empty()) {
        std::string navXml;
        if (zip_.extractEntry(navPath, navXml)) {
            std::string navDir = dirOf(navPath);
            size_t navStart = navXml.find("epub:type=\"toc\"");
            if (navStart == std::string::npos) navStart = navXml.find("epub:type='toc'");
            if (navStart == std::string::npos) navStart = navXml.find("<nav");
            size_t navEnd = (navStart != std::string::npos) ? navXml.find("</nav>", navStart) : std::string::npos;
            if (navStart != std::string::npos && navEnd != std::string::npos) {
                size_t p = navStart;
                while ((p = navXml.find("<a", p)) != std::string::npos && p < navEnd) {
                    if (p + 2 < navXml.size() && !std::isspace(static_cast<unsigned char>(navXml[p + 2]))) {
                        p += 2;
                        continue;
                    }
                    size_t gt = navXml.find('>', p);
                    size_t closeA = (gt != std::string::npos) ? navXml.find("</a>", gt + 1) : std::string::npos;
                    if (gt == std::string::npos || closeA == std::string::npos || closeA > navEnd) break;
                    std::string href = getAttr(std::string_view(navXml.data() + p, gt - p + 1), "href");
                    std::string label = stripXhtmlToPlainText(std::string_view(navXml.data() + gt + 1, closeA - (gt + 1)));
                    std::string full = joinZipPath(navDir, href);
                    auto sit = pathToSpine.find(full);
                    if (!label.empty() && sit != pathToSpine.end()) {
                        toc_.push_back(TocEntry{label, sit->second});
                    }
                    p = closeA + 4;
                }
            }
        }
    }

    // Fall back to EPUB 2 NCX if NAV had no entries
    if (toc_.empty() && !ncxPath.empty()) {
        std::string ncxXml;
        if (zip_.extractEntry(ncxPath, ncxXml)) {
            std::string ncxDir = dirOf(ncxPath);
            size_t p = 0;
            while ((p = ncxXml.find("<navPoint", p)) != std::string::npos) {
                size_t npEnd = ncxXml.find("<navPoint", p + 9);
                size_t closeNp = ncxXml.find("</navPoint>", p + 9);
                size_t limit = std::min(npEnd, closeNp);
                if (limit == std::string::npos) limit = ncxXml.size();
                std::string_view chunk(ncxXml.data() + p, limit - p);
                std::string label = extractTagInnerText(chunk, "text");
                size_t cpos = chunk.find("<content");
                std::string src;
                if (cpos != std::string_view::npos) {
                    size_t cgt = chunk.find('>', cpos);
                    if (cgt != std::string_view::npos) {
                        src = getAttr(chunk.substr(cpos, cgt - cpos + 1), "src");
                    }
                }
                std::string full = joinZipPath(ncxDir, src);
                auto sit = pathToSpine.find(full);
                if (!label.empty() && sit != pathToSpine.end()) {
                    toc_.push_back(TocEntry{label, sit->second});
                }
                p += 9;
            }
        }
    }

    // Final fallback: numbered spine chapters
    if (toc_.empty()) {
        for (int idx = 0; idx < static_cast<int>(spinePaths_.size()); ++idx) {
            toc_.push_back(TocEntry{"Chapter " + std::to_string(idx + 1), idx});
        }
    }

    open_ = !spinePaths_.empty();
    return open_;
}

std::string EpubReader::extractChapterText(int spineIndex, bool* extracted) const {
    if (extracted) *extracted = false;
    if (!open_ || spineIndex < 0 || spineIndex >= static_cast<int>(spinePaths_.size())) return {};
    std::string xhtml;
    if (!zip_.extractEntry(spinePaths_[static_cast<size_t>(spineIndex)], xhtml)) return {};
    if (extracted) *extracted = true;
    return stripXhtmlToPlainText(xhtml);
}

bool EpubReader::extractCoverBytes(std::string& outBytes) const {
    if (!open_ || meta_.coverZipPath.empty()) return false;
    return zip_.extractEntry(meta_.coverZipPath, outBytes, 6 * 1024 * 1024);
}

}  // namespace eink::epub
