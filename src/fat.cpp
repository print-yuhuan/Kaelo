#include "scan.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <cwchar>
#include <unordered_set>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace kaelo {
namespace {
using u32 = std::uint32_t;

u32 le16(const Byte* p) { return p[0] | (u32(p[1]) << 8); }
u32 le32(const Byte* p) { return le16(p) | (le16(p + 2) << 16); }
u64 le64(const Byte* p) { return le32(p) | (u64(le32(p + 4)) << 32); }
bool powerOfTwo(u32 n) { return n && !(n & (n - 1)); }
u64 ceilDiv(u64 n, u64 d) { return n / d + (n % d != 0); }
struct Cancelled {};

void exact(Reader& source, u64 pos, void* p, size_t n) {
    if (pos > source.size() || n > source.size() - pos || !source.read(pos, p, n))
        throw ScanError{L"读取文件系统元数据失败，请检查设备或镜像是否完整。"};
}

// FAT entries and allocation bits are accessed repeatedly, including for long
// consecutive runs. Keep their windows separate from directory reads.
class Window {
    std::vector<Byte> buf = std::vector<Byte>(32 * 1024);
    u64 begin = 0, end = 0;
public:
    const Byte* at(Reader& r, u64 pos, size_t n) {
        if (pos >= r.size() || n > r.size() - pos)
            throw ScanError{L"分配表位置超出卷范围。"};
        if (pos < begin || pos + n > end) {
            begin = pos;
            end = pos + (std::min)(r.size() - pos, u64(buf.size()));
            exact(r, pos, buf.data(), size_t(end - pos));
        }
        return buf.data() + size_t(pos - begin);
    }
};

bool validLeaf(const std::wstring& s) {
    if (s.empty() || s.size() > 255 || s.back() == L'.' || s.back() == L' ') return false;
    bool high = false;
    for (wchar_t c : s) {
        if (high != (c >= 0xdc00 && c <= 0xdfff)) return false;
        high = c >= 0xd800 && c <= 0xdbff;
        if (c < 32 || c == 0xffff || std::wcschr(L"\"*/:<>?\\|", c)) return false;
    }
    return !high;
}

std::wstring shortName(const Byte* entry) {
    // Deletion replaces the first byte of the 8.3 alias with E5.
    char alias[12] = {'_'};
    int n = 1;
    for (int i = 1; i < 11; ++i) {
        Byte c = entry[i];
        if (c == ' ') continue;
        if (c < 32) return {};
        if (i == 8) alias[n++] = '.';
        if ((entry[12] & (i < 8 ? 8 : 16)) && c >= 'A' && c <= 'Z') c += 'a' - 'A';
        alias[n++] = char(c);
    }
#ifdef _WIN32
    wchar_t wide[12];
    int count = MultiByteToWideChar(CP_OEMCP, 0, alias, n, wide, 12);
    return std::wstring(wide, size_t(count));
#else
    std::wstring result;
    for (int i = 0; i < n; ++i) result += wchar_t(Byte(alias[i]));
    return result;
#endif
}

struct LongName {
    std::wstring name;
    Byte checksum = 0;

    // Deleted VFAT slots lose their ordinals. They still precede the alias
    // in reverse order, with a shared checksum and padding in the last part.
    void prepend(const Byte* e) {
        if (e[12] || le16(e + 26)) { name.clear(); return; }
        if (e[13] != checksum) name.clear();
        checksum = e[13];
        std::wstring part;
        bool end = false;
        for (int i : {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30}) {
            u32 ch = le16(e + i);
            if (end && ch == 0xffff) continue;
            if (end || ch == 0xffff) { name.clear(); return; }
            if (!ch) { end = true; name.clear(); }
            else part += wchar_t(ch);
        }
        name.insert(0, part);
        if (name.size() > 255) name.clear();
    }

    bool matches(const Byte* alias) const {
        if (!validLeaf(name)) return false;
        // Undo the VFAT checksum for the ten surviving alias bytes. Reject
        // values that could not have been a first byte before deletion.
        Byte first = checksum;
        for (int i = 10; i > 0; --i) {
            first = Byte(first - alias[i]);
            first = Byte((first << 1) | (first >> 7));
        }
        return first == 5 || (first > 32 && first != 0xe5 &&
            !std::strchr("\"*+,./:;<=>?[\\]|", first));
    }
};

struct Directory {
    u32 first;
    u64 length = 0;  // zero = follow FAT to end
    bool contiguous = false;
};

class Scanner {
    Reader& source;
    const Hooks& hooks;
    bool exfat = false, fat16 = false;
    u64 table = 0, heap = 0, clusterBytes = 0, fixedRoot = 0, rootBytes = 0;
    u32 clusterCount = 0, root = 0;
    u64 mirror = 0;
    Window fatWindow, secondary;
    std::vector<u32> bitmap;
    std::vector<Directory> dirs;
    std::unordered_set<u32> visited;
    std::vector<Byte> chunk = std::vector<Byte>(64 * 1024);

