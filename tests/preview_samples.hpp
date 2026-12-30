#pragma once
#include "scan.hpp"
#include <cmath>
#include <cstdio>
#include <cstring>

namespace preview_samples {
using Bytes = std::vector<kaelo::Byte>;
using std::string;

inline Bytes pdf() {
    string data = "%PDF-1.4\n";
    std::vector<size_t> offsets;
    auto object = [&](const string& value) {
        offsets.push_back(data.size());
        data += std::to_string(offsets.size()) + " 0 obj\n" + value + "\nendobj\n";
    };
    auto page = [&](const string& contents) {
        object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 640 400] /Resources << /Font << /F 7 0 R >> >> "
               "/Contents " + std::to_string(offsets.size()+2) + " 0 R >>");
        object("<< /Length " + std::to_string(contents.size()) + " >>\nstream\n" + contents + "endstream");
    };
    object("<< /Type /Catalog /Pages 2 0 R >>");
    object("<< /Type /Pages /Kids [3 0 R 5 0 R] /Count 2 >>");
    page("0.10 0.34 0.75 rg BT /F 13 Tf 36 348 Td (FIELD NOTES   /   01) Tj ET\n"
         "0.07 0.16 0.29 rg BT /F 44 Tf 34 246 Td (Lake Trail) Tj ET\n"
         "0.28 0.39 0.52 rg BT /F 16 Tf 36 212 Td (A morning by the water) Tj ET\n"
         "0.83 0.89 0.95 rg 36 134 240 2 re f\n"
         "0.10 0.34 0.75 rg BT /F 23 Tf 36 86 Td (6.4 km) Tj 120 0 Td (2 h 10 min) Tj ET\n"
         "0.28 0.39 0.52 rg BT /F 13 Tf 36 60 Td (Distance) Tj 120 0 Td (Duration) Tj ET\n"
         "0.85 0.93 1 rg 310 36 294 328 re f\n"
         "1 0.74 0.29 rg 553 298 m 553 334 499 334 499 298 c 499 262 553 262 553 298 c f\n"
         "0.49 0.70 0.91 rg 310 175 m 425 308 l 516 207 l 565 250 l 604 222 l 604 136 l 310 136 l f\n"
         "1 1 1 rg 389 266 m 425 308 l 465 264 l 430 278 l 417 265 l 412 274 l f\n"
         "0.14 0.43 0.72 rg 310 213 m 385 158 l 473 222 l 537 180 l 604 214 l 604 128 l 310 128 l f\n"
         "0.26 0.71 0.75 rg 310 36 294 110 re f\n"
         "0.79 0.97 0.98 rg 410 120 80 3 re f 490 97 55 3 re f 390 72 84 3 re f\n");
    page("0.10 0.34 0.75 rg BT /F 13 Tf 36 348 Td (FIELD NOTES   /   02) Tj ET\n"
         "0.07 0.16 0.29 rg BT /F 36 Tf 34 288 Td (Trail elevation) Tj ET\n"
         "0.86 0.94 1 rg 36 90 m 36 126 l 164 168 l 281 135 l 410 241 l 475 207 l 604 126 l 604 90 l f\n"
         "0.10 0.34 0.75 RG 4 w 36 126 m 164 168 l 281 135 l 410 241 l 475 207 l 604 126 l S\n"
         "0.10 0.34 0.75 rg BT /F 16 Tf 389 255 Td (650 m) Tj ET\n"
         "0.28 0.39 0.52 rg BT /F 14 Tf 36 59 Td (Pier   /   07:20) Tj 343 0 Td (Lookout) Tj 135 0 Td (Pier   /   09:30) Tj ET\n");
    object("<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold >>");
    const auto xref = data.size();
    const auto count = std::to_string(offsets.size()+1);
    data += "xref\n0 " + count + "\n0000000000 65535 f \n";
    for (auto offset : offsets) {
        char entry[32]{};
        std::snprintf(entry, sizeof(entry), "%010zu 00000 n \n", offset);
        data += entry;
    }
    data += "trailer\n<< /Size " + count + " /Root 1 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
    return Bytes(data.begin(), data.end());
}

inline void put(Bytes& data, size_t pos, size_t value, unsigned width=4) {
    for (unsigned i=0; i<width; ++i) data[pos+i] = kaelo::Byte(value >> (8*i));
}

