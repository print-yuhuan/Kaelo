#include "preview.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <array>
#include <cstring>
#include <new>
#include <unordered_set>

namespace kaelo {
namespace {
using Microsoft::WRL::ComPtr;
using Bytes = std::vector<Byte>;
constexpr UINT edge = 2560;
constexpr UINT maxFrames = 4096;
constexpr auto damaged = L"图片数据不完整或已损坏。";
constexpr auto unsupported = L"无法解码图片，数据可能已损坏或使用了不支持的编码。";

constexpr auto crcError = L"PNG 数据校验失败，图片可能已损坏。";
struct Problem { const wchar_t* why; };
void check(bool ok, const wchar_t* why = damaged) {
    if (!ok) throw Problem{why};
}
void dimensions(UINT w, UINT h) {
    check(w && h);
    check(u64(w) * h <= 48'000'000, L"图片超过 4800 万像素，已跳过预览。");
    check(w <= 65535 && h <= 65535, L"图片单边尺寸过大，已跳过预览。");
}

UINT le16(const Byte* p) { return p[0] | UINT(p[1]) << 8; }
UINT le24(const Byte* p) { return le16(p) | UINT(p[2]) << 16; }
UINT le32(const Byte* p) { return le16(p) | le16(p + 2) << 16; }
UINT be16(const Byte* p) { return UINT(p[0]) << 8 | p[1]; }
UINT be32(const Byte* p) { return be16(p) << 16 | be16(p + 2); }
bool tag(const Byte* p, const char* name) { return !std::memcmp(p, name, 4); }
bool pngHeader(const Byte* p, size_t n) {
    return n >= 8 && !std::memcmp(p, "\x89PNG\r\n\x1a\n", 8);
}

struct Codec {
    const CLSID* id = nullptr;
    const wchar_t* label = nullptr;
};
Codec identify(const Byte* p, size_t n) {
    if (pngHeader(p, n)) return {&CLSID_WICPngDecoder, L"PNG"};
    if (n >= 3 && p[0] == 0xff && p[1] == 0xd8 && p[2] == 0xff)
        return {&CLSID_WICJpegDecoder, L"JPEG"};
    if (n >= 6 && (!std::memcmp(p, "GIF89a", 6) || !std::memcmp(p, "GIF87a", 6)))
        return {&CLSID_WICGifDecoder, L"GIF"};
    if (n >= 2 && p[0] == 'B' && p[1] == 'M') return {&CLSID_WICBmpDecoder, L"BMP"};
    if (n >= 4 && (tag(p, "II*\0") || tag(p, "MM\0*"))) return {&CLSID_WICTiffDecoder, L"TIFF"};
    if (n >= 4 && tag(p, "\0\0\1\0")) return {&CLSID_WICIcoDecoder, L"ICO"};
    if (n >= 12 && tag(p, "RIFF") && tag(p + 8, "WEBP")) return {&CLSID_WICWebpDecoder, L"WebP"};
    return {};
}

// WIC can return useful-looking pixels for truncated images. Validate container
// boundaries first and only decode a complete buffer, never a preview prefix.
void png(const Byte* p, size_t n) {
    check(n >= 45 && be32(p + 8) == 13 && tag(p + 12, "IHDR"));
    dimensions(be32(p + 16), be32(p + 20));
    static constexpr auto crcTable = [] {
        std::array<UINT, 256> table{};
        for (UINT i = 0; i < 256; ++i) {
            UINT x = i;
            for (int j = 0; j < 8; ++j) x = (x >> 1) ^ ((x & 1) ? 0xedb88320u : 0);
            table[i] = x;
        }
        return table;
    }();
    bool pixels = false;
    for (size_t i = 8; n - i >= 12;) {
        const size_t len = be32(p + i);
        check(len <= n - i - 12);
        const auto* type = p + i + 4;
        UINT crc = ~0u;
        for (size_t j = 0; j < len + 4; ++j) crc = (crc >> 8) ^ crcTable[(crc ^ type[j]) & 255];
        check(~crc == be32(type + len + 4), crcError);
        i += len + 12;
        if (tag(type, "IDAT") && len) pixels = true;
        if (tag(type, "IEND")) {
            check(!len && pixels); // A recovered stream can include bytes after IEND.
            return;
        }
    }
    throw Problem{damaged};
}

void gif(const Byte* p, size_t n) {
    check(n >= 14);
    dimensions(le16(p + 6), le16(p + 8));
    auto palette = [](Byte flags) { return (flags & 128) ? 6u << (flags & 7) : 0u; };
    size_t pos = 13 + palette(p[10]);
    UINT count = 0;
    while (pos < n) {
        const auto type = p[pos++];
        if (type == 0x3b) {
            check(count != 0);
            return;
        }
        if (type == 0x2c) {
            check(n - pos >= 9 && ++count <= maxFrames);
            const UINT w = le16(p + pos + 4), h = le16(p + pos + 6);
            dimensions(w, h);
            check(le16(p + pos) + w <= le16(p + 6) && le16(p + pos + 2) + h <= le16(p + 8));
            pos += 9 + palette(p[pos + 8]);
            check(pos < n && p[pos] >= 2 && p[pos] <= 8);
        } else check(type == 0x21);
        ++pos; // extension label or LZW minimum code size
        while (pos < n && p[pos]) pos += 1 + p[pos];
        check(pos < n);
        ++pos;
    }
    throw Problem{damaged};
}

void bmp(const Byte* p, size_t n) {
    check(n >= 26 && le32(p + 2) == n);
    const UINT offset = le32(p + 10), header = le32(p + 14);
    check((header == 12 || header >= 40) && header <= n - 14 && offset >= 14 + header && offset < n);
    const bool core = header == 12;
    const UINT w = core ? le16(p + 18) : le32(p + 18);
    UINT h = core ? le16(p + 20) : le32(p + 22);
    if (h & 0x80000000u) h = 0u - h; // top-down DIB
    dimensions(w, h);
    const UINT depth = le16(p + (core ? 24 : 28));
    const UINT compression = core ? BI_RGB : le32(p + 30);
    if (compression == BI_RLE4 || compression == BI_RLE8)
        check(le32(p + 34) <= n - offset);
    else {
        check(compression == BI_RGB || compression == BI_BITFIELDS || compression == 6, unsupported);
        check(((u64(w) * depth + 31) / 32) * 4 * h <= n - offset);
    }
}

// Follow only top-level TIFF pages, never EXIF, GPS or external resources.
// Strip/tile offsets and byte counts must describe data inside this image.
void tiff(const Byte* p, size_t n) {
    check(n >= 8);
    const auto word = p[0] == 'I' ? le16 : be16;
    const auto dword = p[0] == 'I' ? le32 : be32;
    std::unordered_set<UINT> seen;
    UINT pos = dword(p + 4);
    size_t budget = 2'000'000;
    do {
        check(pos >= 8 && pos <= n - 6 && seen.size() < maxFrames && seen.insert(pos).second);
        const auto* table = p + pos + 2;
        const UINT count = word(p + pos);
        check(count <= (n - pos - 6) / 12 && count <= budget);
        budget -= count;
        struct Values { const Byte* data = nullptr; UINT count = 0, stride = 0; };
        auto value = [&](Values v, size_t i) {
            auto q = v.data + i * v.stride;
            return v.stride == 2 ? word(q) : dword(q);
        };
        Values starts, sizes;
        UINT w = 0, h = 0;
        for (UINT i = 0; i < count; ++i) {
            const auto* e = table + i * 12;
            const UINT id = word(e);
            if (id != 256 && id != 257 && id != 273 && id != 279 && id != 324 && id != 325) continue;
            const UINT type = word(e + 2);
            check(type == 3 || type == 4);
            Values v{e + 8, dword(e + 4), type == 3 ? 2u : 4u};
            check(v.count && v.count <= n / v.stride);
            if (v.stride * v.count > 4) {
                const UINT offset = dword(e + 8);
                check(offset <= n - v.stride * v.count);
                v.data = p + offset;
            }
            if (id == 256) w = value(v, 0);
            else if (id == 257) h = value(v, 0);
            else if (id == 273 || id == 324) starts = v;
            else sizes = v;
        }
        dimensions(w, h);
        check(starts.count && starts.count == sizes.count && starts.count <= budget);
        budget -= starts.count;
        for (UINT i = 0; i < starts.count; ++i)
            check(u64(value(starts, i)) + value(sizes, i) <= n);
        pos = dword(table + count * 12);
    } while (pos);
}

UINT iconFrame(const Byte* p, size_t n) {
    check(n >= 6);
    const UINT count = le16(p + 4);
    check(count && count <= maxFrames && count <= (n - 6) / 16);
    UINT best = 0, area = 0;
    for (UINT i = 0; i < count; ++i) {
        const Byte* entry = p + 6 + i * 16;
        const UINT w = entry[0] ? entry[0] : 256, h = entry[1] ? entry[1] : 256;
        const UINT len = le32(entry + 8), offset = le32(entry + 12);
        check(offset >= 6 + 16 * count && offset <= n && len <= n - offset);
        const Byte* body = p + offset;
        if (pngHeader(body, len))
            check(len >= 45 && be32(body + 16) == w && be32(body + 20) == h);
        else {
            check(len >= 40 && le32(body) >= 40 && le32(body) <= len &&
                  le32(body + 4) == w && le32(body + 8) == 2 * h);
            check(((w * le16(body + 14) + 31) / 32) * 4 * h <= len - le32(body));
        }
        if (w * h > area) { area = w * h; best = i; }
    }
    return best;
}

void webp(const Byte* p, size_t n) {
    check(n >= 20 && le32(p + 4) == n - 8);
    unsigned frames = 0;
    for (size_t at = 12; at < n;) {
        check(n - at >= 8);
        const auto* type = p + at;
        const size_t len = le32(type + 4);
        const auto* q = type + 8;
        check(len + (len & 1) <= n - at - 8);
        if (tag(type, "VP8X")) {
            check(len == 10);
            dimensions(le24(q + 4) + 1, le24(q + 7) + 1);
        } else if (tag(type, "VP8 ")) {
            check(len >= 10 && !std::memcmp(q + 3, "\x9d\x01\x2a", 3));
            dimensions(le16(q + 6) & 16383, le16(q + 8) & 16383);
            ++frames;
        } else if (tag(type, "VP8L")) {
            check(len >= 5 && q[0] == 0x2f);
            const UINT bits = le32(q + 1);
            dimensions((bits & 16383) + 1, ((bits >> 14) & 16383) + 1);
            ++frames;
        } else if (tag(type, "ANMF")) {
            check(len >= 24);
            dimensions(le24(q + 6) + 1, le24(q + 9) + 1);
            ++frames;
        }
        at += 8 + len + (len & 1);
    }
    check(frames && frames <= maxFrames);
}

UINT jpegOrientation(IWICBitmapFrameDecode* frame) {
    ComPtr<IWICMetadataQueryReader> tags;
    if (FAILED(frame->GetMetadataQueryReader(&tags))) return 1;
    PROPVARIANT value{};
    UINT orientation = 1;
    if (SUCCEEDED(tags->GetMetadataByName(L"/app1/ifd/{ushort=274}", &value)) &&
        value.vt == VT_UI2 && value.uiVal >= 1 && value.uiVal <= 8) orientation = value.uiVal;
    PropVariantClear(&value);
    return orientation;
}

// Rotate after scaling so the extra buffer for rotated JPEGs is at most 25 MiB.
void orient(Bytes& bgra, UINT w, UINT h, UINT orientation, Preview& out) {
    const bool transpose = orientation >= 5;
    out.width = int(transpose ? h : w);
    out.height = int(transpose ? w : h);
    if (transpose) std::swap(out.originalWidth, out.originalHeight);
    if (orientation == 1) {
        for (size_t i = 0; i < bgra.size(); i += 4) std::swap(bgra[i], bgra[i + 2]);
        out.rgba = std::move(bgra);
        return;
    }
    const bool flipX = orientation == 2 || orientation == 3 || orientation == 7 || orientation == 8;
    const bool flipY = orientation == 3 || orientation == 4 || orientation == 6 || orientation == 7;
    out.rgba.resize(bgra.size());
    for (UINT y = 0; y < h; ++y) {
        const UINT v = flipY ? h - 1 - y : y;
        for (UINT x = 0; x < w; ++x) {
            const UINT u = flipX ? w - 1 - x : x;
            const auto* src = bgra.data() + 4 * (y * w + x);
            auto* dst = out.rgba.data() + 4 * (transpose ? u * h + v : v * w + u);
            dst[0] = src[2]; dst[1] = src[1]; dst[2] = src[0]; dst[3] = src[3];
        }
    }
}

void decode(const Bytes& bytes, const CLSID& id, Preview& out) {
    const auto* p = bytes.data();
    size_t n = bytes.size();
    const CLSID* decoderId = &id;
    UINT index = 0, iconCount = 0;
    if (id == CLSID_WICPngDecoder) png(p, n);
    else if (id == CLSID_WICGifDecoder) gif(p, n);
    else if (id == CLSID_WICBmpDecoder) bmp(p, n);
    else if (id == CLSID_WICTiffDecoder) tiff(p, n);
    else if (id == CLSID_WICIcoDecoder) {
        index = iconFrame(p, n);
        iconCount = le16(p + 4);
        const Byte* chosen = p + 6 + index * 16;
        const Byte* body = p + le32(chosen + 12);
        const UINT len = le32(chosen + 8);
        // Direct PNG decoding avoids nested codec discovery inside the icon
        // handler and keeps the best-resolution frame even in mixed ICOs.
        if (pngHeader(body, len)) {
            png(body, len);
            p = body;
            n = len;
            index = 0;
            decoderId = &CLSID_WICPngDecoder;
        }
    }
    else if (id == CLSID_WICWebpDecoder) webp(p, n);
    else {
        // Ignore trailing zero padding, but still require a JPEG end marker.
        while (n && p[n - 1] == 0) --n;
        check(n >= 4 && p[n - 2] == 0xff && p[n - 1] == 0xd9);
    }

    // Instantiate the specific Windows codec directly. Never search the WIC
    // codec registry, consult file associations or open an external path.
    ComPtr<IWICImagingFactory> factory;
    ComPtr<IWICStream> stream;
    ComPtr<IWICBitmapDecoder> decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
    check(SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER,
                                      IID_PPV_ARGS(&factory))) &&
          SUCCEEDED(factory->CreateStream(&stream)) &&
          SUCCEEDED(stream->InitializeFromMemory(const_cast<Byte*>(p), DWORD(n))),
          L"无法初始化 Windows 图像组件。");
    check(SUCCEEDED(CoCreateInstance(*decoderId, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&decoder))),
          id == CLSID_WICWebpDecoder ? L"当前系统缺少可用的 WebP 图像解码器。" : L"当前系统缺少此格式的图像解码器。");
    UINT w = 0, h = 0, frames = 0;
    check(SUCCEEDED(decoder->Initialize(stream.Get(), WICDecodeMetadataCacheOnDemand)) &&
          SUCCEEDED(decoder->GetFrameCount(&frames)) && frames > index && frames <= maxFrames &&
          SUCCEEDED(decoder->GetFrame(index, &frame)) && SUCCEEDED(frame->GetSize(&w, &h)), unsupported);
    dimensions(w, h);
    out.pageCount = iconCount ? iconCount : frames;
    out.originalWidth = int(w);
    out.originalHeight = int(h);
    const UINT orientation = id == CLSID_WICJpegDecoder ? jpegOrientation(frame.Get()) : 1;

    ComPtr<IWICFormatConverter> converter;
    check(SUCCEEDED(CoCreateInstance(CLSID_WICDefaultFormatConverter, nullptr, CLSCTX_INPROC_SERVER,
                                     IID_PPV_ARGS(&converter))) &&
          SUCCEEDED(converter->Initialize(frame.Get(), GUID_WICPixelFormat32bppBGRA,
                    WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)), unsupported);
    IWICBitmapSource* source = converter.Get();
    ComPtr<IWICBitmapScaler> scaler;
    const UINT side = std::max(w, h);
    if (side > edge) {
        w = std::max(1u, (w * edge + side / 2) / side);
        h = std::max(1u, (h * edge + side / 2) / side);
        check(SUCCEEDED(factory->CreateBitmapScaler(&scaler)) &&
              SUCCEEDED(scaler->Initialize(source, w, h, WICBitmapInterpolationModeFant)), unsupported);
        source = scaler.Get();
    }
    Bytes pixels(w * h * 4);
    check(SUCCEEDED(source->CopyPixels(nullptr, w * 4, UINT(pixels.size()), pixels.data())), unsupported);
    orient(pixels, w, h, orientation, out);
    out.kind = PreviewKind::Image;
}
} // namespace

bool hasImageHeader(const std::vector<Byte>& data) {
    return identify(data.data(),data.size()).id != nullptr;
}

bool previewImage(const File& file, const std::vector<Byte>& data, Preview& out) {
    const auto codec = identify(data.data(), data.size());
    if (!codec.id) return false;
    Preview result;
    result.format = codec.label;
    result.kind = PreviewKind::Binary;
    try {
        check(file.size <= previewInputLimit && data.size() <= previewInputLimit, L"图片超过 32 MiB，已跳过预览。");
        check(file.size == data.size());
        decode(data, *codec.id, result);
    } catch (const Problem& problem) {
        result.message = problem.why;
        result.malformed = problem.why == damaged || problem.why == crcError;
    } catch (const std::bad_alloc&) {
        result.message = L"内存不足，无法预览图片。";
    }
    result.header = std::move(out.header);
    result.truncated = out.truncated;
    out = std::move(result);
    return true;
}
} // namespace kaelo