    void check() const {
        if (hooks.cancelled && hooks.cancelled()) throw Cancelled{};
    }
    bool valid(u32 c) const { return c >= 2 && c - 2 < clusterCount; }
    u64 offset(u32 c) const { return heap + (c - 2) * clusterBytes; }

    void boot() {
        std::array<Byte, 512> sector{};
        if (source.size() >= sector.size()) exact(source, 0, sector.data(), sector.size());
        const Byte* b = sector.data();
        const ScanError unknown{L"快速扫描支持 NTFS、FAT16、FAT32 和 exFAT 卷。请使用分区镜像或尝试深度扫描。"};
        const ScanError corrupt{L"卷的引导参数无效或镜像不完整，请尝试深度扫描。"};
        if (le16(b + 510) != 0xaa55) throw unknown;
        exfat = !std::memcmp(b + 3, "EXFAT   ", 8);
        u64 bps, sectors, fatStart, fatSectors, heapStart, copies, active = 0;
        if (exfat) {
            if (b[108] < 9 || b[108] > 12 || b[109] + b[108] > 25 || le16(b + 104) != 0x100)
                throw corrupt;
            bps = u64(1) << b[108];
            clusterBytes = bps << b[109];
            sectors = le64(b + 72);
            fatStart = le32(b + 80);
            fatSectors = le32(b + 84);
            heapStart = le32(b + 88);
            clusterCount = le32(b + 92);
            root = le32(b + 96);
            copies = b[110];
            active = b[106] & 1;
            if (clusterCount > 0xfffffff5u || !valid(root) || fatStart < 24) throw corrupt;
        } else {
            bps = le16(b + 11);
            if (bps < 512 || bps > 4096 || !powerOfTwo(u32(bps)) || !powerOfTwo(b[13]))
                throw unknown;
            clusterBytes = bps * b[13];
            fatStart = le16(b + 14);
            copies = b[16];
            rootBytes = le16(b + 17) * 32;
            sectors = le16(b + 19) ? le16(b + 19) : le32(b + 32);
            fat16 = le16(b + 22) != 0;
            fatSectors = fat16 ? le16(b + 22) : le32(b + 36);
            fixedRoot = (fatStart + copies * fatSectors) * bps;
            heapStart = fixedRoot / bps + ceilDiv(rootBytes, bps);
            if (heapStart >= sectors || fat16 != (rootBytes != 0)) throw corrupt;
            clusterCount = u32((sectors - heapStart) / b[13]);
            if (fat16) {
                if (clusterCount < 4085 || clusterCount >= 65525) throw unknown;
            } else {
                if (le16(b + 40) & 0x80) active = b[40] & 15;
                root = le32(b + 44);
                if (clusterCount > 0x0fffffee || !valid(root) || le16(b + 42)) throw corrupt;
            }
        }
        if (!fatStart || !clusterCount || !copies || copies > 2 || active >= copies ||
            sectors > source.size() / bps || heapStart >= sectors ||
            fatStart + copies * fatSectors > heapStart ||
            (u64(clusterCount) + 2) * (fat16 ? 2 : 4) > fatSectors * bps ||
            clusterCount > (sectors - heapStart) / (clusterBytes / bps))
            throw corrupt;
        table = (fatStart + active * fatSectors) * bps;
        if (!exfat && copies == 2 && (fat16 || !(b[40] & 0x80)))
            mirror = table + fatSectors * bps;
        heap = heapStart * bps;
        if (exfat) loadBitmap(Byte(active));
    }

    u32 fat(u32 c) {
        auto entry = [&](Window& window, u64 start) -> u32 {
            if (fat16) return le16(window.at(source, start + u64(c) * 2, 2));
            return le32(window.at(source, start + u64(c) * 4, 4)) &
                (exfat ? 0xffffffffu : 0x0fffffffu);
        };
        const u32 value = entry(fatWindow, table);
        if (mirror && value != entry(secondary, mirror))
            throw ScanError{L"镜像 FAT 表的记录不一致，无法确认数据簇是否空闲。"};
        return value;
    }

