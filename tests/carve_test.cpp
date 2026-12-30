#include "scan.hpp"

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <utility>

using namespace kaelo;

namespace {
constexpr size_t MiB = 1024 * 1024;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr, "check failed at %d: %s\n", __LINE__, #x); std::exit(1); } } while (0)

struct Image : Reader {
    std::string bytes;
    u64 readBytes = 0, progress = 0;
    bool cancel = false, fail = false;
    std::vector<File> files;
    u64 size() const override { return bytes.size(); }
    bool read(u64 pos, void* dst, size_t length) override {
        CHECK(pos == readBytes && pos < size() && length <= size() - pos && length <= MiB);
        if (fail && pos) return false;
        std::memcpy(dst, bytes.data() + pos, length);
        readBytes += length;
        return true;
    }
    void scan() {
        carve(*this, {
            [&]{ return cancel && !files.empty(); },
            [&](u64 done, u64 total) {
                CHECK(total == size() && done >= progress && done <= readBytes);
                progress = done;
            },
            [&](File file){ files.push_back(std::move(file)); }
        });
        if (!cancel) CHECK(progress == size() && readBytes == size());
    }
};

std::string hex(const char* s) {
    std::string result;
    auto nibble = [](char c){ return c <= '9' ? c - '0' : c - 'A' + 10; };
    while (*s) {
        if (*s == ' ') { ++s; continue; }
        CHECK(s[1]);
        result += char(nibble(s[0]) * 16 + nibble(s[1]));
        s += 2;
    }
    return result;
}

std::string little(size_t n, unsigned width = 2) {
    std::string s;
    while (width--) { s += char(n & 255); n >>= 8; }
    return s;
}

// Regular ZIP records for empty entries plus an EOCD comment.
std::string zip(std::initializer_list<std::string> names) {
    std::string body, central;
    for (const auto& name : names) {
        const auto fields = little(20) + std::string(20, 0) + little(name.size()) + little(0);
        central += "PK\x01\x02" + little(20) + fields + std::string(10, 0) + little(body.size(), 4) + name;
        body += "PK\x03\x04" + fields + name;
    }
    return body + central + "PK\x05\x06" + little(0, 4) + little(names.size()) + little(names.size())
        + little(central.size(), 4) + little(body.size(), 4) + little(3) + "end";
}

void validate(const File& f, size_t pos, size_t size, const std::wstring& ext) {
    CHECK(f.size == size && f.extents.size() == 1 && f.extents[0].offset == pos && f.extents[0].length == size);
    CHECK(f.origin == Origin::Signature && !f.note.empty());
    CHECK(f.name.substr(f.name.rfind(L'.')) == L"." + ext);
}
}

int main() {
    const auto png = hex("89504E470D0A1A0A0000000D4948445200000001000000010804000000B51C0C02"
                         "0000000B4944415478DA6364F80F00010501012718E3660000000049454E44AE426082");
    const auto gif = hex("47494638396101000100800000000000FFFFFF21F90401000000002C00000000010001000002024401003B");
    const auto jpg = hex("FFD8 FFE10008 FFD8FF00FFD9 FFC0000B080001000101011100 FFDA0008010100003F00 2AFF003A FFD9");
    const std::string pdf = "%PDF-1.7\n1 0 obj\n(%%EOF)\nendobj\nxref\n0 1\n0000000000 65535 f\nstartxref\n32\n%%EOF\r\n";
    const auto wav = "RIFF" + little(38, 4) + "WAVEfmt " + hex("10000000 01000100 401F0000 401F0000 01000800")
                   + "data" + hex("020000008080");
    const auto webp = "RIFF" + little(18, 4) + "WEBPVP8L" + hex("05000000 2F00000000 00");
    const auto docx = zip({"[Content_Types].xml", "word/document.xml"});
    std::vector<std::pair<std::string, std::wstring>> samples{
        {png,L"png"}, {jpg,L"jpg"}, {pdf,L"pdf"}, {gif,L"gif"}, {wav,L"wav"}, {webp,L"webp"},
        {zip({"readme.txt"}),L"zip"}, {docx,L"docx"},
        {zip({"[Content_Types].xml", "xl/workbook.xml"}),L"xlsx"},
        {zip({"[Content_Types].xml", "ppt/presentation.xml"}),L"pptx"}
    };
    Image all;
    for (const auto& sample : samples) all.bytes += sample.first;
    all.scan();
    CHECK(all.files.size() == samples.size());
    size_t pos = 0;
    for (size_t i = 0; i < samples.size(); ++i) {
        validate(all.files[i], pos, samples[i].first.size(), samples[i].second);
        pos += samples[i].first.size();
    }
    for (const auto& sample : samples) {
        // Exercise every SIMD lane, including lookahead at the precise point
        // where the first 1 MiB window hands off to the next one.
        for (size_t lane = 0; lane < 16; ++lane) {
            Image aligned;
            const auto start = MiB - 96 + lane;
            aligned.bytes.assign(start, 0);
            aligned.bytes += sample.first;
            aligned.bytes.resize(MiB + 512, 0);
            aligned.scan();
            CHECK(aligned.files.size() == 1);
            validate(aligned.files.front(),start,sample.first.size(),sample.second);
        }
        Image split;
        split.bytes.assign(MiB - 2, 0);
        split.bytes += sample.first;
        split.scan();
        CHECK(split.files.size() == 1);
        validate(split.files.front(), MiB - 2, sample.first.size(), sample.second);
        Image broken;
        broken.bytes = sample.first.substr(0, sample.first.size() - 4);
        broken.scan();
        CHECK(broken.files.empty());
    }
    // Ensure persistent state across blocks and handle a completely full final block.
    Image interleaved;
    interleaved.bytes = "%PDF-1.7\n" + std::string(2 * MiB - 180, ' ') + png + "\nstartxref\n42\n%%EOF";
    const size_t pdfSize = interleaved.bytes.size();
    interleaved.bytes.resize(2 * MiB, 'P');
    interleaved.scan();
    CHECK(interleaved.files.size() == 2);
    validate(interleaved.files[1], 0, pdfSize, L"pdf");
    Image invalid;
    auto badZip = docx;
    badZip[badZip.size() - 9] ^= 1; // central directory offset
    auto badPng = png;
    badPng.back() = 0; // bad IEND CRC
    invalid.bytes = badZip + badPng + hex("FFD8FFE00002FFD9") + "%PDF-1.4\nstartxref\n9999\n%%EOF";
    invalid.scan();
    CHECK(invalid.files.empty());
    Image interrupted;
    interrupted.bytes = png + std::string(MiB, 0) + jpg;
    interrupted.cancel = true;
    interrupted.scan();
    CHECK(interrupted.readBytes == MiB && interrupted.files.size() == 1);
    Image error;
    error.bytes = interrupted.bytes;
    error.fail = true;
    try { error.scan(); CHECK(false); }
    catch (const ScanError& e) { CHECK(!e.message.empty() && error.files.size() == 1); }
    Image empty;
    empty.scan();
}
