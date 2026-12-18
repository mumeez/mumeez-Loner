#include "test_framework.h"
#include "epub/cover_cache.h"
#include "epub/epub_reader.h"
#include "hal/hal.h"
#include "apps/reader/reader_app.h"

#include <zlib.h>

#include <cstring>
#include <map>
#include <vector>

using namespace eink;
using namespace eink::epub;

namespace {

class MemStorage : public hal::Storage {
public:
    bool exists(const std::string& path) const override { return files_.count(path) > 0; }
    bool mkdirs(const std::string&) override { return true; }
    bool readFile(const std::string& path, std::string& out) const override {
        auto it = files_.find(path);
        if (it == files_.end()) return false;
        out = it->second;
        return true;
    }
    bool writeFile(const std::string& path, std::string_view data) override {
        files_[path] = std::string(data);
        return true;
    }
    bool removeFile(const std::string& path) override { return files_.erase(path) > 0; }
    std::vector<hal::DirEntry> listDir(const std::string&) const override { return {}; }
    std::map<std::string, std::string> files_;
};

void pushU16(std::string& s, uint16_t v) {
    s.push_back(static_cast<char>(v & 0xFF));
    s.push_back(static_cast<char>((v >> 8) & 0xFF));
}
void pushU32(std::string& s, uint32_t v) {
    s.push_back(static_cast<char>(v & 0xFF));
    s.push_back(static_cast<char>((v >> 8) & 0xFF));
    s.push_back(static_cast<char>((v >> 16) & 0xFF));
    s.push_back(static_cast<char>((v >> 24) & 0xFF));
}
void pushBE32(std::string& s, uint32_t v) {
    s.push_back(static_cast<char>((v >> 24) & 0xFF));
    s.push_back(static_cast<char>((v >> 16) & 0xFF));
    s.push_back(static_cast<char>((v >> 8) & 0xFF));
    s.push_back(static_cast<char>(v & 0xFF));
}

std::string buildStoredZip(const std::vector<std::pair<std::string, std::string>>& files) {
    std::string zip;
    std::string cd;
    for (const auto& [name, content] : files) {
        uint32_t offset = static_cast<uint32_t>(zip.size());
        uint32_t sz = static_cast<uint32_t>(content.size());
        // Local header
        pushU32(zip, 0x04034B50u);
        pushU16(zip, 20);
        pushU16(zip, 0);
        pushU16(zip, 0);  // Stored
        pushU16(zip, 0);
        pushU16(zip, 0);
        pushU32(zip, 0);
        pushU32(zip, sz);
        pushU32(zip, sz);
        pushU16(zip, static_cast<uint16_t>(name.size()));
        pushU16(zip, 0);
        zip += name;
        zip += content;

        // Central directory entry
        pushU32(cd, 0x02014B50u);
        pushU16(cd, 20);
        pushU16(cd, 20);
        pushU16(cd, 0);
        pushU16(cd, 0);
        pushU16(cd, 0);
        pushU16(cd, 0);
        pushU32(cd, 0);
        pushU32(cd, sz);
        pushU32(cd, sz);
        pushU16(cd, static_cast<uint16_t>(name.size()));
        pushU16(cd, 0);
        pushU16(cd, 0);
        pushU16(cd, 0);
        pushU16(cd, 0);
        pushU32(cd, 0);
        pushU32(cd, offset);
        cd += name;
    }
    uint32_t cdOff = static_cast<uint32_t>(zip.size());
    zip += cd;
    // EOCD
    pushU32(zip, 0x06054B50u);
    pushU16(zip, 0);
    pushU16(zip, 0);
    pushU16(zip, static_cast<uint16_t>(files.size()));
    pushU16(zip, static_cast<uint16_t>(files.size()));
    pushU32(zip, static_cast<uint32_t>(cd.size()));
    pushU32(zip, cdOff);
    pushU16(zip, 0);
    return zip;
}

std::string buildTinyGrayPng(int w, int h) {
    std::string png("\x89PNG\r\n\x1a\n", 8);
    auto writeChunk = [&](const char type[4], const std::string& data) {
        pushBE32(png, static_cast<uint32_t>(data.size()));
        png.append(type, 4);
        png += data;
        pushBE32(png, 0);  // CRC not checked by our decoder
    };

    std::string ihdr;
    pushBE32(ihdr, static_cast<uint32_t>(w));
    pushBE32(ihdr, static_cast<uint32_t>(h));
    ihdr.push_back(8);  // bit depth
    ihdr.push_back(0);  // grayscale
    ihdr.push_back(0);
    ihdr.push_back(0);
    ihdr.push_back(0);
    writeChunk("IHDR", ihdr);

    std::string raw;
    for (int y = 0; y < h; ++y) {
        raw.push_back(0);  // filter None
        for (int x = 0; x < w; ++x) {
            raw.push_back(static_cast<char>((x + y) % 2 == 0 ? 40 : 210));
        }
    }
    uLongf compLen = compressBound(static_cast<uLong>(raw.size()));
    std::string comp(compLen, '\0');
    compress(reinterpret_cast<Bytef*>(comp.data()), &compLen,
             reinterpret_cast<const Bytef*>(raw.data()), static_cast<uLong>(raw.size()));
    comp.resize(compLen);
    writeChunk("IDAT", comp);
    writeChunk("IEND", "");
    return png;
}

}  // namespace

