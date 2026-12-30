#include "preview.hpp"
#include "preview_samples.hpp"
#include "recovery.hpp"

#include <windows.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <algorithm>
#include <iostream>

namespace {
using namespace kaelo;
using Microsoft::WRL::ComPtr;
using Bytes = std::vector<Byte>;

void require(bool value, const char* message) {
    if (!value) throw std::runtime_error(message);
}

Preview preview(const Bytes& bytes, u64 missing = 0) {
    File file;
    file.name = L"example.bin";
    file.size = bytes.size() + missing;
    return decodePreview(file, bytes);
}

Bytes makeJpeg() {
    ComPtr<IStream> data;
    ComPtr<IWICBitmapEncoder> encoder;
    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2> properties;
    GUID format = GUID_WICPixelFormat24bppBGR;
    constexpr UINT w = 1024, h = 512;
    Bytes pixels(3 * w * h, 127);
    require(SUCCEEDED(CreateStreamOnHGlobal(nullptr, TRUE, data.GetAddressOf())) &&
        SUCCEEDED(CoCreateInstance(CLSID_WICJpegEncoder, nullptr, CLSCTX_INPROC_SERVER,
                                   IID_PPV_ARGS(encoder.GetAddressOf()))) &&
        SUCCEEDED(encoder->Initialize(data.Get(), WICBitmapEncoderNoCache)) &&
        SUCCEEDED(encoder->CreateNewFrame(frame.GetAddressOf(), properties.GetAddressOf())) &&
        SUCCEEDED(frame->Initialize(properties.Get())) &&
        SUCCEEDED(frame->SetSize(w, h)) &&
        SUCCEEDED(frame->SetPixelFormat(&format)) && format == GUID_WICPixelFormat24bppBGR &&
        SUCCEEDED(frame->WritePixels(h, 3 * w, UINT(pixels.size()), pixels.data())) &&
        SUCCEEDED(frame->Commit()) && SUCCEEDED(encoder->Commit()), "create JPEG fixture");
    STATSTG stat{};
    require(SUCCEEDED(data->Stat(&stat, STATFLAG_NONAME)) &&
            SUCCEEDED(data->Seek({}, STREAM_SEEK_SET, nullptr)), "seek JPEG");
    Bytes bytes(size_t(stat.cbSize.QuadPart));
    ULONG n = 0;
    require(SUCCEEDED(data->Read(bytes.data(), ULONG(bytes.size()), &n)) &&
            n == bytes.size(), "read JPEG");
    return bytes;
}

struct Memory : Reader {
    Bytes data;
    size_t readBytes=0;
    u64 size() const override { return data.size(); }
    bool read(u64 offset,void* dst,size_t n) override {
        if (offset>size() || n>size()-offset) return false;
        std::memcpy(dst,data.data()+offset,n);
        readBytes+=n;
        return true;
    }
};

void checkBounds() {
    Memory source;
    source.data.assign(1024*1024,'x');
    File file{L"大日志.txt",source.size(),Origin::Ntfs,{{0,source.size()}}};
    auto p=readPreview(source,file);
    require(p.kind==PreviewKind::Text && p.text.size()==previewTextLimit &&
            p.truncated && source.readBytes==65536,"bounded read");
    source.data=preview_samples::wave();
    auto bytes=source.data;
    const size_t split=4137;
    std::rotate(source.data.begin(),source.data.begin()+split,source.data.end());
    file={L"sample.wav",bytes.size(),Origin::Fat,{{bytes.size()-split,split},{0,bytes.size()-split}}};
    source.readBytes=0;
    p=readPreview(source,file);
    require(p.kind==PreviewKind::Audio && p.sound.seconds()==6 &&
            p.sound.pcm==Bytes(bytes.begin()+44,bytes.end()) && source.readBytes==bytes.size(),
            "extend across extents without duplicate reads");
    source.readBytes=0;
    p=readPreview(source,file,0,nullptr,[&]{return source.readBytes>=split;});
    require(p.header.empty() && p.sound.pcm.empty() && source.readBytes==split,
            "replaced preview stops before reading the next extent");
    require(prefix(source,file,0).empty() && prefix(source,file,4)==Bytes{'R','I','F','F'} &&
            prefix(source,file,bytes.size()+1)==bytes,"simple prefix");
    file.extents.back().offset=source.size();
    bool rejected=false;
    try { (void)prefix(source,file,1); } catch(const ScanError&) { rejected=true; }
    require(rejected,"validate remaining extents");
    source.data=std::move(bytes);
    source.data.resize(16000*2*60+44);
    for (int i=0;i<4;++i) {
        source.data[4+i]=Byte((source.size()-8)>>(8*i));
        source.data[40+i]=Byte((source.size()-44)>>(8*i));
    }
    file={L"long.wav",source.size(),Origin::Ntfs,{{0,source.size()}}};
    source.readBytes=0;
    p=readPreview(source,file);
    require(p.truncated && p.sound.seconds()==30 && source.readBytes==16000*2*30+44,"30s limit");
}

void run() {
    checkBounds();
    const Bytes png{
        137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,
        31,21,196,137,0,0,0,16,73,68,65,84,120,1,1,5,0,250,255,0,17,34,51,255,
        2,20,1,102,185,225,250,193,0,0,0,0,73,69,78,68,174,66,96,130
    };
    const Bytes gif{
        'G','I','F','8','9','a',1,0,1,0,128,0,0,255,0,0,0,0,0,
        44,0,0,0,0,1,0,1,0,0,2,2,68,1,0,59
    };
    auto picture = preview(png);
    require(picture.width == 1 && picture.height == 1 &&
            picture.rgba == Bytes{17,34,51,255} && picture.text.empty(), "PNG channels");
    require(preview(gif).rgba == Bytes{255,0,0,255}, "GIF palette");
    picture = preview(makeJpeg());
    require(picture.width == 1024 && picture.height == 512 &&
            picture.originalWidth == 1024 && picture.originalHeight == 512 &&
            picture.rgba.size() == 1024 * 512 * 4, "JPEG resolution");
    picture = preview(png, 1);
    require(picture.rgba.empty() && picture.kind == PreviewKind::Binary && picture.header == png, "incomplete file");
    auto broken = png;
    broken.pop_back();
    require(preview(broken).rgba.empty(), "missing end marker");
    broken = png;
    broken[16] = 255;
    require(preview(broken).rgba.empty(), "pixel limit");

    require(preview({0xef,0xbb,0xbf,0xe4,0xb8,0xad,13,10,'x',9,'y',1,'z'}).text ==
            L"中\nx y z", "UTF-8 and controls");
    require(preview({0xff,0xfe,0x2d,0x4e,0x87,0x65}).text == L"中文", "UTF-16 LE");
    require(preview({0xfe,0xff,0x4e,0x2d,0x65,0x87}).text == L"中文", "UTF-16 BE");
    require(preview({'h',0,'i',0}).text == L"hi", "UTF-16 without BOM");
    require(preview(Bytes(previewTextLimit+1, 'x'), 100).text.size() == previewTextLimit, "text limit");
    Bytes longText(previewTextLimit-1, 'a');
    longText.insert(longText.end(), {0xf0,0x9f,0x93,0x81});
    require(preview(longText).text.size() == previewTextLimit-1, "no split surrogate");
    auto binary = preview(Bytes(8192, 0xff));
    require(binary.kind==PreviewKind::Binary && preview({'a','b','c'}).kind==PreviewKind::Text, "preview kind");
    const auto hex = hexDump(binary.header,16);
    require(binary.header.size()==4096 && hex.find("0FF0  FF FF")!=std::string::npos &&
            hex.find("1000  FF")==std::string::npos, "hex limit");
    require(hexRow({'K',255},0,8).substr(31)=="K." && hexRow({1},1,8).empty(), "short row");
    require(preview({}).kind==PreviewKind::Empty && preview({},5).kind==PreviewKind::Error, "empty input");
    File gbk{L"样本.TXT",4};
    require(decodePreview(gbk,{0xd6,0xd0,0xce,0xc4}).text==L"中文", "GBK Chinese");
    require(preview({'A','B',0xe4,0xb8},1).text==L"AB" && preview({'x'},1).truncated, "partial UTF-8");
    require(preview({'M','Z','a','a'}).kind==PreviewKind::Binary, "executable data");
    const auto media=preview({0,0,0,16,'f','t','y','p','i','s','o','m',0,0,0,0});
    const auto ole=preview({0xd0,0xcf,0x11,0xe0,0xa1,0xb1,0x1a,0xe1});
    require(media.kind==PreviewKind::Binary && media.format==L"ISO 媒体容器" &&
            ole.message.find(L"OLE")!=std::wstring::npos && !media.malformed && !ole.malformed,
            "unsupported container explanations");
    Bytes wave{'R','I','F','F',40,0,0,0,'W','A','V','E','f','m','t',' ',16,0,0,0,
               1,0,1,0,64,31,0,0,64,31,0,0,1,0,8,0,'d','a','t','a',4,0,0,0,0,128,255,64};
    auto audio=preview(wave);
    require(audio.kind==PreviewKind::Audio && audio.sound.pcm.size()==4 &&
            audio.sound.levels.front()==1 && audio.sound.rate==8000, "PCM waveform");
    wave[32]=0;
    require(preview(wave).kind==PreviewKind::Binary,"bad WAV block size");
    wave[32]=1;
    wave.resize(42);
    require(preview(wave).kind==PreviewKind::Binary,"bad WAV length");
}
} // namespace

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
    int result = 0;
    try { run(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; result = 1; }
    CoUninitialize();
    return result;
}
