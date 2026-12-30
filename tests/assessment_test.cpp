#include "assessment.hpp"
#include "preview_samples.hpp"
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <utility>

namespace {
using namespace kaelo;
using Bytes = std::vector<Byte>;
constexpr u64 GiB = 1024ull*1024*1024;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

// A sparse, in-memory device, with explicit checks for duplicate reads and
// out-of-range requests. Unspecified bytes read as zero.
struct Disk final : Reader {
    std::vector<std::pair<u64,Bytes>> data;
    std::vector<Extent> calls;
    unsigned failAt = 0;
    bool raises = false;
    u64 size() const override { return 32*GiB; }
    bool read(u64 off, void* dst, size_t n) override {
        CHECK(n && n <= 4096 && off <= size() && n <= size()-off);
        for (auto c : calls) CHECK(off+n <= c.offset || c.offset+c.length <= off);
        calls.push_back({off,n});
        if (failAt == calls.size()) {
            if (raises) throw ScanError{L"模拟读取异常"};
            return false;
        }
        std::memset(dst,0,n);
        for (const auto& entry : data) {
            const auto start = std::max(off,entry.first), end = std::min<u64>(off+n,entry.first+entry.second.size());
            if (start < end) std::memcpy(static_cast<Byte*>(dst)+(start-off),
                                         entry.second.data()+(start-entry.first),end-start);
        }
        return true;
    }
};

Assessment check(const wchar_t* name, const Bytes& bytes, u64 length = 0) {
    Disk disk;
    disk.data.push_back({400,bytes});
    if (!length) length = bytes.size();
    return assessFile(disk,File{name,length,Origin::Ntfs,{{400,length+15}}});
}

const Bytes png{
    137,80,78,71,13,10,26,10,0,0,0,13,73,72,68,82,0,0,0,1,0,0,0,1,8,6,0,0,0,
    31,21,196,137,0,0,0,16,73,68,65,84,120,1,1,5,0,250,255,0,17,34,51,255,
    2,20,1,102,185,225,250,193,0,0,0,0,73,69,78,68,174,66,96,130
};

void coverage() {
    const auto tiny = check(L"blank",Bytes(1));
    for (unsigned n : {1,4096,4097,8192,8193,12288,12289,32768}) {
        auto a = check(L"blank",{},n);
        CHECK(a.health == Health::Zero && a.parts == a.zeroParts);
        CHECK(a.parts == (n <= 4096 ? 1 : n <= 8192 ? 5 : 7));
        CHECK(a.complete == (n <= 12288) && a.sampled == std::min(12288u,n));
        CHECK((assessmentReason(a) == assessmentReason(tiny)) == a.complete);
        noteDamage(a);
        CHECK(a.health == Health::Zero);
    }
    CHECK(check(L"empty",{}).health == Health::Unchecked);
    Bytes mixed(32768);
    mixed[5000] = 1;
    CHECK(check(L"sample",mixed).health == Health::Zero); // Nonzero byte outside all three samples.
    Disk disk;
    File file{L"sample",mixed.size(),Origin::Ntfs,{{400,mixed.size()}}};
    disk.data.push_back({400,mixed});
    auto a = assessFile(disk,file,{},&mixed);
    CHECK(disk.calls.empty() && a.health == Health::Data && a.issue == Issue::OutsideSample);
    mixed.resize(6000);
    a = assessFile(disk,file,{},&mixed);
    CHECK(disk.calls.size() == 2 && a.health == Health::Data);
    mixed.resize(32768);
    mixed.back() = 1;
    CHECK(check(L"photo.png",mixed).health == Health::Suspect);
    CHECK(check(L"unknown.bin",mixed).health == Health::Data);
}

void fragments() {
    Disk disk;
    File file{L"large.PNG",8*GiB,Origin::Ntfs,
              {{8*GiB,3},{1024,4*GiB-3},{12*GiB,4*GiB-200},{200,320}}};
    disk.data = {{8*GiB,Bytes(png.begin(),png.begin()+3)},{1024,Bytes(png.begin()+3,png.end())},{399,{1}}};
    auto a = assessFile(disk,file);
    CHECK(a.health == Health::Matched && !a.complete && a.zeroParts == 2 && a.sampled == 12288);
    CHECK(disk.calls.size() == 6 && disk.calls[2].offset == 1024+4*GiB-3-2048 &&
          disk.calls[3].offset == 12*GiB && disk.calls[5].offset == 200 && disk.calls[5].length == 200);
    disk.calls.clear();
    Bytes cached(png.begin(),png.begin()+5);
    a = assessFile(disk,file,{},&cached);
    CHECK(a.health == Health::Matched && disk.calls.front().offset == 1026 && disk.calls.front().length == 4091);
    noteDamage(a);
    CHECK(a.health == Health::Suspect && a.issue == Issue::Decode);
    disk.calls.clear();
    CHECK(assessFile(disk,file,[]{return true;}).health == Health::Unchecked && disk.calls.empty());
    CHECK(assessFile(disk,file,[&]{return disk.calls.size() == 1;}).health == Health::Unchecked);
    CHECK(disk.calls.size() == 1);
    for (bool raises : {false,true}) {
        disk.calls.clear();
        disk.failAt = 3;
        disk.raises = raises;
        a = assessFile(disk,file);
        CHECK(a.health == Health::ReadError && a.sampled == 4096 && a.parts == 1 && !a.complete);
    }
    disk.calls.clear();
    for (auto bad : {Extent{1,0},Extent{1024,10},Extent{disk.size(),100},
                     Extent{std::numeric_limits<u64>::max()-1,4*GiB}}) {
        file.extents[1] = bad;
        a = assessFile(disk,file);
        CHECK(a.health == Health::ReadError && a.issue == Issue::Extents && disk.calls.empty());
    }
}

void formats() {
    auto padded = png;
    padded.resize(6000);
    CHECK(check(L"a.PnG",padded).health == Health::Matched);
    padded.resize(40);
    CHECK(check(L"a.png",padded).issue == Issue::Structure);
    CHECK(check(L"wrong.jpg",png).issue == Issue::Header);
    CHECK(check(L"data",png).health == Health::Matched);
    CHECK(check(L"notes",{'B','M','W'}).health == Health::Data);
    auto pdf = preview_samples::pdf();
    CHECK(check(L"notes.pdf",pdf).health == Health::Matched);
    pdf.resize(pdf.size()-10);
    CHECK(check(L"notes.pdf",pdf).health == Health::Suspect);
    auto doc = preview_samples::docx();
    CHECK(check(L"a.docx",doc).health == Health::Matched && check(L"a.zip",doc).health == Health::Matched);
    doc.resize(doc.size()-22);
    CHECK(check(L"a.zip",doc).health == Health::Suspect);
    auto wav = preview_samples::wave();
    std::fill(wav.begin()+44,wav.end(),0);
    CHECK(check(L"silent.wav",wav).health == Health::Matched);
    CHECK(check(L"partial.wav",Bytes(wav.begin(),wav.begin()+44)).issue == Issue::Structure);
    const Bytes jpeg{255,216,255,224,0,2,255,217,0,0};
    CHECK(check(L"a.jpg",jpeg).health == Health::Matched);
    for (const auto& bytes : {jpeg,png}) {
        const auto a = check(L"data",bytes,50*1024*1024);
        CHECK(a.zeroParts == 6 && a.health == Health::Data && a.issue == Issue::BlankTail);
    }
    CHECK(check(L"a.mp4",{0,0,0,16,'f','t','y','p','i','s','o','m',0,0,0,0}).health == Health::Matched);
    CHECK(check(L"a.mp4",{0,0,0,99,'f','t','y','p'}).issue == Issue::Structure);
    CHECK(check(L"a.gif",{'G','I','F','8','9','a',1,0,1,0,0,0,0,';'}).health == Health::Matched);
    CHECK(check(L"a.tif",{'M','M',0,42,0,0,0,8,0,0,0,0,0,0}).health == Health::Matched);
    CHECK(check(L"a.webp",{'R','I','F','F',25,0,0,0,'W','E','B','P'},20).issue == Issue::Structure);
    Bytes bmp(58);
    bmp[0]='B'; bmp[1]='M'; bmp[2]=58; bmp[10]=54; bmp[14]=40;
    CHECK(check(L"image.bmp",bmp).health == Health::Matched);
    Bytes ole{208,207,17,224,161,177,26,225};
    ole.resize(512); ole[28]=254; ole[29]=255; ole[30]=9;
    CHECK(check(L"x.doc",ole).health == Health::Matched && check(L"x.xlsx",ole).health == Health::Matched);
}
}

int main() {
    coverage();
    fragments();
    formats();
    std::puts("Assessment OK");
}
