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
    if (href[0] == '/') return href.substr(1);
    return baseDir + href;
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

    // Parse manifest <item id="..." href="..." properties="..."/>
    std::unordered_map<std::string, std::string> idToHref;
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
        if (!id.empty() && !href.empty()) {
            std::string full = joinZipPath(opfDir, href);
            idToHref[id] = full;
            if (props.find("cover-image") != std::string::npos || (!coverMetaId.empty() && id == coverMetaId)) {
                meta_.coverZipPath = full;
            }
        }
        pos = gt + 1;
    }

    // Parse spine <itemref idref="..."/>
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
            toc_.push_back(TocEntry{"Chapter " + std::to_string(idx + 1), idx});
        }
        pos = gt + 1;
    }

    open_ = !spinePaths_.empty();
    return open_;
}

std::string EpubReader::extractChapterText(int spineIndex) const {
    if (!open_ || spineIndex < 0 || spineIndex >= static_cast<int>(spinePaths_.size())) return {};
    std::string xhtml;
    if (!zip_.extractEntry(spinePaths_[static_cast<size_t>(spineIndex)], xhtml)) return {};
    return stripXhtmlToPlainText(xhtml);
}

bool EpubReader::extractCoverBytes(std::string& outBytes) const {
    if (!open_ || meta_.coverZipPath.empty()) return false;
    return zip_.extractEntry(meta_.coverZipPath, outBytes, 6 * 1024 * 1024);
}

}  // namespace eink::epub
