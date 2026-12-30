#include "preview.hpp"

#include <windows.h>
#include <objbase.h>
#include <zlib.h>

#include <iostream>

namespace {
using namespace kaelo;
using Bytes = std::vector<kaelo::Byte>;
using std::string;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

struct Entry {
    string name, text;
    unsigned method = 0, flags = 0x800;
};

Bytes packed(const Entry& e) {
    Bytes data(e.text.begin(), e.text.end());
    if (e.method != 8) return data;
    z_stream z{};
    require(deflateInit2(&z, 6, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) == Z_OK, "deflate init");
    Bytes result(deflateBound(&z, uLong(data.size())));
    z.next_in = data.data();
    z.avail_in = uInt(data.size());
    z.next_out = result.data();
    z.avail_out = uInt(result.size());
    const auto status = deflate(&z, Z_FINISH);
    deflateEnd(&z);
    require(status == Z_STREAM_END, "deflate fixture");
    result.resize(z.total_out);
    return result;
}

void put(Bytes& data, size_t at, size_t value, unsigned width = 4) {
    for (unsigned i = 0; i < width; ++i) data.at(at + i) = kaelo::Byte(value >> (i * 8));
}

Bytes makeZip(const std::vector<Entry>& entries, const string& comment = {}) {
    Bytes data, central;
    for (const auto& entry : entries) {
        const auto payload = packed(entry);
        const auto crc = crc32(0, reinterpret_cast<const Bytef*>(entry.text.data()), uInt(entry.text.size()));
        const auto offset = data.size();
        auto sizes = [&](Bytes& target, size_t pos) {
            put(target, pos, crc);
            put(target, pos + 4, payload.size());
            put(target, pos + 8, entry.text.size());
        };
        for (bool directory : {false, true}) {
            auto& target = directory ? central : data;
            const auto at = target.size();
            target.resize(at + (directory ? 46 : 30));
            put(target, at, directory ? 0x02014b50 : 0x04034b50);
            if (directory) {
                put(target, at + 4, 20, 2);
                put(target, at + 42, offset);
            }
            const auto version = at + (directory ? 6 : 4);
            put(target, version, 20, 2);
            put(target, version + 2, entry.flags, 2);
            put(target, version + 4, entry.method, 2);
            if (directory || !(entry.flags & 8)) sizes(target, version + 10);
            put(target, version + 22, entry.name.size(), 2);
            target.insert(target.end(), entry.name.begin(), entry.name.end());
        }
        data.insert(data.end(), payload.begin(), payload.end());
        if (entry.flags & 8) {
            const auto at = data.size();
            data.resize(at + 16);
            put(data, at, 0x08074b50);
            sizes(data, at + 4);
        }
    }
    const auto start = data.size();
    data.insert(data.end(), central.begin(), central.end());
    const auto end = data.size();
    data.resize(end + 22);
    put(data, end, 0x06054b50);
    put(data, end + 8, entries.size(), 2);
    put(data, end + 10, entries.size(), 2);
    put(data, end + 12, central.size());
    put(data, end + 16, start);
    put(data, end + 20, comment.size(), 2);
    data.insert(data.end(), comment.begin(), comment.end());
    return data;
}

Preview view(const Bytes& data, size_t missing = 0) {
    Preview result;
    File file;
    file.name = L"sample.bin";
    file.size = data.size() + missing;
    previewArchive(file, data, result);
    require(result.text.size() <= previewTextLimit, "preview length");
    return result;
}

void run() {
    auto zip = makeZip({{"资料/", ""}, {"资料/测试.txt", "abc"}, {"../path\nspoof.txt", ""}}, "comment");
    auto p = view(zip);
    require(p.kind == PreviewKind::Archive && p.format == L"ZIP" &&
            p.text.find(L"资料/测试.txt    3 B") != std::wstring::npos &&
            p.text.find(L"../path spoof.txt") != std::wstring::npos, "UTF-8 names and controls");
    require(view(makeZip({})).kind == PreviewKind::Archive, "empty directory");
    require(view(makeZip({{string(17000, 'x'), ""}})).truncated, "directory length");
    require(view(zip, 1).kind == PreviewKind::Binary && view(zip, 1).truncated, "partial ZIP");
    zip.pop_back();
    require(view(zip).text.empty(), "truncated EOCD comment");
    zip = makeZip({{"bad", ""}});
    put(zip, zip.size() - 6, 0xfffffffe);
    require(view(zip).kind == PreviewKind::Binary, "hostile central offset");
    zip = makeZip({{"bad", ""}});
    put(zip, 33 + 42, 0xfffffffe);
    require(view(zip).kind == PreviewKind::Binary, "hostile local offset");

    const string doc = "word/document.xml";
    const string word =
        "<w:document xmlns:w='urn:word'><w:body><w:p><w:r><w:t>第一段 &amp; </w:t>"
        "<w:t>内容</w:t></w:r></w:p><w:p><w:t>第二段</w:t></w:p></w:body></w:document>";
    p = view(makeZip({{"[Content_Types].xml", "<Types/>"}, {doc, word, 8, 0x808}}));
    require(p.kind == PreviewKind::Archive && p.format == L"DOCX" &&
            p.text == L"第一段 & 内容\n第二段", "deflate + descriptor, Word paragraphs and entities");

    p = view(makeZip({
        {"xl/worksheets/sheet1.xml",
         "<worksheet><sheetData><row><c r='A1' t='s'><v>0</v></c>"
         "<c r='C1'><f>DoNotUse</f><v>42</v></c></row><row>"
         "<c r='A2' t='inlineStr'><is><t>示例</t></is></c></row></sheetData></worksheet>", 8},
        {"xl/sharedStrings.xml", "<sst><si><r><t>共享</t></r><r><t>文字</t></r></si></sst>"}}));
    require(p.format == L"XLSX" && p.text.find(L"A1  共享文字") != std::wstring::npos &&
            p.text.find(L"C1  42\nA2  示例") != std::wstring::npos &&
            p.text.find(L"DoNotUse") == std::wstring::npos, "XLSX rich strings, sparse rows and cached values");

    p = view(makeZip({
        {"ppt/slides/slide10.xml", "<sld><p><t>末页</t></p></sld>"},
        {"ppt/slides/slide2.xml", "<sld xmlns:a='urn:drawing'><a:p><a:t>首页</a:t></a:p></sld>", 8}}));
    require(p.format == L"PPTX" && p.text.find(L"首页") < p.text.find(L"末页") &&
            p.text.find(L"末页") != std::wstring::npos, "slide numbering");
    auto onlyDirectory = [&](const Bytes& bytes, const char* message) {
        auto result = view(bytes);
        require(result.kind == PreviewKind::Archive && result.format == L"ZIP" &&
                result.text.find(L"word/document.xml") != std::wstring::npos &&
                result.text.find(L"第一段") == std::wstring::npos && !result.message.empty(), message);
    };
    onlyDirectory(makeZip({{doc, word, 0, 1}}), "encrypted");
    onlyDirectory(makeZip({{doc, word, 12}}), "unsupported method");
    onlyDirectory(makeZip({{doc, word}, {doc, word}}), "duplicate parts");
    onlyDirectory(makeZip({{doc, "<document><t>第一段</t>"}}), "malformed XML");
    onlyDirectory(makeZip({{doc, "<!DOCTYPE document [<!ENTITY x '第一段'>]>"
                                "<document><t>&x;</t></document>"}}), "DTD prohibited");
    zip = makeZip({{doc, word}});
    zip[30 + doc.size() + 15] ^= 1;
    onlyDirectory(zip, "bad CRC");
    zip = makeZip({{doc, word, 8}});
    const auto start = zip.size() - 22 - 46 - doc.size();
    put(zip, 22, 1);
    put(zip, start + 24, 1);
    onlyDirectory(zip, "false DEFLATE output size");
    put(zip, 22, 0x40000000);
    put(zip, start + 24, 0x40000000);
    onlyDirectory(zip, "expansion limit");
    require(view(zip).truncated, "limited content marked");
    p = view(makeZip({{doc, "<document><t>" + string(previewTextLimit - 1, 'x') +
                              "\xF0\x9F\x93\x81</t></document>", 8}}));
    require(p.format == L"DOCX" && p.truncated && p.text.size() == previewTextLimit - 1 &&
            p.text.back() == L'x', "no split UTF-16 pair");
}
} // namespace

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    int result = 0;
    try { run(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