TEST_CASE(epub_parses_chapters_and_caches_dithered_cover) {
    MemStorage storage;
    std::string container =
        "<?xml version=\"1.0\"?><container><rootfiles>"
        "<rootfile full-path=\"OEBPS/content.opf\"/></rootfiles></container>";
    std::string opf =
        "<package><metadata><dc:title>El Faro Chronicles</dc:title>"
        "<dc:creator>Mumeez</dc:creator><meta name=\"cover\" content=\"cov\"/></metadata>"
        "<manifest>"
        "<item id=\"cov\" href=\"cover.png\" media-type=\"image/png\" properties=\"cover-image\"/>"
        "<item id=\"c1\" href=\"ch1.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "<item id=\"c2\" href=\"ch2.xhtml\" media-type=\"application/xhtml+xml\"/>"
        "</manifest>"
        "<spine><itemref idref=\"c1\"/><itemref idref=\"c2\"/></spine></package>";
    std::string ch1 = "<html><body><h1>Chapter One</h1><img src=\"x.png\"/><p>Hello &mdash; &ldquo;world&rdquo;!</p></body></html>";
    std::string ch2 = "<html><body><p>Second chapter &amp; done.</p></body></html>";

    std::string epubData = buildStoredZip({
        {"META-INF/container.xml", container},
        {"OEBPS/content.opf", opf},
        {"OEBPS/ch1.xhtml", ch1},
        {"OEBPS/ch2.xhtml", ch2},
        {"OEBPS/cover.png", buildTinyGrayPng(16, 24)},
    });
    storage.writeFile("/books/faro.epub", epubData);

    EpubReader reader;
    CHECK(reader.open(storage, "/books/faro.epub"));
    CHECK_EQ(reader.meta().title, std::string("El Faro Chronicles"));
    CHECK_EQ(reader.meta().author, std::string("Mumeez"));
    CHECK_EQ(reader.spineCount(), 2);

    std::string t1 = reader.extractChapterText(0);
    CHECK(t1.find("Chapter One") != std::string::npos);
    CHECK(t1.find("\xE2\x80\x94") != std::string::npos);
    CHECK(t1.find("<img") == std::string::npos);

    CachedCover cov;
    CHECK(CoverCache::ensureCover(storage, reader, cov, 96, 144));
    CHECK_EQ(cov.width, 96);
    CHECK_EQ(cov.height, 144);
    CHECK(storage.exists(CoverCache::cachePathForBook("/books/faro.epub")));

    // Second call hits cache cleanly
    CachedCover cov2;
    CHECK(CoverCache::ensureCover(storage, reader, cov2, 96, 144));
    CHECK_EQ(cov2.bits.size(), cov.bits.size());
}

TEST_CASE(epub_handles_corrupted_zip_and_missing_cover) {
    MemStorage storage;
    storage.writeFile("/books/broken.epub", "not a zip file at all");
    EpubReader bad;
    CHECK(!bad.open(storage, "/books/broken.epub"));

    std::string container = "<container><rootfiles><rootfile full-path=\"content.opf\"/></rootfiles></container>";
    std::string opf =
        "<package><metadata><dc:title>No Cover Book</dc:title></metadata>"
        "<manifest><item id=\"c1\" href=\"ch1.xhtml\"/></manifest>"
        "<spine><itemref idref=\"c1\"/></spine></package>";
    storage.writeFile("/books/nocover.epub", buildStoredZip({
        {"META-INF/container.xml", container},
        {"content.opf", opf},
        {"ch1.xhtml", "<p>Plain text only.</p>"},
    }));

    EpubReader nc;
    CHECK(nc.open(storage, "/books/nocover.epub"));
    CachedCover cov;
    CHECK(!CoverCache::ensureCover(storage, nc, cov));
}

