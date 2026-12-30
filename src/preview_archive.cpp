#include "preview.hpp"

#include <windows.h>
#include <objbase.h>
#include <shlwapi.h>
#include <wrl/client.h>
#include <xmllite.h>
#include <zlib.h>

#include <algorithm>
#include <string_view>
#include <utility>

namespace kaelo {
namespace {
using Bytes = std::vector<Byte>;
using Microsoft::WRL::ComPtr;
using std::string_view;
using std::wstring;
using std::wstring_view;
using std::to_wstring;

struct Issue {
    const wchar_t* message;
    bool limited = false;
};
constexpr Issue badDirectory{L"ZIP 中央目录不完整或偏移异常。"};
constexpr Issue badPart{L"文档内容损坏或校验失败。"};
constexpr Issue limit{L"文档超出安全预览限制。", true};

unsigned read16(const Byte* p) {
    return p[0] | (unsigned(p[1]) << 8);
}
unsigned read32(const Byte* p) {
    return read16(p) | (read16(p + 2) << 16);
}

struct Item {
    string_view name;
    unsigned flags, method, crc, packed, size;
    size_t local;
    bool encrypted() const { return (flags & 0x2041) != 0 || method == 99; }
};

struct Archive {
    std::vector<Item> items;
    size_t start = 0;
    bool encrypted = false;

    void directory(const Bytes& data) {
        // The EOCD comment must end exactly at EOF. Never trust an offset into
        // a partial file, even if it contains another ZIP's end signature.
        if (data.size() < 22) throw badDirectory;
        size_t end = data.size() - 22;
        const size_t first = end > 65535 ? end - 65535 : 0;
        const Byte* p = data.data();
        while (read32(p + end) != 0x06054b50 || end + 22 + read16(p + end + 20) != data.size()) {
            if (end == first) throw badDirectory;
            --end;
        }
        const auto count = read16(p + end + 10);
        start = read32(p + end + 16);
        const auto length = read32(p + end + 12);
        if (read32(p + end + 4) || read16(p + end + 8) != count || count == 0xffff ||
            start == 0xffffffff || length == 0xffffffff)
            throw Issue{L"暂不支持分卷或 ZIP64 目录。"};
        if (start > end || end - start != length || count > length / 46) throw badDirectory;
        items.reserve(count);
        size_t at = start;
        for (unsigned i = 0; i < count; ++i) {
            const Byte* entry = p + at;
            if (end - at < 46 || read32(entry) != 0x02014b50) throw badDirectory;
            const auto n = read16(entry + 28);
            const size_t span = 46 + n + read16(entry + 30) + read16(entry + 32);
            if (!n || span > end - at || read16(entry + 34)) throw badDirectory;
            Item item{{reinterpret_cast<const char*>(entry + 46), n}, read16(entry + 8),
                      read16(entry + 10), read32(entry + 16), read32(entry + 20),
                      read32(entry + 24), read32(entry + 42)};
            if (item.packed == 0xffffffff || item.size == 0xffffffff || item.local == 0xffffffff)
                throw Issue{L"暂不支持 ZIP64 条目。"};
            if (item.local > start || start - item.local < 30 || item.packed > start - item.local - 30)
                throw badDirectory;
            items.push_back(item);
            encrypted |= item.encrypted();
            at += span;
        }
        if (at != end) throw badDirectory;
    }
};

struct Text {
    wstring value;
    bool truncated = false;

