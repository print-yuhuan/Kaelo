#include "scan.hpp"

#include <algorithm>
#include <cstring>
#include <limits>
#include <utility>
#if defined(_M_X64)
#include <intrin.h>
#include <emmintrin.h>
#endif

namespace kaelo {
namespace {
constexpr u64 none = std::numeric_limits<u64>::max();
constexpr u64 MiB = 1024 * 1024;
constexpr size_t lookahead = 80;  // longest probe: 46-byte ZIP header + OOXML name

unsigned le16(const Byte* p) { return p[0] | (unsigned(p[1]) << 8); }
unsigned be16(const Byte* p) { return (unsigned(p[0]) << 8) | p[1]; }
unsigned le32(const Byte* p) { return le16(p) | (le16(p + 2) << 16); }
unsigned be32(const Byte* p) { return (be16(p) << 16) | be16(p + 2); }

template<size_t N>
bool match(const Byte* p, const char (&signature)[N]) {
    return std::memcmp(p, signature, N - 1) == 0;
}

struct Cursor {
    u64 start = none, next = none;
};

struct Jpeg : Cursor {
    bool frame = false, scan = false, entropy = false;
};

struct Png : Cursor {
    bool data = false;
};

struct Gif : Cursor {
    enum Part { Block, Lzw, SubBlocks } part = Block;
    bool image = false;
    static unsigned palette(Byte flags) {
        return (flags & 128) ? (6u << (flags & 7)) : 0;
    }
};

struct Riff : Cursor {
    u64 end = 0;
    bool wave = false, format = false, data = false;
};

struct Directory : Cursor {
    unsigned entries = 0, lastOffset = 0;
    bool types = false;
    const wchar_t* office = nullptr;
};

// A single forward pass. A cursor waits for a chunk boundary without buffering
// its payload or seeking ahead on the device. Broken candidates cannot force
// repeated reads of the same region. Offsets always refer to the original input.
class Carver {
    const Hooks& hooks;
    const u64 total;
    Jpeg jpg;
    Png png;
    Gif gif;
    Riff riff;
    Directory directory;
    u64 pdf = none, local = none;

    void emit(u64 start, u64 end, const wchar_t* ext) const {
        if (end <= start || end > total) return;
        File file;
        file.name = L"Kaelo_" + std::to_wstring(start) + L"." + ext;
        file.size = end - start;
        file.origin = Origin::Signature;
        file.extents.push_back({start, file.size});
        file.note = L"按文件结构识别，假定数据连续。可能包含现有文件，内容完整性待核对。";
        hooks.found(std::move(file));
    }

    void jpegMarker(u64 pos, const Byte* p) {
        const unsigned code = p[1];
        // APPn and other length-coded segments can contain an EXIF thumbnail.
        if (jpg.next != none && pos < jpg.next) return;
        if (code == 0xd8 && p[2] == 0xff) {
            jpg = {};
            jpg.start = pos;
            jpg.next = pos + 2;
            return;
        }
        if (jpg.start == none) return;
        if ((jpg.next != pos && !jpg.entropy) || pos - jpg.start > 512 * MiB) {
            jpg = {};
            return;
        }
        if (code == 0xff) { jpg.next = pos + 1; return; }
        if (jpg.entropy && (!code || (code >= 0xd0 && code <= 0xd7))) return;
        if (code == 0xd9) {
            if (jpg.scan) emit(jpg.start, pos + 2, L"jpg");
            jpg = {};
            return;
        }
        jpg.entropy = false;
        const unsigned length = be16(p + 2);
        if (code < 0xc0 || code == 0xd8 || length < 2 || length + 2 > total - pos) {
            jpg = {};
            return;
        }
        if (code < 0xd0 && code != 0xc4 && code != 0xc8 && code != 0xcc) {
            if (length != 8u + 3u * p[9] || !p[9] || !be16(p + 5) || !be16(p + 7)) {
                jpg = {};
                return;
            }
            jpg.frame = true;
        }
        if (code == 0xda) {
            if (!jpg.frame || !p[4] || length != 6u + 2u * p[4]) { jpg = {}; return; }
            jpg.scan = jpg.entropy = true;
        }
        jpg.next = pos + length + 2;
    }

    void pngChunk(u64 pos, const Byte* p) {
        const u64 len = be32(p);
        if (pos - png.start > 1024 * MiB || len + 12 > total - pos || len > 0x7fffffff) {
            png = {};
            return;
        }
        for (int i = 4; i < 8; ++i) {
            const int c = p[i] | 32;
            if (c < 'a' || c > 'z') { png = {}; return; }
        }
        if (match(p + 4, "IEND")) {
            if (!len && png.data && be32(p + 8) == 0xae426082u)
                emit(png.start, pos + 12, L"png");
            png = {};
            return;
        }
        if (match(p + 4, "IDAT")) png.data |= len != 0;
        else if (!(p[4] & 32) && !match(p + 4, "PLTE")) { png = {}; return; }
        png.next = pos + len + 12;
    }