    u32 next(u32 c) {
        const u32 x = fat(c);
        const u32 eoc = exfat ? 0xfffffff8u : fat16 ? 0xfff8u : 0x0ffffff8u;
        if (x >= eoc) return 0;
        if (!valid(x) || x == eoc - 1) throw ScanError{L"目录或分配位图的簇链无效。"};
        return x;
    }

    Byte bits(u32 c) {
        const u64 i = (c - 2) / 8;
        return *secondary.at(source, offset(bitmap[size_t(i / clusterBytes)]) + i % clusterBytes, 1);
    }

    bool freeRun(u32 first, u64 count) {
        if (!valid(first) || count > clusterCount - (first - 2)) return false;
        u32 checks = 0;
        while (count) {
            if ((++checks & 4095) == 0) check();
            if (exfat) {
                const u32 shift = (first - 2) % 8;
                const u32 take = u32(std::min<u64>(8 - shift, count));
                if ((bits(first) >> shift) & ((1u << take) - 1)) return false;
                count -= take;
                first += take;
            } else {
                if (fat(first++) != 0) return false;
                --count;
            }
        }
        return true;
    }

    // Visit active directories only. Both VFAT and exFAT record groups may
    // cross a cluster boundary, so parser state belongs to the whole directory.
    template<class Consume>
    void walk(Directory d, Consume consume) {
        u32 c = d.first;
        for (;;) {
            check();
            u64 pos = fixedRoot, bytes = rootBytes;
            if (c) {
                if (!valid(c) || !visited.insert(c).second)
                    throw ScanError{L"目录簇链重复或超出卷边界。"};
                if (visited.size() > 4'000'000)
                    throw ScanError{L"目录过大，已停止快速扫描。"};
                if ((!exfat || !bitmap.empty()) && freeRun(c, 1))
                    throw ScanError{L"目录与文件系统的分配信息不一致。"};
                pos = offset(c);
                bytes = clusterBytes;
            }
            for (u64 i = 0; i < bytes; ) {
                check();
                const size_t n = size_t(std::min<u64>(chunk.size(), bytes - i));
                exact(source, pos + i, chunk.data(), n);
                for (size_t j = 0; j < n; j += 32) {
                    if (j % 4096 == 0) check();
                    if (chunk[j] == 0 || !consume(chunk.data() + j)) return;
                }
                i += n;
            }
            if (!c) return;
            if (d.length) {
                if (d.length <= clusterBytes) return;
                d.length -= clusterBytes;
            }
            c = d.contiguous ? c + 1 : next(c);
            if (!c) {
                if (d.length) throw ScanError{L"目录簇链提前结束。"};
                return;
            }
        }
    }

    void loadBitmap(Byte active) {
        const ScanError corrupt{L"exFAT 分配位图缺失或已损坏，无法确认数据簇是否空闲。"};
        u32 first = 0;
        u64 length = 0;
        walk({root}, [&](const Byte* e) {
            if (e[0] != 0x81 || (e[1] & 1) != active) return true;
            first = le32(e + 20);
            length = le64(e + 24);
            return false;
        });
        visited.clear();
        if (!valid(first) || length < ceilDiv(clusterCount, 8) ||
            ceilDiv(length, clusterBytes) != ceilDiv(clusterCount, 8 * clusterBytes)) throw corrupt;
        u32 c = first;
        for (u64 i = 0; i < length; i += clusterBytes) {
            if ((bitmap.size() % 4096) == 0) check();
            if (!valid(c)) throw corrupt;
            bitmap.push_back(c);
            c = next(c);
        }
        if (c) throw corrupt;
        for (u32 b : bitmap) {
            check();
            if (freeRun(b, 1)) throw corrupt;
        }
    }

    void queue(Directory dir) {
        if (!valid(dir.first) || dirs.size() >= 1'000'000)
            throw ScanError{L"子目录位置无效或数量超出扫描上限。"};
        dirs.push_back(dir);
    }

