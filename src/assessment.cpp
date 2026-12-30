#include "assessment.hpp"

#include <zlib.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <string_view>

namespace kaelo {
namespace {
constexpr unsigned block = 4096;
constexpr std::array<Byte,3*block> blank{};
static_assert(block * 3 <= 65535);
enum class Format { Other, Png, Jpeg, Gif, Bmp, Tiff, Webp, Wave, Pdf, Zip, Ole, Office, Mp4, Rar, SevenZip };

Format expected(std::wstring_view name) {
    const auto dot = name.rfind(L'.');
    if (dot == name.npos || name.size() - dot > 6) return Format::Other;
    name.remove_prefix(dot + 1);
    wchar_t lower[5];
    for (size_t i = 0; i < name.size(); ++i) {
        const auto c = name[i];
        lower[i] = c >= L'A' && c <= L'Z' ? wchar_t(c + 32) : c;
    }
    const std::wstring_view ext(lower, name.size());
    if (ext == L"png") return Format::Png;
    if (ext == L"jpg" || ext == L"jpeg" || ext == L"jpe" || ext == L"jfif") return Format::Jpeg;
    if (ext == L"gif") return Format::Gif;
    if (ext == L"bmp") return Format::Bmp;
    if (ext == L"tif" || ext == L"tiff") return Format::Tiff;
    if (ext == L"webp") return Format::Webp;
    if (ext == L"wav" || ext == L"wave") return Format::Wave;
    if (ext == L"pdf") return Format::Pdf;
    if (ext == L"zip" || ext == L"epub" || ext == L"apk") return Format::Zip;
    if (ext == L"docx" || ext == L"xlsx" || ext == L"pptx" ||
        ext == L"docm" || ext == L"xlsm" || ext == L"pptm") return Format::Office;
    if (ext == L"doc" || ext == L"xls" || ext == L"ppt" || ext == L"msi") return Format::Ole;
    if (ext == L"mp4" || ext == L"m4v" || ext == L"m4a" || ext == L"mov" ||
        ext == L"heif" || ext == L"heic" || ext == L"avif") return Format::Mp4;
    if (ext == L"7z") return Format::SevenZip;
    if (ext == L"rar") return Format::Rar;
    return Format::Other;
}

// Only contiguous bytes from logical offset zero are available to this parser.
// Never concatenate separated samples when checking an end marker.
struct Header {
    std::string_view data;
    u64 size;
    bool complete;

    template<size_t N>
    bool has(const char (&magic)[N], size_t at = 0) const {
        return at <= data.size() && N-1 <= data.size()-at && !std::memcmp(data.data()+at, magic, N-1);
    }
    template<size_t N>
    bool ending(const char (&magic)[N], size_t start) const {
        // Valid files can carry a comment, padding or another object after the marker.
        return !complete || data.find(std::string_view(magic, N-1), start) != data.npos;
    }
    u64 number(size_t at, unsigned count = 4, bool big = false) const {
        u64 value = 0;
        for (unsigned i = 0; i < count; ++i)
            value = (value << 8) | Byte(data[at + (big ? i : count-1-i)]);
        return value;
    }
    Format signature() const {
        if (has("\x89PNG\r\n\x1a\n")) return Format::Png;
        if (has("\xff\xd8\xff")) return Format::Jpeg;
        if (has("GIF87a") || has("GIF89a")) return Format::Gif;
        if (has("BM")) return Format::Bmp;
        if (has("II*\0") || has("MM\0*") || has("II+\0") || has("MM\0+")) return Format::Tiff;
        if (has("RIFF") && has("WEBP",8)) return Format::Webp;
        if ((has("RIFF") || has("RF64") || has("BW64") || has("RIFX")) && has("WAVE",8)) return Format::Wave;
        if (has("PK\x03\x04") || has("PK\x05\x06") || has("PK\x06\x06") || has("PK\x07\x08")) return Format::Zip;
        if (has("\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1")) return Format::Ole;
        if (has("ftyp",4) || has("moov",4) || has("mdat",4) || has("wide",4) ||
            has("free",4) || has("skip",4)) return Format::Mp4;
        if (has("7z\xbc\xaf\x27\x1c")) return Format::SevenZip;
        if (has("Rar!\x1a\x07")) return Format::Rar;
        if (data.substr(0,1028).find("%PDF-") < 1024) return Format::Pdf;
        return Format::Other;
    }