    void gifBlock(u64 pos, const Byte* p) {
        if (pos - gif.start > 512 * MiB) { gif = {}; return; }
        if (gif.part == Gif::Lzw) {
            if (*p < 2 || *p > 8 || p[1] == 0) { gif = {}; return; }
            gif.image = true;
            gif.part = Gif::SubBlocks;
            gif.next = pos + 1;
        } else if (gif.part == Gif::SubBlocks) {
            if (!*p) gif.part = Gif::Block;
            gif.next = pos + *p + 1;
        } else if (*p == 0x21) {
            gif.part = Gif::SubBlocks;
            gif.next = pos + 2;
        } else if (*p == 0x2c && le16(p + 5) && le16(p + 7)) {
            gif.part = Gif::Lzw;
            gif.next = pos + 10 + Gif::palette(p[9]);
        } else {
            if (*p == 0x3b && gif.image) emit(gif.start, pos + 1, L"gif");
            gif = {};
        }
    }

    void riffChunk(u64 pos, const Byte* p) {
        const u64 len = le32(p + 4);
        if (len + 8 > riff.end - pos) { riff = {}; return; }
        if (riff.wave) {
            if (match(p, "fmt ") && len >= 16 && le16(p + 8) && le16(p + 10) && le32(p + 12))
                riff.format = true;
            if (match(p, "data") && len && riff.format) riff.data = true;
        } else {
            if (match(p, "VP8X") && len == 10) riff.format = true;
            if ((match(p, "VP8 ") && len >= 10 && match(p + 11, "\x9d\x01\x2a")) ||
                (match(p, "VP8L") && len >= 5 && p[8] == 0x2f) ||
                (match(p, "ANMF") && len > 16 && riff.format)) riff.data = true;
        }
        riff.next = pos + len + 8;
        if (riff.next < riff.end) riff.next += len & 1;
        if (riff.next == riff.end) {
            if (riff.data) emit(riff.start, riff.end, riff.wave ? L"wav" : L"webp");
            riff = {};
        }
    }

    void pdfTrailer(u64 pos, const Byte* p) {
        // Ignore literal %%EOF strings inside streams. Recover the first complete
        // revision of incrementally saved documents, without following references.
        auto space = [](Byte c) { return c == ' ' || c == '\t' || c == '\n' || c == '\r'; };
        size_t i = 9;
        if (!space(p[i])) return;
        while (i < 24 && space(p[i])) ++i;
        u64 offset = 0;
        while (i < 40 && p[i] >= '0' && p[i] <= '9') {
            offset = 10 * offset + (p[i++] - '0');
            if (offset >= pos - pdf) return;
        }
        if (!offset || !space(p[i]) || pos - pdf > 4096 * MiB) return;
        while (i < 56 && space(p[i])) ++i;
        if (!match(p + i, "%%EOF")) return;
        i += 5;
        if (p[i] == '\r') ++i;
        if (p[i] == '\n') ++i;
        emit(pdf, pos + i, L"pdf");
        pdf = none;
    }

    void zipRecord(u64 pos, const Byte* p) {
        if (le16(p + 2) == 0x0403 && le16(p + 26)) {
            local = pos;
            return;
        }
        if (le16(p + 2) == 0x0201) {
            if (pos != directory.next) {
                directory = {};
                directory.start = pos;
            }
            const unsigned n = le16(p + 28);
            const unsigned length = 46 + n + le16(p + 30) + le16(p + 32);
            if (!n || le16(p + 34) || length > total - pos || ++directory.entries >= 65535) {
                directory = {};
                return;
            }
            directory.next = pos + length;
            directory.lastOffset = std::max(directory.lastOffset, le32(p + 42));
            const Byte* name = p + 46;
            if (n == 19 && match(name, "[Content_Types].xml")) directory.types = true;
            if (n == 17 && match(name, "word/document.xml")) directory.office = L"docx";
            if (n == 15 && match(name, "xl/workbook.xml")) directory.office = L"xlsx";
            if (n == 20 && match(name, "ppt/presentation.xml")) directory.office = L"pptx";
            return;
        }
        if (le16(p + 2) != 0x0605 || directory.next != pos) return;
        // Cross-check the central directory, EOCD and the last local header.
        // This also handles entries written using trailing data descriptors.
        const u64 relative = le32(p + 16);
        if (!le32(p + 4) && directory.entries == le16(p + 8) && directory.entries == le16(p + 10)
            && pos - directory.start == le32(p + 12) && relative <= directory.start
            && directory.lastOffset < relative && local == directory.start - relative + directory.lastOffset
            && 22u + le16(p + 20) <= total - pos) {
            const auto ext = directory.types && directory.office ? directory.office : L"zip";
            emit(directory.start - relative, pos + 22 + le16(p + 20), ext);
        }
        directory = {};
    }