    void report(std::wstring name, u32 first, u64 length, bool alias) {
        check();
        if (!length || !validLeaf(name) || !freeRun(first, ceilDiv(length, clusterBytes))) return;
        File file;
        file.origin = Origin::Fat;
        file.name = std::move(name);
        file.size = length;
        file.extents.push_back({offset(first), length});
        static constexpr std::wstring_view notes[][2] = {
            {L"目录项已删除，数据簇空闲",L"目录项已删除，数据簇空闲。短文件名首字节以 _ 代替"},
            {L"数据簇空闲，按连续存储推测，碎片文件可能不完整",
             L"数据簇空闲，按连续存储推测，碎片文件可能不完整。短文件名首字节以 _ 代替"}
        };
        file.note = exfat ? L"exFAT · 分配位图显示数据簇空闲" : notes[length>clusterBytes][alias];
        hooks.found(std::move(file));
    }

    void classicDirectory(Directory d) {
        LongName lfn;
        walk(d, [&](const Byte* e) {
            const bool deleted = e[0] == 0xe5;
            if (deleted && e[11] == 0x0f) {
                lfn.prepend(e);
                return true;
            }
            if (!(e[11] & 0xc8)) { // skip volume labels, long slots and invalid flags
                const bool dir = (e[11] & 0x10) != 0;
                u32 first = le16(e + 26);
                if (!fat16) first |= (le16(e + 20) & 0xfff) << 16;
                if (!deleted && dir && e[0] != '.') queue({first});
                if (deleted && !dir) {
                    const bool alias = !lfn.matches(e);
                    report(alias ? shortName(e) : lfn.name, first, le32(e + 28), alias);
                }
            }
            lfn.name.clear();
            return true;
        });
    }

    void extendedDirectory(Directory d) {
        std::array<Byte, 19 * 32> records{};
        size_t filled = 0, wanted = 0;
        walk(d, [&](const Byte* e) {
            if (e[0] == 0x05 || e[0] == 0x85) {
                filled = 0;
                wanted = (1 + size_t(e[1])) * 32;
                if (wanted < 96 || wanted > records.size()) wanted = 0;
            }
            if (filled < wanted) {
                std::memcpy(records.data() + filled, e, 32);
                filled += 32;
                if (filled == wanted) extendedFile(records.data(), wanted);
            }
            return true;
        });
    }

    void extendedFile(const Byte* e, size_t bytes) {
        const bool deleted = e[0] == 0x05;
        const bool dir = (le16(e + 4) & 0x10) != 0;
        if (deleted == dir) return;
        const Byte* stream = e + 32;
        if (stream[0] != (deleted ? 0x40 : 0xc0)) return;
        // Deletion clears InUse bits without recomputing SetChecksum.
        unsigned sum = 0;
        for (size_t i = 0; i < bytes; ++i) {
            if (i == 2 || i == 3) continue;
            Byte b = e[i];
            if (i % 32 == 0) b |= 0x80;
            sum = (((sum >> 1) | (sum << 15)) + b) & 0xffff;
        }
        if (sum != le16(e + 2)) {
            if (dir) throw ScanError{L"exFAT 子目录校验失败。"};
            return;
        }
        const u32 first = le32(stream + 20);
        const u64 length = le64(stream + 24);
        const bool contiguous = (stream[1] & 2) != 0;
        if (dir) {
            if (!length || length % clusterBytes || length > clusterCount * clusterBytes)
                throw ScanError{L"exFAT 子目录长度无效。"};
            queue({first, length, contiguous});
            return;
        }
        // Without NoFatChain the surviving metadata does not reliably describe
        // a multi-cluster deleted file. Never copy uninitialised tail bytes.
        if ((!contiguous && length > clusterBytes) || le64(stream + 8) != length) return;
        std::wstring name;
        for (size_t i = 64; i < bytes && name.size() < stream[3]; i += 32) {
            if (e[i] != 0x41) return;
            for (size_t j = 2; j < 32 && name.size() < stream[3]; j += 2)
                name += wchar_t(le16(e + i + j));
        }
        if (name.size() == stream[3]) report(std::move(name), first, length, false);
    }

public:
    Scanner(Reader& r, const Hooks& h) : source(r), hooks(h) {}

    void run() {
        check();
        boot();
        dirs.push_back({root});
        for (size_t i = 0; i < dirs.size(); ++i) {
            if (hooks.progress) hooks.progress(i, dirs.size());
            if (exfat) extendedDirectory(dirs[i]);
            else classicDirectory(dirs[i]);
        }
        if (hooks.progress) hooks.progress(dirs.size(), dirs.size());
    }
};
} // namespace

void scanFat(Reader& source, const Hooks& hooks) {
    try {
        Scanner(source, hooks).run();
    } catch (const Cancelled&) {}
}
} // namespace kaelo