    void add(wstring_view s, bool path = false) {
        if (truncated) return;
        for (wchar_t c : s) {
            if (value.size() == previewTextLimit) {
                if (value.back() >= 0xd800 && value.back() < 0xdc00) value.pop_back();
                truncated = true;
                break;
            }
            if ((c < 32 && (path || c != L'\n')) || (c >= 127 && c <= 159) ||
                (c >= 0x2028 && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069)) c = L' ';
            value += c;
        }
    }
    void line() {
        if (!value.empty() && value.back() != L'\n') add(L"\n");
    }
};

wstring displayName(const Item& item) {
    // UTF-8 is common even when the flag is absent. Use the local OEM code
    // page only for legacy unmarked names. These strings never reach file APIs.
    const auto name = item.name;
    wstring result(name.size(), 0);
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, name.data(), int(name.size()),
                                result.data(), int(result.size()));
    if (!n && !(item.flags & 0x800))
        n = MultiByteToWideChar(CP_OEMCP, 0, name.data(), int(name.size()), result.data(), int(result.size()));
    if (!n) return L"（名称编码无效）";
    result.resize(n);
    return result;
}

void listing(const Archive& archive, Preview& out, const wchar_t* reason) {
    Text text;
    if (archive.items.empty()) text.add(L"空压缩包");
    for (const auto& item : archive.items) {
        text.line();
        if (item.encrypted()) text.add(L"［加密］ ");
        text.add(displayName(item), true);
        if (item.name.back() != '/') text.add(L"    " + to_wstring(item.size) + L" B");
        if (text.truncated) break;
    }
    out.text = std::move(text.value);
    out.truncated |= text.truncated;
    out.message = reason;
    out.message += L"仅显示中央目录，共 " + to_wstring(archive.items.size()) + L" 项。";
}

struct Budget {
    size_t remaining = 8 * 1024 * 1024;
    unsigned nodes = 250000;
};

// Only read the canonical XML parts selected below. Check both ZIP headers,
// and require the decoder to consume exactly the declared stream and CRC.
Bytes unpack(const Bytes& data, size_t start, const Item& item, Budget& budget) {
    if (item.encrypted() || (item.method != 0 && item.method != 8))
        throw Issue{L"文档已加密或使用不支持的压缩方式。"};
    const Byte* p = data.data() + item.local;
    const auto n = read16(p + 26);
    const size_t at = item.local + 30 + n + read16(p + 28);
    if (read32(p) != 0x04034b50 || read16(p + 6) != item.flags || read16(p + 8) != item.method ||
        at > start || item.packed > start - at || n != item.name.size() ||
        string_view(reinterpret_cast<const char*>(p + 30), n) != item.name) throw badPart;
    // Streaming writers may put these three fields in a data descriptor.
    if (!(item.flags & 8) && (read32(p + 14) != item.crc || read32(p + 18) != item.packed ||
        read32(p + 22) != item.size)) throw badPart;
    if (!item.size || !item.packed) throw badPart;
    const auto cost = std::max(item.size, item.packed);
    if (cost > 4 * 1024 * 1024 || cost > budget.remaining ||
        item.size > 65536 + u64(item.packed) * 512) throw limit;
    budget.remaining -= cost;
    const Byte* src = data.data() + at;
    Bytes xml;
    if (item.method == 0) {
        if (item.size != item.packed) throw badPart;
        xml.assign(src, src + item.size);
    } else {
        xml.resize(item.size + 1); // one extra byte detects a false output size
        z_stream z{};
        z.next_in = const_cast<Byte*>(src);
        z.avail_in = item.packed;
        z.next_out = xml.data();
        z.avail_out = unsigned(xml.size());
        if (inflateInit2(&z, -MAX_WBITS) != Z_OK) throw badPart;
        const int status = inflate(&z, Z_FINISH);
        inflateEnd(&z);
        if (status != Z_STREAM_END || z.total_in != item.packed || z.total_out != item.size) throw badPart;
        xml.resize(item.size);
    }
    if (crc32(0, xml.data(), item.size) != item.crc) throw badPart;
    return xml;
}

wstring_view value(IXmlReader& reader) {
    const wchar_t* p = nullptr;
    UINT n = 0;
    if (reader.GetValue(&p, &n) != S_OK) throw badPart;
    return n ? wstring_view(p, n) : wstring_view{};
}

wstring attribute(IXmlReader& reader, const wchar_t* name) {
    const auto hr = reader.MoveToAttributeByName(name, nullptr);
    if (hr == S_FALSE) return {};
    if (hr != S_OK) throw badPart;
    const auto text = value(reader);
    if (text.size() > 16) throw badPart;
    wstring result(text);
    if (reader.MoveToElement() != S_OK) throw badPart;
    return result;
}

enum class Part { Word, Slide, Sheet, Shared };
constexpr wstring_view roots[] = {L"document", L"sld", L"worksheet", L"sst"};

struct Cell {
    wstring address, type, raw;

