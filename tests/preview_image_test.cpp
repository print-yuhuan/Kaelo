#include "preview.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <iostream>
#include <stdexcept>

namespace {
using namespace kaelo;
using Microsoft::WRL::ComPtr;
using Bytes = std::vector<Byte>;

void expect(bool condition, const char* test) {
    if (!condition) throw std::runtime_error(test);
}

Preview inspect(const Bytes& bytes, u64 missing = 0) {
    File file;
    file.name = L"sample.bin";
    file.size = bytes.size() + missing;
    Preview result;
    result.header = {42};
    expect(previewImage(file, bytes, result), "image signature");
    expect(result.header == Bytes{42} && result.text.empty(), "preserve separate header");
    return result;
}
void reject(const Bytes& bytes, u64 missing = 0) {
    auto result = inspect(bytes, missing);
    expect(result.kind == PreviewKind::Binary && result.rgba.empty() &&
           !result.format.empty() && !result.message.empty(), "binary fallback");
}

// In-memory test cards with a red left half and a blue right half.
Bytes encode(const CLSID& id, UINT w, UINT h, UINT frames = 1) {
    ComPtr<IStream> stream;
    ComPtr<IWICBitmapEncoder> encoder;
    expect(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, &stream)) &&
           SUCCEEDED(CoCreateInstance(id, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&encoder))) &&
           SUCCEEDED(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache)), "create encoder");
    Bytes pixels(3 * w * h);
    for (UINT i = 0; i < w * h; ++i) pixels[3 * i + (i % w < w / 2 ? 2 : 0)] = 255;
    for (UINT i = 0; i < frames; ++i) {
        ComPtr<IWICBitmapFrameEncode> frame;
        ComPtr<IPropertyBag2> options;
        GUID format = GUID_WICPixelFormat24bppBGR;
        expect(SUCCEEDED(encoder->CreateNewFrame(&frame, &options)) &&
               SUCCEEDED(frame->Initialize(options.Get())) && SUCCEEDED(frame->SetSize(w, h)) &&
               SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat24bppBGR &&
               SUCCEEDED(frame->WritePixels(h, w * 3, UINT(pixels.size()), pixels.data())) &&
               SUCCEEDED(frame->Commit()), "encode frame");
    }
    expect(SUCCEEDED(encoder->Commit()), "commit image");
    STATSTG st{};
    expect(SUCCEEDED(stream->Stat(&st, STATFLAG_NONAME)) &&
           SUCCEEDED(stream->Seek({}, STREAM_SEEK_SET, nullptr)), "seek image");
    Bytes bytes(size_t(st.cbSize.QuadPart));
    ULONG read = 0;
    expect(SUCCEEDED(stream->Read(bytes.data(), ULONG(bytes.size()), &read)) &&
           read == bytes.size(), "read image");
    return bytes;
}

void put(Bytes& data, size_t offset, UINT value, int count = 4) {
    for (int i = 0; i < count; ++i) {
        data.at(offset++) = Byte(value);
        value >>= 8;
    }
}

void iconTest() {
    // Two PNG frames in an ICO, smallest first, as produced by icon_tool.
    Bytes data(38);
    data[2] = 1;
    data[4] = 2;
    for (unsigned i = 0; i < 2; ++i) {
        const auto side = 16u << i;
        auto png = encode(CLSID_WICPngEncoder, side, side);
        const UINT entry = 6 + i * 16;
        data[entry] = data[entry + 1] = Byte(side);
        data[entry + 4] = 1;
        data[entry + 6] = 24;
        put(data, entry + 8, UINT(png.size()));
        put(data, entry + 12, UINT(data.size()));
        data.insert(data.end(), png.begin(), png.end());
    }
    const auto ico = inspect(data);
    expect(ico.kind == PreviewKind::Image && ico.format == L"ICO" &&
           ico.pageCount == 2 && ico.width == 32 && ico.height == 32, "largest icon frame");
    put(data, 34, 0xfffffff0u);
    reject(data);
}