TEST_CASE(reader_skips_images_and_keeps_distinct_marks) {
    MemStorage storage;
    storage.writeFile("/books/test.epub", buildStoredZip({
        {"META-INF/container.xml", R"(<container><rootfiles><rootfile full-path="content.opf"/></rootfiles></container>)"},
        {"content.opf", R"(<package><manifest><item id="i" href="i.xhtml"/><item id="a" href="a.xhtml"/><item id="b" href="b.xhtml"/></manifest><spine><itemref idref="i"/><itemref idref="a"/><itemref idref="i"/><itemref idref="b"/><itemref idref="i"/></spine></package>)"},
        {"i.xhtml", "<html><body><img src='cover.png'/></body></html>"},
        {"a.xhtml", "<html><body>First</body></html>"},
        {"b.xhtml", "<html><body>Second</body></html>"}
    }));
    AppContext ctx{};
    StateStore state;
    ctx.state = &state;
    ctx.platform.storage = &storage;
    ReaderApp reader;
    reader.onEnter(ctx, "/books/test.epub");
    CHECK(!reader.isInLibrary());
    CHECK_EQ(reader.currentProgress().spineIndex, 1);
    using E = hal::EventType;
    auto press = [&](E key) { reader.onEvent(ctx, {key}); };
    auto mark = [&] {
        press(E::MenuShort);
        for (int i = 0; i < 5; ++i) press(E::RockerDown);
        press(E::RockerPush);
        press(E::Exit);
    };
    mark();
    press(E::RockerDown);
    CHECK_EQ(reader.currentProgress().spineIndex, 3);
    mark();
    press(E::RockerDown);
    CHECK_EQ(reader.currentProgress().spineIndex, 3);
    press(E::RockerUp);
    CHECK_EQ(reader.currentProgress().spineIndex, 1);
    state.loadAll(storage);
    CHECK_EQ(state.getBookProgress("/books/test.epub").bookmarks.size(), 2u);
}

TEST_CASE(zip_decodes_raw_deflate_and_checks_declared_length) {
    // A raw DEFLATE stream for "Hello", including the final zero byte.
    auto archive = buildStoredZip({{"test", std::string("\xf3\x48\xcd\xc9\xc9\x07\x00", 7)}});
    const auto central = archive.find("PK\x01\x02");
    CHECK(central != std::string::npos);
    archive[8] = archive[central + 10] = 8;
    archive[22] = archive[central + 24] = 5;
    ZipReader reader;
    std::string out;
    CHECK(reader.openFromBuffer(archive));
    CHECK(reader.extractEntry("test", out));
    CHECK_EQ(out, "Hello");
    archive[22] = archive[central + 24] = 6;
    CHECK(reader.openFromBuffer(archive));
    CHECK(!reader.extractEntry("test", out));
    CHECK(out.empty());
}

TEST_CASE(epub_toc_parses_ncx_titles_and_reader_jumps_via_contents) {
    MemStorage storage;
    storage.writeFile("/books/toc.epub", buildStoredZip({
        {"META-INF/container.xml", R"(<container><rootfiles><rootfile full-path="OEBPS/content.opf"/></rootfiles></container>)"},
        {"OEBPS/content.opf",
         R"(<package><manifest>)"
         R"(<item id="ncx" href="toc.ncx" media-type="application/x-dtbncx+xml"/>)"
         R"(<item id="c1" href="ch1.xhtml"/><item id="c2" href="ch2.xhtml"/><item id="c3" href="ch3.xhtml"/>)"
         R"(</manifest><spine toc="ncx"><itemref idref="c1"/><itemref idref="c2"/><itemref idref="c3"/></spine></package>)"},
        {"OEBPS/toc.ncx",
         R"(<ncx><navMap>)"
         R"(<navPoint id="p1"><navLabel><text>Prologue</text></navLabel><content src="ch1.xhtml"/></navPoint>)"
         R"(<navPoint id="p2"><navLabel><text>The Storm</text></navLabel><content src="ch2.xhtml#sec1"/></navPoint>)"
         R"(<navPoint id="p3"><navLabel><text>Epilogue</text></navLabel><content src="ch3.xhtml"/></navPoint>)"
         R"(</navMap></ncx>)"},
        {"OEBPS/ch1.xhtml", "<html><body><p>Start.</p></body></html>"},
        {"OEBPS/ch2.xhtml", "<html><body><p>Middle.</p></body></html>"},
        {"OEBPS/ch3.xhtml", "<html><body><p>End.</p></body></html>"},
    }));

    EpubReader epub;
    CHECK(epub.open(storage, "/books/toc.epub"));
    CHECK_EQ(epub.toc().size(), 3u);
    CHECK_EQ(epub.toc()[0].title, std::string("Prologue"));
    CHECK_EQ(epub.toc()[1].title, std::string("The Storm"));
    CHECK_EQ(epub.toc()[2].title, std::string("Epilogue"));

    AppContext ctx{};
    StateStore state;
    ctx.state = &state;
    ctx.platform.storage = &storage;
    ReaderApp reader;
    reader.onEnter(ctx, "/books/toc.epub");
    CHECK_EQ(reader.currentProgress().spineIndex, 0);

    using E = hal::EventType;
    auto press = [&](E key) { reader.onEvent(ctx, {key}); };
    // Open drawer, move to item 6 (Contents), press Push
    press(E::MenuShort);
    for (int i = 0; i < 6; ++i) press(E::RockerDown);
    press(E::RockerPush);
    CHECK(reader.isInToc());
    CHECK(!reader.isDrawerOpen());

    // Select 3rd chapter (Epilogue) and jump
    press(E::RockerDown);
    press(E::RockerDown);
    press(E::RockerPush);
    CHECK(!reader.isInToc());
    CHECK_EQ(reader.currentProgress().spineIndex, 2);
}