    void write(Text& dest, const std::vector<wstring>& strings) const {
        if (raw.empty()) return;
        wstring_view text = raw;
        if (type == L"s") {
            size_t index = 0;
            for (auto c : raw) {
                if (c < L'0' || c > L'9') throw badPart;
                index = index * 10 + c - L'0';
                if (index >= strings.size()) throw badPart;
            }
            text = strings[index];
        } else if (type == L"b") {
            text = raw == L"1" ? L"TRUE" : L"FALSE";
        }
        if (!dest.value.empty() && dest.value.back() != L'\n') dest.add(L"     ");
        if (!address.empty()) dest.add(address + L"  ");
        dest.add(text);
    }
};

// Stream text runs only. Ignore field instructions, formulas, macros, image
// references and external links. No relationship target is ever followed.
Text parseXml(const Bytes& xml, Part part, std::vector<wstring>& strings, Budget& budget) {
    ComPtr<IStream> stream;
    stream.Attach(SHCreateMemStream(xml.data(), UINT(xml.size())));
    ComPtr<IXmlReader> reader;
    if (!stream || FAILED(CreateXmlReader(IID_PPV_ARGS(reader.GetAddressOf()), nullptr)) ||
        FAILED(reader->SetProperty(XmlReaderProperty_DtdProcessing, DtdProcessing_Prohibit)) ||
        FAILED(reader->SetProperty(XmlReaderProperty_XmlResolver, 0)) ||
        FAILED(reader->SetProperty(XmlReaderProperty_MaxElementDepth, 64)) ||
        FAILED(reader->SetInput(stream.Get()))) throw badPart;

    Text text;
    Cell cell;
    bool root = false, capture = false, inside = false;
    const bool sheet = part == Part::Sheet, shared = part == Part::Shared;
    for (;;) {
        XmlNodeType node{};
        const auto hr = reader->Read(&node);
        if (hr == S_FALSE) break;
        if (hr != S_OK || node == XmlNodeType_DocumentType) throw badPart;
        if (!budget.nodes) throw limit;
        --budget.nodes;
        if (node == XmlNodeType_Text || node == XmlNodeType_CDATA || node == XmlNodeType_Whitespace) {
            if (capture) {
                const auto fragment = value(*reader.Get());
                if (sheet || shared) cell.raw.append(fragment);
                else text.add(fragment);
            }
            continue;
        }
        if (node != XmlNodeType_Element && node != XmlNodeType_EndElement) continue;
        const wchar_t* p = nullptr;
        UINT n = 0;
        if (reader->GetLocalName(&p, &n) != S_OK || !n) throw badPart;
        const wstring_view name(p, n);
        const bool start = node == XmlNodeType_Element;
        const bool empty = start && reader->IsEmptyElement();
        if (!root) {
            if (!start || name != roots[size_t(part)]) throw badPart;
            root = true;
        }
        if ((shared && name == L"si") || (sheet && name == L"c")) {
            if (start) {
                if (inside) throw badPart;
                inside = true;
                cell = {};
                if (sheet) {
                    cell.type = attribute(*reader.Get(), L"t");
                    cell.address = attribute(*reader.Get(), L"r");
                }
            }
            if (!start || empty) {
                if (shared) {
                    if (strings.size() >= 32768) throw limit;
                    strings.push_back(std::move(cell.raw));
                } else cell.write(text, strings);
                inside = false;
            }
        } else if (name == L"t" || (sheet && name == L"v")) {
            capture = start && !empty && (inside || (!sheet && !shared));
        } else if (sheet && name == L"row" && !start) text.line();
        else if (!sheet && !shared) {
            if ((name == L"p" && !start) || (start && (name == L"br" || name == L"cr"))) text.line();
            else if (start && name == L"tab") text.add(L"    ");
        }
    }
    if (!root) throw badPart;
    return text;
}

unsigned number(string_view path, string_view prefix) {
    if (path.size() <= prefix.size() + 4 || path.size() > prefix.size() + 10 ||
        path.substr(0, prefix.size()) != prefix || path.substr(path.size() - 4) != ".xml") return 0;
    unsigned n = 0;
    for (char c : path.substr(prefix.size(), path.size() - prefix.size() - 4)) {
        if (c < '0' || c > '9') return 0;
        n = n * 10 + c - '0';
    }
    return n;
}

bool office(const Archive& archive, const Bytes& data, Preview& out) {
    struct Page { unsigned index; const Item* item; };
    std::vector<Page> pages;
    const Item* shared = nullptr;
    Part part = Part::Word;
    for (const auto& item : archive.items) {
        if (item.name == "xl/sharedStrings.xml") {
            if (shared) throw badPart;
            shared = &item;
            continue;
        }
        const auto slide = number(item.name, "ppt/slides/slide");
        const auto sheet = number(item.name, "xl/worksheets/sheet");
        if (!slide && !sheet && item.name != "word/document.xml") continue;
        const auto kind = slide ? Part::Slide : sheet ? Part::Sheet : Part::Word;
        if (!pages.empty() && part != kind) throw badPart;
        part = kind;
        pages.push_back({slide + sheet, &item});
    }
    if (pages.empty()) return false;
    std::sort(pages.begin(), pages.end(), [](Page a, Page b){ return a.index < b.index; });
    for (size_t i = 1; i < pages.size(); ++i)
        if (pages[i].index == pages[i - 1].index) throw badPart;

    Budget budget;
    std::vector<wstring> strings;
    auto read = [&](const Item& item, Part kind) {
        return parseXml(unpack(data, archive.start, item, budget), kind, strings, budget);
    };
    if (part == Part::Sheet && shared) read(*shared, Part::Shared);
    Text text;
    for (size_t i = 0; i < pages.size() && !text.truncated; ++i) {
        if (i >= 24) { text.truncated = true; break; }
        const auto page = pages[i];
        Text body = read(*page.item, part);
        if (body.value.empty()) continue;
        if (part != Part::Word) {
            if (!text.value.empty()) text.add(L"\n");
            text.add(part == Part::Slide ? L"幻灯片 " : L"工作表 ");
            text.add(to_wstring(page.index) + L"\n");
        }
        text.add(body.value);
        text.truncated |= body.truncated;
    }
    while (!text.value.empty() && text.value.back() == L'\n') text.value.pop_back();
    if (text.value.find_first_not_of(L" \n") == wstring::npos)
        throw Issue{L"未找到可预览的正文。", text.truncated};
    out.format = part == Part::Word ? L"DOCX" : part == Part::Slide ? L"PPTX" : L"XLSX";
    out.message = part == Part::Word ? L"仅预览正文文字，不含图片和排版。" :
                  part == Part::Slide ? L"按幻灯片文件编号显示文字，不含图片和动画。" :
                  L"按工作表文件编号显示原始值，不计算公式。";
    out.text = std::move(text.value);
    out.truncated = text.truncated;
    return true;
}
} // namespace

void previewArchive(const File& file, const std::vector<Byte>& data, Preview& out) {
    out.format = L"ZIP";
    out.kind = PreviewKind::Binary;
    out.text.clear();
    out.truncated = data.size() < file.size || data.size() > previewInputLimit;
    if (data.size() != file.size || out.truncated) {
        out.message = L"未读到完整压缩包，无法定位中央目录。";
        return;
    }
    Archive archive;
    try {
        archive.directory(data);
    } catch (const Issue& error) {
        out.message = error.message;
        out.malformed = error.message == badDirectory.message;
        return;
    }
    out.kind = PreviewKind::Archive;
    if (archive.encrypted) return listing(archive, out, L"含加密条目。");
    try {
        if (office(archive, data, out)) return;
    } catch (const Issue& error) {
        out.truncated = error.limited;
        out.malformed = error.message == badPart.message;
        return listing(archive, out, error.message);
    }
    listing(archive, out, L"");
}
} // namespace kaelo
