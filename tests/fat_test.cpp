#include "scan.hpp"

#include <cstring>
#include <iostream>
#include <utility>

namespace {
using namespace kaelo;

#define CHECK(condition) do { if (!(condition)) throw std::runtime_error(#condition); } while (false)

struct Image final : Reader {
    explicit Image(size_t sectors) : bytes(sectors * 512) {
        if (sectors == 0) return;
        bytes[510] = 0x55;
        bytes[511] = 0xaa;
    }
    u64 size() const override { return bytes.size(); }
    bool read(u64 pos, void* dst, size_t n) override {
        CHECK(pos <= size() && n <= size() - pos);
        if (pos >= failAt) return false;
        std::memcpy(dst, bytes.data() + size_t(pos), n);
        return true;
    }
    Byte* sector(size_t n) { return bytes.data() + n * 512; }
    std::vector<Byte> bytes;
    u64 failAt = ~u64(0);
};

void put(Byte* p, u64 n, size_t size = 4) {
    while (size--) {
        *p++ = Byte(n);
        n >>= 8;
    }
}

std::vector<File> scan(Image& image) {
    std::vector<File> files;
    bool finished = false;
    Hooks h;
    h.cancelled = [] { return false; };
    h.progress = [&](u64 done, u64 total) {
        CHECK(total > 0 && done <= total);
        finished = done == total;
    };
    h.found = [&](File f) {
        CHECK(f.origin == Origin::Fat && f.extents.size() == 1);
        CHECK(f.extents[0].length == f.size && f.extents[0].offset + f.size <= image.size());
        files.push_back(std::move(f));
    };
    scanFat(image, h);
    CHECK(finished);
    return files;
}

void fails(Image& image) {
    try { scan(image); }
    catch (const ScanError& error) { CHECK(!error.message.empty()); return; }
    throw std::runtime_error("expected rejected image");
}

void slot(Byte* e, unsigned first, unsigned size, const char* name, Byte attr = 0x20) {
    CHECK(std::strlen(name) == 11);
    std::memcpy(e, name, 11);
    if (attr != 0x10) e[0] = 0xe5;
    e[11] = attr;
    put(e + 20, first >> 16, 2);
    put(e + 26, first, 2);
    put(e + 28, size);
}

void lfn(Byte* e, const char* alias, const std::wstring& text) {
    e[0] = 0xe5;
    e[11] = 0x0f;
    Byte sum = 0;
    for (int i = 0; i < 11; ++i) sum = Byte(((sum >> 1) | (sum << 7)) + alias[i]);
    e[13] = sum;
    size_t n = 0;
    for (int i : {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}) {
        put(e + i, n < text.size() ? text[n] : n == text.size() ? 0 : 0xffff, 2);
        ++n;
    }
}

void fat16() {
    Image img(5023);
    Byte* b = img.sector(0);
    put(b + 11, 512, 2);
    b[13] = b[14] = b[16] = 1;
    put(b + 17, 32, 2);
    put(b + 19, 5023, 2);
    put(b + 22, 20, 2);
    put(img.sector(1) + 7 * 2, 0xffff, 2);
    Byte* e = img.sector(21);
    slot(e, 3, 512, "REPORT  TXT");
    slot(e + 32, 6, 513, "REUSED  TXT"); // only second cluster now occupied
    slot(e + 64, 5001, 513, "OVERFLOWTXT");
    slot(e + 96, 0, 3, "INVALID TXT");
    slot(e + 128, 10, 0, "EMPTY   TXT");
    slot(e + 160, 11, 10, "ACTIVE  TXT");
    e[160] = 'A';
    auto files = scan(img);
    CHECK(files.size() == 1 && files[0].name == L"_EPORT.TXT");
    CHECK(files[0].extents[0].offset == 24 * 512);
    img.failAt = 21 * 512;
    fails(img);
    img.failAt = ~u64(0);
    img.bytes.pop_back();
    fails(img);
}

void fat32() {
    constexpr unsigned heap = 32 + 2 * 513;
    Image img(heap + 65530);
    Byte* b = img.sector(0);
    put(b + 11, 512, 2);
    b[13] = 1;
    b[14] = 32;
    b[16] = 2;
    put(b + 32, img.size() / 512);
    put(b + 36, 513);
    b[40] = 0x81; // only the second FAT is active
    put(b + 44, 2);
    Byte* table = img.sector(32 + 513);
    put(table + 2 * 4, 0x0fffffff);
    put(table + 7 * 4, 9);
    put(table + 9 * 4, 0x0fffffff);
    put(table + 20 * 4, 0x0fffffff);
    slot(img.sector(heap), 7, 0, "SUBDIR     ", 0x10);
    Byte* first = img.sector(heap + 5);
    Byte* second = img.sector(heap + 7);
    for (int i = 0; i < 15; ++i) slot(first + i * 32, 7, 0, ".          ", 0x10);
    const char* alias = "REPORT~1TXT";
    const std::wstring name = L"项目数据与进度汇总_2026年12月.txt";
    lfn(first + 15 * 32, alias, name.substr(13));
    lfn(second, alias, name.substr(0, 13));
    slot(second + 32, 11, 800, alias);
    slot(second + 64, 20, 100, "REUSED  BIN");
    auto files = scan(img);
    CHECK(files.size() == 1 && files[0].name == name && files[0].size == 800);
    CHECK(files[0].extents[0].offset == (heap + 9) * 512);

    bool cancelled = false;
    Hooks h;
    h.cancelled = [&] { return cancelled; };
    h.progress = [&](u64 done, u64) { if (done == 1) cancelled = true; };
    h.found = [](File) { throw std::runtime_error("ignored cancellation"); };
    scanFat(img, h);
    CHECK(cancelled);
    b[40] = 0; // inconsistent mirrored FATs
    put(img.sector(32) + 2 * 4, 0x0fffffff);
    put(img.sector(32) + 7 * 4, 9);
    put(img.sector(32) + 9 * 4, 0x0fffffff);
    put(img.sector(32) + 11 * 4, 0x0fffffff);
    fails(img);
    b[40] = 0x81;
    put(table + 7 * 4, 7);
    fails(img);
}

void set(Byte* e, unsigned first, u64 length, const std::wstring& name,
         bool dir = false, bool contiguous = true) {
    e[0] = 0x85;
    e[1] = 2;
    e[4] = dir ? 0x10 : 0x20;
    e[32] = 0xc0;
    e[33] = contiguous ? 3 : 1;
    e[35] = Byte(name.size());
    put(e + 40, length, 8);
    put(e + 52, first);
    put(e + 56, length, 8);
    e[64] = 0xc1;
    for (size_t i = 0; i < name.size(); ++i) put(e + 66 + i * 2, name[i], 2);
    std::uint16_t sum = 0;
    for (int i = 0; i < 96; ++i)
        if (i != 2 && i != 3) sum = std::uint16_t((sum >> 1) + ((sum & 1) << 15) + e[i]);
    put(e + 2, sum, 2);
    if (!dir) for (int i : {0, 32, 64}) e[i] &= 0x7f;
}

void exfat() {
    Image img(105);
    Byte* b = img.sector(0);
    std::memcpy(b + 3, "EXFAT   ", 8);
    put(b + 72, img.size() / 512, 8);
    put(b + 80, 24);
    put(b + 84, 1);
    put(b + 88, 25);
    put(b + 92, 80);
    put(b + 96, 2);
    b[105] = b[110] = 1;
    b[108] = 9;
    put(img.sector(24) + 8, 0xffffffff);
    put(img.sector(24) + 12, 0xffffffff);
    Byte* root = img.sector(25);
    root[0] = 0x81;
    put(root + 20, 3);
    put(root + 24, 10, 8);
    set(root + 32, 4, 512, L"照片", true);
    img.sector(26)[0] = 0x47; // allocated clusters 2, 3, 4, 8
    Byte* child = img.sector(27);
    set(child, 5, 911, L"照片 001.jpg");
    set(child + 96, 7, 513, L"reused.txt");
    set(child + 192, 9, 513, L"split.bin", false, false);
    set(child + 288, 11, 120, L"bad.txt");
    child[288 + 2] ^= 1;
    set(child + 384, 12, 1024, L"../escape");
    auto files = scan(img);
    CHECK(files.size() == 1 && files[0].name == L"照片 001.jpg");
    CHECK(files[0].size == 911 && files[0].extents[0].offset == 28 * 512);
    img.sector(26)[0] |= 0x10;
    CHECK(scan(img).empty());
    root[0] = 0;
    fails(img);
}
}

int main() {
    try {
        fat16();
        fat32();
        exfat();
        Image empty(0);
        fails(empty);
        return 0;
    } catch (const kaelo::ScanError& error) {
        std::wcerr << error.message << L'\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
