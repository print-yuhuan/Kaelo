#include "preview.hpp"
#include "assessment.hpp"
#include "recovery.hpp"
#include <windows.h>
#include <algorithm>
#include <cstring>

namespace kaelo {
namespace {
using Bytes = std::vector<Byte>;

bool matches(const Bytes& data, const char* magic, size_t pos = 0) {
    const auto n = std::strlen(magic);
    return pos <= data.size() && n <= data.size()-pos && !std::memcmp(data.data()+pos,magic,n);
}

std::wstring snippet(const File& file, const Bytes& bytes, Preview& out) {
    size_t start = 0;
    bool wide = false, big = false;
    if (bytes.size() >= 2 && ((bytes[0] == 0xff && bytes[1] == 0xfe) ||
                              (bytes[0] == 0xfe && bytes[1] == 0xff))) {
        wide = true;
        big = bytes[0] == 0xfe;
        start = 2;
    } else if (bytes.size() >= 3 && !std::memcmp(bytes.data(), "\xef\xbb\xbf", 3)) {
        start = 3;
    } else {
        // Detect BOM-less UTF-16 only if ASCII-like pairs provide evidence.
        const size_t pairs = std::min<size_t>(bytes.size() / 2, 128);
        size_t le = 0, be = 0;
        for (size_t i = 0; i < pairs; ++i) {
            const Byte a = bytes[2 * i], b = bytes[2 * i + 1];
            le += a >= 32 && a < 127 && !b;
            be += b >= 32 && b < 127 && !a;
        }
        wide = pairs >= 2 && std::max(le, be) * 2 >= pairs && !std::min(le, be);
        big = be > le;
    }

    std::wstring raw;
    if (wide) {
        const size_t end = std::min(bytes.size(), start + 2 * (previewTextLimit + 2));
        if (end & 1) return {};
        out.encoding = big ? L"UTF-16 BE" : L"UTF-16 LE";
        out.truncated = end < file.size;
        for (size_t i = start; i < end; i += 2)
            raw.push_back(wchar_t((bytes[i + !big] << 8) | bytes[i + big]));
    } else {
        const size_t limit = std::min(bytes.size(), start + 4 * previewTextLimit);
        if (limit == start) return {};
        raw.resize(limit - start);
        // A bounded prefix may end in the middle of a multibyte character.
        auto convert = [&](UINT cp) {
            for (size_t end = limit; end > start && limit-end <= (limit < file.size ? 3 : 0); --end) {
                const int count = MultiByteToWideChar(cp, MB_ERR_INVALID_CHARS,
                    reinterpret_cast<const char*>(bytes.data()+start), int(end-start),
                    raw.data(), int(raw.size()));
                if (count) {
                    raw.resize(size_t(count));
                    out.truncated = end < file.size;
                    return true;
                }
            }
            return false;
        };
        if (convert(CP_UTF8)) out.encoding = L"UTF-8";
        else {
            const auto dot = file.name.rfind(L'.');
            if (start || dot == std::wstring::npos) return {};
            auto ext = file.name.substr(dot);
            for (auto& c : ext) if (c >= 'A' && c <= 'Z') c += 'a'-'A';
            const std::wstring types = L" .txt .csv .tsv .log .md .ini .cfg .xml .json .htm .html .srt .cpp .h .c .py .sql ";
            if (types.find(L" " + ext + L" ") == std::wstring::npos || !convert(54936)) return {};
            out.encoding = L"GB18030 / GBK";
        }
    }

    std::wstring text;
    size_t controls = 0;
    size_t i = 0;
    for (; i < raw.size() && text.size() < previewTextLimit; ++i) {
        wchar_t c = raw[i];
        if (c >= 0xd800 && c <= 0xdfff) {
            if (c >= 0xdc00 || i + 1 >= raw.size() ||
                raw[i + 1] < 0xdc00 || raw[i + 1] > 0xdfff) return {};
            if (text.size() + 2 > previewTextLimit) break;
            text += c;
            c = raw[++i];
        } else if (c == L'\r') {
            if (i + 1 < raw.size() && raw[i + 1] == L'\n') ++i;
            c = L'\n';
        } else if ((c < 32 && c != L'\n') || (c >= 127 && c <= 159) ||
                   (c >= 0x202a && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069)) {
            if (c != L'\t') ++controls;
            c = L' ';
        }
        text += c;
    }
    out.truncated |= i < raw.size();
    if (controls > std::max<size_t>(1, text.size() / 8) ||
        text.find_first_not_of(L" \n") == std::wstring::npos) return {};
    return text;
}

// Only raw, uncompressed PCM samples are passed to the output device.
void wave(const File& file, const Bytes& b, Preview& p, size_t* request=nullptr) {
    p.format = L"WAV";
    p.message = L"WAV 数据不完整或格式无效。";
    const auto word = [&](size_t i) { return unsigned(b[i]) | (unsigned(b[i+1]) << 8); };
    const auto dword = [&](size_t i) { return word(i) | (word(i+2) << 16); };
    const size_t end = size_t(dword(4))+8;
    if (end < 12 || end > file.size) return;
    const auto limit = std::min({b.size(), end, previewInputLimit});
    unsigned frame = 0;
    SoundSample sound;
    for (size_t at = 12; at + 8 <= limit;) {
        const size_t n = dword(at+4), start = at+8;
        if (n > end-start) return;
        if (matches(b,"fmt ",at)) {
            if (n < 16 || n > limit-start) return;
            sound.channels = word(start+2);
            sound.rate = dword(start+4);
            sound.bits = word(start+14);
            if (word(start) != 1 || (sound.channels != 1 && sound.channels != 2) ||
                (sound.bits != 8 && sound.bits != 16) || sound.rate < 8000 || sound.rate > 192000) {
                p.message = L"仅支持 8 或 16 位、单声道或双声道的 PCM 音频。";
                return;
            }
            frame = sound.channels*sound.bits/8;
            if (frame != word(start+12) || sound.rate*frame != dword(start+8)) return;
        } else if (matches(b,"data",at) && frame) {
            const size_t target=std::min(n,size_t(sound.rate)*frame*30);
            if(request) {
                *request=std::min(previewInputLimit,start+target);
                return;
            }
            size_t count = std::min(target,limit-start);
            count -= count % frame;
            if (!count || n % frame) return;
            sound.pcm.assign(b.begin()+start,b.begin()+start+count);
            sound.levels.resize(112);
            for (size_t i=0; i<count; i+=sound.bits/8) {
                const float level = sound.bits==8 ? (int(b[start+i])-128)/128.f :
                    static_cast<short>(word(start+i))/32768.f;
                auto& peak = sound.levels[i*sound.levels.size()/count];
                peak = std::max(peak,std::abs(level));
            }
            p.sound = std::move(sound);
            p.kind = PreviewKind::Audio;
            p.truncated = count < n;
            p.encoding = L"PCM";
            p.message = p.truncated ? L"仅试听文件开头，最长 30 秒。" : L"点击播放试听，离开预览后停止。";
            return;
        }
        at = start+n+(n&1);
    }
}
} // namespace

std::string hexRow(const Bytes& data, size_t at, size_t columns) {
    constexpr char digits[] = "0123456789ABCDEF";
    const auto end = std::min(previewHeaderLimit,data.size());
    if (at >= end) return {};
    columns = columns == 16 ? 16 : 8;
    std::string row;
    for (int shift=12; shift>=0; shift-=4) row += digits[(at>>shift)&15];
    row += "  ";
    for (size_t i=at; i<at+columns; ++i) {
        if (i<end) {
            row += digits[data[i]>>4];
            row += digits[data[i]&15];
            row += ' ';
        } else row += "   ";
    }
    row += ' ';
    for (size_t i=at; i<std::min(at+columns,end); ++i)
        row += data[i]>=32 && data[i]<127 ? char(data[i]) : '.';
    return row;
}

std::string hexDump(const Bytes& data, size_t columns) {
    columns = columns == 16 ? 16 : 8;
    std::string text;
    for (size_t at=0; at<std::min(previewHeaderLimit,data.size()); at+=columns) {
        if (at) text += '\n';
        text += hexRow(data,at,columns);
    }
    return text;
}

Preview readPreview(Reader& input,const File& file,unsigned page,Assessment* report,const Stop& stop) {
    if (stop && stop()) return {};
    if (!file.size) {
        if (report) *report=assessFile(input,file);
        return decodePreview(file,{},page);
    }
    // Read enough for the text and hex views. Only request further bytes for
    // known containers, continuing at the same position even across extents.
    auto data = prefix(input,file,64*1024,[&](const Bytes& head)->size_t {
        if (matches(head,"RIFF") && matches(head,"WAVE",8)) {
            Preview metadata;
            size_t request=previewInputLimit;
            wave(file,head,metadata,&request);
            return request;
        }
        if (file.size<=previewInputLimit && (hasImageHeader(head) || matches(head,"%PDF-") ||
            matches(head,"PK\x03\x04") || matches(head,"PK\x05\x06"))) return size_t(file.size);
        return head.size();
    },stop);
    if (stop && stop()) return {};
    if (report) *report=assessFile(input,file,stop,&data);
    if (stop && stop()) return {};
    auto p=decodePreview(file,data,page);
    if (p.kind==PreviewKind::Pdf) p.document=std::make_shared<const Bytes>(std::move(data));
    return p;
}

Preview decodePreview(const File& file, const Bytes& data, unsigned page) {
    Preview p;
    if (data.empty()) {
        p.kind = file.size ? PreviewKind::Error : PreviewKind::Empty;
        p.message = file.size ? L"未能从源盘读取文件内容。" : L"此文件大小为零，没有可预览的内容。";
        return p;
    }
    p.kind = PreviewKind::Binary;
    if (!previewImage(file,data,p)) {
        if (matches(data,"%PDF-")) previewPdf(file,data,page,p);
        else if (matches(data,"PK\x03\x04") || matches(data,"PK\x05\x06")) {
            previewArchive(file,data,p);
            if (file.size > previewInputLimit) p.message = L"压缩包超过 32 MiB，无法预览目录或正文。";
        } else if (matches(data,"RIFF") && matches(data,"WAVE",8)) wave(file,data,p);
        else if (matches(data,"MZ")) p.format = L"Windows 程序";
        else if (matches(data,"\xd0\xcf\x11\xe0\xa1\xb1\x1a\xe1")) {
            p.format = L"OLE 复合文档";
            p.message = L"暂不支持预览旧版 Office 或其他 OLE 文档的正文。";
        } else if (data.size()>=12 && !data[0] && matches(data,"ftyp",4)) {
            p.format = L"ISO 媒体容器";
            p.message = L"已识别媒体容器，暂不支持预览其中的内容。";
        } else {
            p.text = snippet(file,data,p);
            if (!p.text.empty()) {
                p.format = L"纯文本";
                p.kind = PreviewKind::Text;
            } else p.encoding.clear();
        }
    }
    if(p.kind==PreviewKind::Image && p.pageCount>1)
        p.message = p.format==L"ICO" ? L"显示图标中分辨率最高的一帧。" : L"多帧图片仅预览第一帧。";
    if (p.kind==PreviewKind::Binary && p.message.empty())
        p.message = L"暂未识别可预览的内容。";
    p.header.assign(data.begin(),data.begin()+std::min(previewHeaderLimit,data.size()));
    return p;
}
} // namespace kaelo