void jpegTest() {
    auto jpeg = encode(CLSID_WICJpegEncoder, 32, 16);
    const Bytes exif{0xff,0xe1,0,34,'E','x','i','f',0,0,'I','I',42,0,8,0,0,0,
                     1,0,0x12,1,3,0,1,0,0,0,6,0,0,0,0,0,0,0};
    jpeg.insert(jpeg.begin() + 2, exif.begin(), exif.end());
    const auto clockwise = inspect(jpeg);
    expect(clockwise.format == L"JPEG" && clockwise.width == 16 && clockwise.height == 32 &&
           clockwise.originalWidth == 16 && clockwise.originalHeight == 32 &&
           clockwise.rgba[0] > 200 && clockwise.rgba[4 * 16 * 31 + 2] > 200, "EXIF rotation");
    jpeg[30] = 8;
    const auto reverse = inspect(jpeg);
    expect(reverse.width == 16 && reverse.height == 32 && reverse.rgba[2] > 200, "EXIF reverse");
    auto padded = jpeg;
    padded.resize(jpeg.size()+128);
    expect(inspect(padded).kind==PreviewKind::Image, "zero-padded JPEG");
    jpeg.pop_back();
    reject(jpeg);
}

void run() {
    Preview out;
    expect(!previewImage({}, {'a','b','c'}, out), "unrelated input");
    auto bmp = encode(CLSID_WICBmpEncoder, 32, 16);
    auto image = inspect(bmp);
    expect(image.kind == PreviewKind::Image && image.format == L"BMP" && image.width == 32 &&
           image.rgba[0] == 255 && image.rgba[2] == 0 && image.rgba[3] == 255, "BMP channels");
    reject(bmp, 1);
    reject(bmp, previewInputLimit);
    put(bmp, 18, 8001);
    put(bmp, 22, 6000);
    expect(inspect(bmp).message.find(L"4800") != std::wstring::npos, "source pixel limit");

    auto tiff = encode(CLSID_WICTiffEncoder, 24, 32, 2);
    image = inspect(tiff);
    expect(image.kind == PreviewKind::Image && image.format == L"TIFF" &&
           image.width == 24 && image.height == 32 && image.pageCount == 2, "TIFF pages");
    put(tiff, 4, 0xfffffff0u);
    reject(tiff);

    auto png = encode(CLSID_WICPngEncoder, 3000, 300);
    image = inspect(png);
    expect(image.kind == PreviewKind::Image && image.width == 2560 && image.height == 256 &&
           image.originalWidth == 3000 && image.originalHeight == 300 &&
           image.rgba.size() == 2560 * 256 * 4, "preserve aspect ratio");
    png.resize(png.size()+128);
    expect(inspect(png).kind==PreviewKind::Image, "zero-padded PNG");
    png[29] ^= 1;
    expect(inspect(png).malformed, "bad CRC marked as damage");
    reject(png);
    const Bytes gif{'G','I','F','8','9','a',1,0,1,0,128,0,0,255,0,0,0,0,0,
                    44,0,0,0,0,1,0,1,0,0,2,2,68,1,0,44,0,0,0,0,1,0,1,0,0,2,2,76,1,0,59};
    image = inspect(gif);
    expect(image.rgba == Bytes{255,0,0,255} && image.pageCount == 2, "first GIF frame");
    jpegTest();
    iconTest();

    // Lossless 1x1 black WebP. Each of the five prefix codes has one symbol.
    Bytes webp{'R','I','F','F',22,0,0,0,'W','E','B','P','V','P','8','L',9,0,0,0,
               0x2f,0,0,0,0,0x88,0x88,0xfe,0x07,0};
    image = inspect(webp);
    expect(image.format == L"WebP" &&
           ((image.kind == PreviewKind::Image && image.width == 1 && image.height == 1) ||
            (image.kind == PreviewKind::Binary && image.message.find(L"WebP") != std::wstring::npos)),
           "WebP or explicit unavailable codec");
    webp.pop_back();
    reject(webp);
}
}

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    int result = 0;
    try { run(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