inline Bytes wave() {
    constexpr unsigned rate=16000, frames=rate*6;
    Bytes data(44 + frames*2);
    std::memcpy(data.data(), "RIFF", 4);
    std::memcpy(data.data()+8, "WAVEfmt ", 8);
    std::memcpy(data.data()+36, "data", 4);
    put(data,4,data.size()-8); put(data,16,16); put(data,20,1,2); put(data,22,1,2);
    put(data,24,rate); put(data,28,rate*2); put(data,32,2,2); put(data,34,16,2); put(data,40,frames*2);
    // Deterministic, amplitude-modulated noise for waveform drawing only.
    uint32_t noise=1;
    for (unsigned i=0; i<frames; ++i) {
        noise = noise*1664525u + 1013904223u;
        const double t=double(i)/rate;
        const double level=(.55+.38*std::sin(4.7*t))*(.64+.26*std::sin(17*t)+.10*std::cos(48*t));
        put(data,44+2*i,uint16_t(int((int(noise>>16)-32768)*level)),2);
    }
    return data;
}

inline Bytes docx() {
    Bytes data, central;
    unsigned count=0;
    auto store = [&](const string& name, const string& text) {
        uint32_t crc=0xffffffffu;
        for (unsigned char c : text) {
            crc ^= c;
            for (int i=0; i<8; ++i) crc=(crc>>1)^((crc&1)?0xedb88320u:0u);
        }
        const auto offset=data.size();
        for (bool directory : {false,true}) {
            auto& target=directory?central:data;
            const auto at=target.size(), version=at+(directory?6:4);
            target.resize(at+(directory?46:30));
            put(target,at,directory?0x02014b50:0x04034b50);
            if (directory) { put(target,at+4,20,2); put(target,at+42,offset); }
            put(target,version,20,2); put(target,version+2,0x800,2); put(target,version+8,0x5a21,2);
            put(target,version+10,crc ^ 0xffffffffu); put(target,version+14,text.size());
            put(target,version+18,text.size()); put(target,version+22,name.size(),2);
            target.insert(target.end(),name.begin(),name.end());
        }
        data.insert(data.end(),text.begin(),text.end());
        ++count;
    };
    store("[Content_Types].xml", R"(<Types xmlns="http://schemas.openxmlformats.org/package/2006/content-types">
        <Default Extension="rels" ContentType="application/vnd.openxmlformats-package.relationships+xml"/>
        <Override PartName="/word/document.xml" ContentType="application/vnd.openxmlformats-officedocument.wordprocessingml.document.main+xml"/>
        </Types>)");
    store("_rels/.rels", R"(<Relationships xmlns="http://schemas.openxmlformats.org/package/2006/relationships">
        <Relationship Id="rId1" Type="http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument" Target="word/document.xml"/>
        </Relationships>)");
    store("word/document.xml", R"(<w:document xmlns:w="http://schemas.openxmlformats.org/wordprocessingml/2006/main"><w:body>
        <w:p><w:r><w:rPr><w:b/><w:sz w:val="36"/></w:rPr><w:t>湖畔步道踏查手记</w:t></w:r></w:p>
        <w:p><w:r><w:t>全程 6.4 公里　｜　用时 2 小时 10 分钟</w:t></w:r></w:p>
        <w:p><w:r><w:rPr><w:b/></w:rPr><w:t>一、从码头到芦苇湾</w:t></w:r></w:p>
        <w:p><w:r><w:t>清晨七点二十分，我们沿着木栈道向东出发。湖面还有薄雾，远处的山只露出一道浅蓝色的轮廓。</w:t></w:r></w:p>
        <w:p><w:r><w:t>经过第一座木桥，路边的芦苇渐渐密起来。这里能听见水鸟的叫声，适合停下来录一段环境音。</w:t></w:r></w:p>
        <w:p><w:r><w:rPr><w:b/></w:rPr><w:t>二、登上观景台</w:t></w:r></w:p>
        <w:p><w:r><w:t>穿过松林，步道转向山脊。海拔 650 米的观景台是全程最高点，从这里可以看见刚才走过的栈桥。</w:t></w:r></w:p>
        <w:p><w:r><w:t>九点半回到码头。下次计划在傍晚重走这条路线，补拍日落时的湖面。</w:t></w:r></w:p>
        </w:body></w:document>)");
    const auto start=data.size();
    data.insert(data.end(),central.begin(),central.end());
    const auto end=data.size();
    data.resize(end+22);
    put(data,end,0x06054b50); put(data,end+8,count,2); put(data,end+10,count,2);
    put(data,end+12,central.size()); put(data,end+16,start);
    return data;
}
}
