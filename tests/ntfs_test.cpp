#include "recovery.hpp"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <utility>

namespace {
using namespace kaelo;
using Bytes = std::vector<Byte>;
constexpr unsigned sector = 512, record = 1024;

void require(bool condition, const char* message) {
    if (!condition) throw std::runtime_error(message);
}

void put(Byte* dest, u64 n, unsigned length) {
    for (unsigned i = 0; i < length; ++i) dest[i] = Byte(n >> (8 * i));
}

struct Image : Reader {
    Bytes bytes = Bytes(128 * sector);
    u64 size() const override { return bytes.size(); }
    bool read(u64 offset, void* dst, size_t length) override {
        require(offset <= size() && length <= size() - offset, "out-of-bounds read");
        std::memcpy(dst, bytes.data() + offset, length);
        return true;
    }
    // The two extents of $MFT split record 16 exactly at its sector boundary.
    Byte* mft(unsigned index, unsigned offset = 0) {
        unsigned at = index * record + offset;
        return bytes.data() + at + (at < 33 * sector ? 4 : 50 - 33) * sector;
    }
    Image() {
        Byte* b = bytes.data();
        std::memcpy(b + 3, "NTFS    ", 8);
        put(b + 11, sector, 2);
        b[13] = 1;
        put(b + 40, 128, 8);
        put(b + 48, 4, 8);
        b[64] = 246;
        put(b + 510, 0xaa55, 2);
    }
};

struct Entry {
    Bytes raw = Bytes(record);
    unsigned at = 56;
    explicit Entry(unsigned flags = 0) {
        Byte* b = raw.data();
        std::memcpy(b, "FILE", 4);
        put(b + 4, 48, 2);
        put(b + 6, 3, 2);
        put(b + 16, 1, 2);
        put(b + 20, at, 2);
        put(b + 22, flags, 2);
        put(b + 28, record, 4);
    }
    void attr(unsigned type, const Bytes& data) {
        Byte* p = raw.data() + at;
        const unsigned len = (24 + unsigned(data.size()) + 7) & ~7u;
        put(p, type, 4);
        put(p + 4, len, 4);
        put(p + 16, data.size(), 4);
        put(p + 20, 24, 2);
        std::copy(data.begin(), data.end(), p + 24);
        at += len;
    }
    void name(const std::wstring& text, Byte space = 1) {
        Bytes n(66 + text.size() * 2);
        n[64] = Byte(text.size());
        n[65] = space;
        for (size_t i = 0; i < text.size(); ++i) put(n.data() + 66 + 2 * i, text[i], 2);
        attr(0x30, n);
    }
    void data(unsigned first, unsigned last, unsigned size, const Bytes& runs, unsigned flags = 0) {
        Byte* p = raw.data() + at;
        put(p, 0x80, 4);
        put(p + 4, 80, 4);
        p[8] = 1;
        put(p + 12, flags, 2);
        put(p + 16, first, 8);
        put(p + 24, last, 8);
        put(p + 32, 64, 2);
        put(p + 40, (size + sector - 1) / sector * sector, 8);
        put(p + 48, size, 8);
        put(p + 56, size, 8);
        std::copy(runs.begin(), runs.end(), p + 64);
        at += 80;
    }
    void save(Image& image, unsigned index) {
        Byte* b = raw.data();
        put(b + at, 0xffffffffu, 4);
        put(b + 24, at + 8, 4);
        put(b + 48, 0x1234, 2);
        for (unsigned i = 0; i < 2; ++i) {
            Byte* start = b + i * sector;
            std::memcpy(b + 50 + 2 * i, start + 510, 2);
            put(start + 510, 0x1234, 2);
            std::memcpy(image.mft(index, i * sector), start, sector);
        }
    }
};

Image fixture(const Bytes& small, const Bytes& large) {
    Image image;
    Entry mft(1), extension(1), bitmap(1);
    Bytes list(64);
    for (unsigned i : {0u, 32u}) {
        put(list.data() + i, 0x80, 4);
        put(list.data() + i + 4, 32, 2);
        put(list.data() + i + 22, 1, 2);
    }
    put(list.data() + 40, 33, 8);
    put(list.data() + 48, 1, 6);
    mft.attr(0x20, list);
    mft.data(0, 32, 24 * record, {0x11, 33, 4, 0});
    mft.save(image, 0);
    put(extension.raw.data() + 38, 1, 2);
    extension.data(33, 47, 0, {0x11, 15, 50, 0});
    extension.save(image, 1);
    bitmap.data(0, 0, 16, {0x11, 1, 85, 0});
    bitmap.save(image, 6);
    Byte* bits = image.bytes.data() + 85 * sector;
    std::fill_n(bits, 16, Byte(255));
    for (int c : {90, 100}) bits[c / 8] ^= Byte(1u << (c % 8));

    Entry resident;
    resident.name(L"SHORT.TXT", 2);
    resident.name(L"项目笔记.txt");
    resident.attr(0x80, small);
    resident.save(image, 16);
    Entry split;
    split.name(L"pieces.bin");
    split.data(0, 1, unsigned(large.size()), {0x11, 1, 100, 0x11, 1, 246, 0});
    split.save(image, 17);
    std::copy_n(large.data(), sector, image.bytes.data() + 100 * sector);
    std::copy(large.begin() + sector, large.end(), image.bytes.data() + 90 * sector);

    for (unsigned i = 18; i < 24; ++i) {
        Entry other(i == 18 ? 1 : 0);
        other.name(L"ignored.bin");
        if (i == 19) other.data(0, 0, 100, {0x11, 1, 101, 0}); // allocated
        else if (i == 20) other.data(0, 0, 100, {0x11, 1, 100, 0}, 0x4000);
        else if (i == 21) other.data(0, 0, 100, {0x01, 1, 0}); // sparse
        else if (i == 22) other.data(0, 1, 700, {0x11, 2, 127, 0}); // overrun
        else other.attr(0x80, small);
        other.save(image, i);
    }
    image.mft(23)[510] ^= 1; // torn write
    return image;
}

Bytes recover(Image& image, const File& file) {
    Bytes out;
    for (auto e : file.extents) {
        const size_t pos = out.size();
        out.resize(pos + e.length);
        image.read(e.offset, out.data() + pos, e.length);
    }
    require(out.size() == file.size, "extent length");
    return out;
}

// Back the second half of a 512 MiB logical disk with synthetic allocation
// pages only. The scan must never request the contents of these files.
void alternatingBitmapPages() {
    struct WideImage : Image {
        unsigned reads=0;
        bool reused=false;
        u64 size() const override { return 1048576ull*sector; }
        bool read(u64 at,void* dst,size_t n) override {
            if (at<bytes.size()) {
                require(n<=bytes.size()-at,"metadata read past backing store");
                return Image::read(at,dst,n);
            }
            require((at==bytes.size() || at==bytes.size()+65536) && n==65536,"bitmap window");
            ++reads;
            std::memset(dst,0,n);
            if (reused && at>bytes.size()) static_cast<Byte*>(dst)[401/8]|=1u<<(401%8);
            return true;
        }
    } img;
    img.bytes=fixture(Bytes(500),Bytes(700)).bytes;
    put(img.bytes.data()+40,img.size()/sector,8);
    Entry bitmap(1);
    bitmap.data(0,255,131072,{0x22,0,1,0x80,0,0});
    bitmap.save(img,6);
    std::vector<size_t> indices;
    for (unsigned i=0;i<8;++i) {
        const unsigned c=400+i+(i%2 ? 0x80000 : 0);
        Entry file;
        file.name(L"item"+std::to_wstring(i)+L".bin");
        file.data(0,0,100,{0x31,1,Byte(c),Byte(c>>8),Byte(c>>16),0});
        file.save(img,16+i);
        indices.push_back(i);
    }
    std::vector<File> files;
    auto stop=[] {return false;};
    scanNtfs(img,{stop,[](u64,u64){},[&](File f){files.push_back(std::move(f));}});
    require(files.size()==indices.size() && img.reads==2,"reuse alternating bitmap windows");
    img.reads=0;
    verifyRecords(img,files,indices,stop);
    require(img.reads==8,"live recheck should not cache alternating pages");
    img.reused=true;
    try { verifyRecords(img,files,indices,stop); }
    catch (const ScanError&) { return; }
    throw std::runtime_error("allocated cluster on a second bitmap page");
}

void run() {
    alternatingBitmapPages();
    Bytes small(500), large(700);
    for (size_t i = 0; i < small.size(); ++i) small[i] = Byte(3 * i + 5);
    for (size_t i = 0; i < large.size(); ++i) large[i] = Byte(7 * i + 9);
    Image image = fixture(small, large);
    bool cancelled = false;
    u64 progress = 0;
    std::vector<File> files;
    Hooks hooks{
        [&] { return cancelled; },
        [&](u64 done, u64 total) { require(done <= total && total, "progress"); progress = done; },
        [&](File f) { files.push_back(std::move(f)); }
    };
    scanNtfs(image, hooks);
    require(progress == 24 * record && files.size() == 2, "NTFS candidates");
    require(files[0].name == L"项目笔记.txt" && files[0].origin == Origin::Ntfs &&
            recover(image, files[0]) == small, "resident fixups or UTF-16 name");
    require(files[1].name == L"pieces.bin" && recover(image, files[1]) == large,
            "negative LCN delta or cluster padding");
    auto reused = image;
    reused.bytes[85 * sector + 90 / 8] |= 1 << (90 % 8);
    verifyRecords(image, files, {0,1}, hooks.cancelled);
    bool stale = false;
    try { verifyRecords(reused, files, {0,1}, hooks.cancelled); }
    catch (const ScanError&) { stale = true; }
    require(stale, "revalidate before live recovery");
    files.clear();
    scanNtfs(reused, hooks);
    require(files.size() == 1 && files[0].name == L"项目笔记.txt", "reject partially reused files");
    files.clear();
    auto overlapping = image;
    Entry corrupt;
    corrupt.name(L"repeated.bin");
    corrupt.data(0, 1, 700, {0x11, 1, 100, 0x11, 1, 0, 0});
    corrupt.save(overlapping, 17);
    scanNtfs(overlapping, hooks);
    require(files.size() == 1 && files[0].name == L"项目笔记.txt", "overlapping runs");
    auto reject = [&](Image& bad, size_t expected) {
        files.clear();
        try { scanNtfs(bad, hooks); }
        catch (const ScanError&) {
            require(files.size() == expected, "unexpected files on error");
            return;
        }
        throw std::runtime_error("expected NTFS error");
    };
    auto broken = image;
    broken.mft(6)[0] = 0;
    reject(broken, 1);
    broken = image;
    broken.mft(1)[16] = 2;
    reject(broken, 0);
    broken = image;
    put(broken.bytes.data() + 48, ~u64(0), 8);
    reject(broken, 0);
    hooks.found = [&](File f) { files.push_back(std::move(f)); cancelled = true; };
    scanNtfs(image, hooks);
    require(files.size() == 1 && progress == 0, "cancellation");
}
} // namespace

int main() {
    try { run(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    catch (const kaelo::ScanError& e) { std::wcerr << e.message << L'\n'; return 1; }
    return 0;
}