    u64 nextChunk() const { return std::min({png.next, gif.next, riff.next}); }

#if defined(_M_X64)
    // SSE2 is part of the x64 baseline. Test the first two bytes at every
    // alignment, including byte 15 (the reader retains lookahead). All JPEG
    // markers are interesting, including those inside an open image.
    unsigned candidates(const Byte* p) const {
        const auto a = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
        if (_mm_movemask_epi8(_mm_cmpeq_epi8(a, _mm_setzero_si128())) == 0xffff) return 0;
        const auto b = _mm_loadu_si128(reinterpret_cast<const __m128i*>(p+1));
        const auto first = [a](char c){ return _mm_cmpeq_epi8(a, _mm_set1_epi8(c)); };
        const auto second = [b](char c){ return _mm_cmpeq_epi8(b, _mm_set1_epi8(c)); };
        const auto gifRiff = _mm_and_si128(_mm_or_si128(first('G'), first('R')), second('I'));
        const auto pngPdf = _mm_and_si128(_mm_or_si128(first('\x89'), first('%')), second('P'));
        const auto zip = _mm_and_si128(first('P'), second('K'));
        const auto trailer = _mm_and_si128(first('s'), second('t'));
        const auto ff = first('\xff');
        const auto jpeg = jpg.start == none ? _mm_and_si128(ff, second('\xd8')) : ff;
        return _mm_movemask_epi8(_mm_or_si128(jpeg,
            _mm_or_si128(_mm_or_si128(gifRiff, pngPdf), _mm_or_si128(zip, trailer))));
    }
#endif

public:
    Carver(const Hooks& h, u64 size) : hooks(h), total(size) {}

    void consume(const Byte* p, u64 base, size_t count) {
        u64 next = nextChunk();
        const u64 end = base + count;
        for (u64 pos = base; pos < end;) {
#if defined(_M_X64)
            // Never jump over the next scheduled chunk. It can start with an
            // arbitrary length (including zero) and may schedule another one.
            while (end-pos >= 16 && next-pos >= 16) {
                const unsigned mask = candidates(p);
                if (mask) {
                    unsigned long lane;
                    _BitScanForward(&lane, mask);
                    pos += lane;
                    p += lane;
                    break;
                }
                pos += 16;
                p += 16;
            }
            if (pos == end) break;
#endif
            if (pos == next) {
                if (pos == png.next) pngChunk(pos, p);
                if (pos == gif.next) gifBlock(pos, p);
                if (pos == riff.next) riffChunk(pos, p);
                next = nextChunk();
            }
            switch (*p) {
            case 0xff:
                if (jpg.start != none || p[1] == 0xd8) jpegMarker(pos, p);
                break;
            case 0x89:
                if (match(p, "\x89PNG\r\n\x1a\n\0\0\0\x0dIHDR") && be32(p + 16) && be32(p + 20)
                    && p[24] && p[24] <= 16 && !p[26] && !p[27] && p[28] <= 1) {
                    png = {};
                    png.start = pos;
                    png.next = pos + 33;
                    next = nextChunk();
                }
                break;
            case 'G':
                if ((match(p, "GIF87a") || match(p, "GIF89a")) && le16(p + 6) && le16(p + 8)) {
                    gif = {};
                    gif.start = pos;
                    gif.next = pos + 13 + Gif::palette(p[10]);
                    next = nextChunk();
                }
                break;
            case 'R':
                if (match(p, "RIFF") && (match(p + 8, "WAVE") || match(p + 8, "WEBP"))
                    && le32(p + 4) >= 12 && u64(le32(p + 4)) + 8 <= total - pos) {
                    riff = {};
                    riff.start = pos;
                    riff.next = pos + 12;
                    riff.end = pos + le32(p + 4) + 8;
                    riff.wave = p[9] == 'A';
                    next = nextChunk();
                }
                break;
            case '%':
                if (match(p, "%PDF-") && (p[5] == '1' || p[5] == '2') && p[6] == '.'
                    && p[7] >= '0' && p[7] <= '9' && (p[8] == '\r' || p[8] == '\n')) pdf = pos;
                break;
            case 's':
                if (pdf != none && match(p, "startxref")) pdfTrailer(pos, p);
                break;
            case 'P':
                if (p[1] == 'K') zipRecord(pos, p);
                break;
            }
            ++pos;
            ++p;
        }
    }
};
}

void carve(Reader& reader, const Hooks& hooks) {
    const u64 total = reader.size();
    Carver scan(hooks, total);
    std::vector<Byte> buffer(MiB + 2 * lookahead);
    size_t carry = 0;
    hooks.progress(0, total);
    for (u64 offset = 0; offset < total;) {
        if (hooks.cancelled()) return;
        const auto n = static_cast<size_t>(std::min(MiB, total - offset));
        if (!reader.read(offset, buffer.data() + carry, n))
            throw ScanError{L"深度扫描无法读取源数据，字节偏移 " + std::to_wstring(offset)};
        const u64 base = offset - carry;
        offset += n;
        const size_t size = carry + n;
        // Preserve the last bytes until all probes crossing this boundary fit.
        // Padding on the last pass is never allowed to extend a recovered range.
        carry = offset == total ? 0 : lookahead;
        if (!carry) std::fill(buffer.begin() + size, buffer.end(), Byte{});
        scan.consume(buffer.data(), base, size - carry);
        if (carry) std::memmove(buffer.data(), buffer.data() + size - carry, carry);
        hooks.progress(offset - carry, total);
    }
}
}