    bool consistent(Format format) const {
        switch (format) {
        case Format::Png:
            return size >= 45 && has("\0\0\0\rIHDR",8) &&
                   number(16) && number(20) && ending("\0\0\0\0IEND\xae\x42\x60\x82",33);
        case Format::Jpeg:
            return size >= 4 && data[3] != 0 && ending("\xff\xd9",2);
        case Format::Gif:
            return size >= 14 && number(6,2) && number(8,2) && ending(";",13);
        case Format::Bmp:
            return size >= 26 && number(2) <= size && number(14) >= 12 &&
                   number(10) >= 14 + number(14) && number(10) <= size;
        case Format::Tiff: {
            const bool big = data[0] == 'M';
            const bool wide = number(2,2,big) == 43;
            const unsigned start = wide ? 16 : 8;
            if (size < start || (wide && number(4,2,big) != 8)) return false;
            const u64 offset = number(start/2,start/2,big);
            return offset >= start && offset < size;
        }
        case Format::Wave:
            if (has("RF64") || has("BW64")) return size >= 48;
            return size >= 36 && number(4,4,has("RIFX")) <= size-8;
        case Format::Webp:
            return size >= 20 && number(4) >= 12 && number(4) <= size-8 && number(16) <= number(4)-12;
        case Format::Zip:
            if (has("PK\x07\x08")) return true; // Multi-volume archive.
            if (size < 22) return false;
            if (has("PK\x03\x04") && (size < 30 || 30 + number(26,2) + number(28,2) > size)) return false;
            return ending("PK\x05\x06",0);
        case Format::Ole:
            return size >= 512 && has("\xfe\xff",28) && (number(30,2) == 9 || number(30,2) == 12);
        case Format::Mp4: {
            u64 box = number(0,4,true);
            if (!box) return true; // Box extends to EOF.
            unsigned minimum = has("ftyp",4) ? 16 : 8;
            if (box == 1) {
                if (size < 16) return false;
                box = number(8,8,true);
                minimum += 8;
            }
            return box >= minimum && box <= size;
        }
        case Format::Pdf: {
            const auto pos = data.find("%PDF-");
            return pos + 8 <= data.size() && data[pos+6] == '.' && ending("%%EOF",pos+8);
        }
        case Format::SevenZip: return size >= 32;
        case Format::Rar: return size >= 7;
        default: return true;
        }
    }
};

void classify(Assessment& out, const File& file, const Byte* bytes) {
    if (out.zeroParts == out.parts) {
        out.health = Health::Zero;
        return;
    }
    const Header head{{reinterpret_cast<const char*>(bytes), out.complete ? out.sampled : block},
                       file.size, out.complete};
    const auto want = expected(file.name), got = head.signature();
    // Password-protected OOXML uses an OLE container. Older Word and Excel
    // can also open RTF, XML and text exports with legacy extensions.
    const bool office = want == Format::Office && (got == Format::Zip || got == Format::Ole);
    const bool flexible = (want == Format::Ole && got == Format::Other && !(out.zeroParts & 1)) ||
                          (want == Format::Zip && head.has("MZ"));
    if (want != Format::Other && want != got && !office && !flexible) {
        out.health = Health::Suspect;
        out.issue = Issue::Header;
    } else if (got == Format::Other) {
        out.health = Health::Data;
    } else if (!head.consistent(got)) {
        if (want == Format::Other && (got == Format::Bmp || got == Format::Mp4 || got == Format::Pdf)) {
            out.health = Health::Data; // Weak signature inside arbitrary text or binary data.
            return;
        }
        out.health = Health::Suspect;
        out.issue = Issue::Structure;
    } else if (!out.complete && (out.zeroParts & 4) &&
               (got == Format::Png || got == Format::Jpeg || got == Format::Gif ||
                got == Format::Pdf || got == Format::Zip)) {
        out.health = Health::Data;
        out.issue = Issue::BlankTail;
    } else {
        out.health = Health::Matched;
    }
}
} // namespace

Assessment assessFile(Reader& input, const File& file, const std::function<bool()>& cancelled,
                      const std::vector<Byte>* prefix) {
    auto stopped = [&]{ return cancelled && cancelled(); };
    if (stopped()) return {};
    Assessment out;
    if (!file.size) {
        out.issue = Issue::Empty;
        return out;
    }
    out.health = Health::ReadError;
    try {
        const u64 capacity = input.size();
        u64 remaining = file.size;
        out.issue = Issue::Extents;
        if (remaining > capacity) return out;
        size_t index = 0;
        for (auto e : file.extents) {
            if ((index++ % 256 == 0) && stopped()) return {};
            if (!remaining || !e.length || e.offset > capacity || e.length > capacity - e.offset) return out;
            remaining -= std::min(remaining, e.length);
        }
        if (remaining) return out;
        out.issue = Issue::None;

        struct Window { u64 start; unsigned length; Byte bit; };
        const auto head = unsigned(std::min<u64>(file.size,block));
        const auto tail = unsigned(std::min<u64>(file.size-head,block));
        const auto mid = unsigned(std::min<u64>(file.size-head-tail,block));
        const Window windows[] = {{0,head,1}, {(file.size-mid)/2,mid,2}, {file.size-tail,tail,4}};
        std::array<Byte, 3*block> bytes;
        auto extent = file.extents.begin();
        u64 logical = 0;
        for (const auto& w : windows) {
            if (!w.length) continue;
            const auto first = bytes.data() + out.sampled;
            u64 pos = w.start;
            unsigned left = w.length;
            if (prefix && pos < prefix->size()) {
                const auto used = unsigned(std::min<u64>(left, prefix->size()-pos));
                std::memcpy(first, prefix->data()+pos, used);
                pos += used;
                left -= used;
                out.sampled += static_cast<unsigned short>(used);
            }
            while (left) {
                if (stopped()) return {};
                if (pos-logical >= extent->length) {
                    logical += extent->length;
                    ++extent;
                    continue;
                }
                const auto within = pos-logical;
                const auto n = unsigned(std::min<u64>(left, extent->length-within));
                if (!input.read(extent->offset+within, bytes.data()+out.sampled, n))
                    return stopped() ? Assessment{} : out;
                out.sampled += static_cast<unsigned short>(n);
                pos += n;
                left -= n;
            }
            out.parts |= w.bit;
            if (!std::memcmp(first,blank.data(),w.length)) out.zeroParts |= w.bit;
        }
        if (stopped()) return {};
        out.complete = file.size == out.sampled;
        // Only reuse the CRC after comparing every sampled byte. A recheck
        // must always read the source again, even for previously empty data.
        static const auto blankCrc = crc32(0,blank.data(),unsigned(blank.size()));
        out.sampleCrc = out.zeroParts==out.parts && out.sampled==blank.size()
            ? blankCrc : crc32(0, bytes.data(), out.sampled);
        // Bytes already in memory may contradict an all-zero sample. Do not
        // perform additional disk reads or count the same bytes twice.
        if (!out.complete && out.zeroParts == out.parts && prefix) {
            const size_t end = size_t(std::min<u64>(file.size, prefix->size()));
            for (size_t at = block; at < end;) {
                if (stopped()) return {};
                const auto n = std::min<size_t>(end-at, blank.size());
                if (std::memcmp(prefix->data()+at,blank.data(),n)) {
                    out.health = Health::Data;
                    out.issue = Issue::OutsideSample;
                    return out;
                }
                at += n;
            }
        }
        classify(out, file, bytes.data());
        return out;
    } catch (...) {
        // A failing device should not discard assessments of other files.
        return stopped() ? Assessment{} : out;
    }
}

void noteDamage(Assessment& a) {
    if (a.health == Health::Matched || a.health == Health::Data) {
        a.health = Health::Suspect;
        a.issue = Issue::Decode;
    }
}

std::wstring healthName(Health state) {
    switch (state) {
    case Health::Previewable: return L"可预览";
    case Health::Matched: return L"特征吻合";
    case Health::Data: return L"有数据";
    case Health::Suspect: return L"疑似损坏";
    case Health::Zero: return L"疑似清除";
    case Health::ReadError: return L"读取失败";
    default: return L"未检测";
    }
}

std::wstring assessmentReason(const Assessment& a) {
    switch (a.health) {
    case Health::Previewable: return L"已成功生成预览，其他内容仍可能不完整。";
    case Health::Matched: return L"文件头符合已知格式，仍需打开副本核对内容。";
    case Health::Data:
        if (a.issue == Issue::OutsideSample) return L"采样区域均为零，但已读取的其他区域含有数据。";
        if (a.issue == Issue::BlankTail)
            return a.zeroParts & 2 ? L"文件头符合格式特征，但中部和尾部采样全为零，无法确认内容是否完整。"
                                  : L"文件头符合格式特征，但尾部采样全为零，无法确认内容是否完整。";
        return a.zeroParts ? L"部分区域全为零，其他区域仍有数据。无法据此判断文件是否完整。"
                           : L"读到非零数据，缺少可核对的格式特征。";
    case Health::Zero:
        return a.complete ? L"整个文件均为零，内容可能已被清除，也可能原本就是空白数据。"
                          : L"头部、中部和尾部采样均为零，未检测的区域仍可能有数据。";
    case Health::Suspect:
        if (a.issue == Issue::Decode) return L"解码时发现格式错误，部分内容可能已损坏。";
        if (a.issue == Issue::Structure) return L"文件结构与格式特征不符，可能存在截断或覆盖。";
        if (a.zeroParts & 1) return L"文件头全为零，缺少预期的格式标记，其他区域仍有数据。";
        return L"文件头与扩展名不符，可能被覆盖，也可能是扩展名有误。";
    case Health::ReadError:
        return a.issue == Issue::Extents ? L"文件数据段越界或不完整，无法读取。"
                                        : L"未能读完采样区域，暂时无法判断内容。";
    default: return a.issue == Issue::Empty ? L"文件长度为零，没有可检测的内容。" : L"尚未检测文件内容。";
    }
}
}
