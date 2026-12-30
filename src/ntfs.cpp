#include "scan.hpp"

#include <algorithm>
#include <array>
#include <cstring>
#include <utility>

namespace kaelo {
namespace {
using Buffer = std::vector<Byte>;

u64 little(const Byte* p, unsigned bytes) {
    u64 v = 0;
    while (bytes) v = (v << 8) | p[--bytes];
    return v;
}

unsigned word(const Byte* p) { return unsigned(little(p, 2)); }
unsigned dword(const Byte* p) { return unsigned(little(p, 4)); }
u64 quad(const Byte* p) { return little(p, 8); }

void readExact(Reader& input, u64 offset, void* dst, size_t bytes) {
    if (!input.read(offset, dst, bytes))
        throw ScanError{L"读取 NTFS 元数据失败，请检查设备或使用完整的分区镜像。"};
}

struct Layout {
    unsigned sector, cluster, record;
    u64 clusters, firstMft;

    explicit Layout(Reader& input) {
        Byte b[512];
        readExact(input, 0, b, sizeof b);
        const ScanError invalid{L"NTFS 引导记录无效或分区不完整，请改用深度扫描。"};
        if (std::memcmp(b + 3, "NTFS    ", 8) || word(b + 510) != 0xaa55) throw invalid;
        sector = word(b + 11);
        const unsigned sectors = b[13] >= 244 ? (1u << (256 - b[13])) : b[13];
        if (sector < 512 || sector > 4096 || (sector & (sector - 1)) ||
            !sectors || (sectors & (sectors - 1)) || quad(b + 40) > input.size() / sector)
            throw invalid;
        cluster = sector * sectors;
        clusters = quad(b + 40) / sectors;
        if (b[64] >= 128 && b[64] < 240) throw invalid;
        record = b[64] >= 240 ? (1u << (256 - b[64])) : b[64] * cluster;
        if (cluster > 2097152 || record < 512 || record > 65536 || (record & (record - 1)) ||
            !quad(b + 48) || quad(b + 48) >= clusters) throw invalid;
        firstMft = quad(b + 48) * cluster;
        if (record > clusters * cluster - firstMft) throw invalid;
    }
};

struct Attribute {
    const Byte* p = nullptr;
    unsigned length = 0;
    bool resident() const { return p && p[8] == 0; }
    unsigned size() const { return dword(p + 16); }
    const Byte* value() const { return p + word(p + 20); }
};

struct Record {
    Attribute data, list, name;
    unsigned usa = 0, stride = 0;
    bool special = false;

    bool parse(Byte* b, const Layout& disk) {
        if (std::memcmp(b, "FILE", 4) || dword(b + 28) != disk.record) return false;
        const unsigned used = dword(b + 24), count = word(b + 6);
        unsigned off = word(b + 20);
        usa = word(b + 4);
        stride = count == disk.record / 512 + 1 ? 512 : disk.sector;
        if (stride > disk.record || count != disk.record / stride + 1 ||
            usa < 42 || (usa & 1) || usa + 2 * count > std::min(stride - 2, off) ||
            (off & 7) || used > disk.record) return false;

        // USA (update sequence array) restores the two bytes at each sector end.
        // A mismatched sequence indicates an incomplete multi-sector write.
        for (unsigned i = 1; i < count; ++i) {
            Byte* tail = b + i * stride - 2;
            if (word(tail) != word(b + usa)) return false;
            std::memcpy(tail, b + usa + i * 2, 2);
        }
        while (off + 4 <= used) {
            const Byte* p = b + off;
            const unsigned type = dword(p);
            if (type == 0xffffffffu) return true;
            if (!type || off + 16 > used || p[8] > 1) return false;
            const unsigned len = dword(p + 4);
            if (len < (p[8] ? 64u : 24u) || len > used - off || (len & 7)) return false;
            off += len;
            if (p[9]) continue; // Only the unnamed stream is a file's primary content.
            Attribute a{p, len};
            if (a.resident()) {
                unsigned pos = word(p + 20);
                if (pos < 24 || pos > len || a.size() > len - pos) return false;
            }
            if (type == 0x80) {
                if (data.p) return false;
                data = a;
            } else if (type == 0x20) {
                if (list.p) return false;
                list = a;
            } else if (type == 0x10 && a.resident() && a.size() >= 36) {
                special = (dword(a.value() + 32) & 0x4e10) != 0;
            } else if (type == 0x30 && a.resident() && a.size() >= 68) {
                const Byte* v = a.value();
                if (v[64] && 66u + 2u * v[64] <= a.size() && v[65] <= 3 &&
                    (!name.p || name.value()[65] == 2)) name = a;
            } else if (type == 0xc0) return false; // reparse point
        }
        return false;
    }
};

// Runs are sorted by logical position. Physical cluster numbers may decrease.
struct Runs {
    struct Run { u64 pos, offset, length; };
    std::vector<Run> runs;
    u64 bytes = 0;

    bool append(Attribute a, const Layout& disk) {
        if (!a.p || a.resident() || word(a.p + 12) || word(a.p + 34) ||
            quad(a.p + 16) != bytes / disk.cluster) return false;
        unsigned off = word(a.p + 32);
        if (off < 64 || off >= a.length) return false;
        const u64 previous = bytes;
        u64 lcn = 0;
        while (off < a.length && a.p[off]) {
            const unsigned code = a.p[off++], n = code & 15, m = code >> 4;
            // Offset width zero denotes a sparse run. Never expose its disk bytes.
            if (!n || !m || n > 8 || m > 8 || n + m > a.length - off) return false;
            const u64 count = little(a.p + off, n);
            u64 delta = little(a.p + off + n, m);
            off += n + m;
            if (a.p[off - 1] & 128) {
                if (m < 8) delta |= ~u64(0) << (8 * m);
                const u64 back = ~delta + 1;
                if (back > lcn) return false;
                lcn -= back;
            } else {
                if (delta >= disk.clusters - lcn) return false;
                lcn += delta;
            }
            if (!lcn || !count || count > disk.clusters - lcn ||
                count > disk.clusters - bytes / disk.cluster || runs.size() >= 262144)
                return false;
            runs.push_back({bytes, lcn * disk.cluster, count * disk.cluster});
            bytes += count * disk.cluster;
        }
        return off < a.length && bytes > previous && quad(a.p + 24) == bytes / disk.cluster - 1;
    }

    bool overlaps() const {
        if (runs.size() < 2) return false;
        auto physical = runs;
        std::sort(physical.begin(), physical.end(),
            [](const Run& a, const Run& b) { return a.offset < b.offset; });
        for (size_t i = 1; i < physical.size(); ++i) {
            const auto& last = physical[i - 1];
            if (last.offset + last.length > physical[i].offset) return true;
        }
        return false;
    }

    template<class F>
    void visit(u64 start, u64 count, F consume) const {
        if (start > bytes || count > bytes - start)
            throw ScanError{L"NTFS 数据段不完整，请改用深度扫描。"};
        auto it = std::lower_bound(runs.begin(), runs.end(), start,
            [](const Run& r, u64 index) { return r.pos + r.length <= index; });
        while (count) {
            const u64 within = start - it->pos;
            const u64 take = std::min(count, it->length - within);
            consume(it->offset + within, take);
            start += take;
            count -= take;
            ++it;
        }
    }

    void read(Reader& input, u64 start, Byte* dest, size_t count) const {
        visit(start, count, [&](u64 offset, u64 length) {
            readExact(input, offset, dest, size_t(length));
            dest += length;
        });
    }
};

// Follow continuation records only for the two live system streams. References
// to extension records of deleted files may have been recycled independently.
u64 systemStream(Reader& input, const Hooks& hooks, const Layout& disk,
                 const Runs& mft, u64 number, const Byte* base, Runs& out) {
    const ScanError invalid{number ? L"无法核对 NTFS 簇分配位图，已跳过外部数据。"
                                   : L"NTFS 主文件表不完整或不受支持，请改用深度扫描。"};
    Buffer record(base, base + disk.record);
    Record r;
    if (!r.parse(record.data(), disk) || word(base + 22) != 1 || quad(base + 32) ||
        !out.append(r.data, disk)) throw invalid;
    const u64 size = quad(r.data.p + 56);
    if (!size || size > quad(r.data.p + 48) || size > disk.clusters * disk.cluster)
        throw invalid;
    if (out.bytes >= size) return size;
    if (!r.list.p || word(r.list.p + 12)) throw invalid;
    Buffer entries;
    if (r.list.resident()) {
        entries.assign(r.list.value(), r.list.value() + r.list.size());
    } else {
        Runs list;
        const u64 len = quad(r.list.p + 48);
        if (len > 4 * 1024 * 1024 || len > quad(r.list.p + 56) || !list.append(r.list, disk))
            throw invalid;
        entries.resize(size_t(len));
        list.read(input, 0, entries.data(), entries.size());
    }
    for (size_t pos = 0; pos + 26 <= entries.size();) {
        if (hooks.cancelled()) return 0;
        const Byte* p = entries.data() + pos;
        const unsigned len = word(p + 4);
        if (len < 26 || len > entries.size() - pos) throw invalid;
        pos += len;
        if (dword(p) != 0x80 || p[6] || !quad(p + 8)) continue;
        const u64 index = little(p + 16, 6);
        if (index >= mft.bytes / disk.record || quad(p + 8) != out.bytes / disk.cluster)
            throw invalid;
        Byte* b = record.data();
        mft.read(input, index * disk.record, b, record.size());
        Record extension;
        if (!extension.parse(b, disk) || word(b + 22) != 1 ||
            word(b + 16) != word(p + 22) || little(b + 32, 6) != number ||
            word(b + 38) != word(base + 16) || !out.append(extension.data, disk))
            throw invalid;
        if (out.bytes >= size) return size;
    }
    throw invalid;
}

class Bitmap {
    Runs stream;
    struct Page {
        u64 start=0;
        Buffer bytes;
        bool covers(u64 at) const { return at>=start && at-start<bytes.size(); }
    };
    std::array<Page,8> pages;
    size_t current=0;
    u64 size = 0;
public:
    // Nearby MFT entries often refer to alternating allocation pages.
    // Keep at most 512 KiB within one MFT read. Across batches (and for
    // live revalidation) keep only the previous single-page window.
    void beginBatch() {
        for(size_t i=0;i<pages.size();++i) if(i!=current) pages[i].bytes.clear();
    }
    void open(Reader& input, const Hooks& hooks, const Layout& disk, const Runs& mft) {
        Buffer b(disk.record);
        mft.read(input, 6ull * disk.record, b.data(), b.size());
        size = systemStream(input, hooks, disk, mft, 6, b.data(), stream);
        if (!hooks.cancelled() && (size < (disk.clusters + 7) / 8 || stream.overlaps()))
            throw ScanError{L"NTFS 簇分配位图缺失，无法确认数据簇是否已被占用。"};
    }

    bool free(Reader& input, const Hooks& hooks, u64 first, u64 count) {
        const u64 end = first + count;
        for (u64 i = first / 8; i <= (end - 1) / 8; ++i) {
            if (!pages[current].covers(i)) {
                if (hooks.cancelled()) return false;
                constexpr u64 block = 64 * 1024;
                current = hooks.verifying ? 0 : size_t(i/block % pages.size());
                auto& page=pages[current];
                if (!page.covers(i)) {
                    page.start = i - i % block;
                    page.bytes.resize(size_t(std::min(block, size - page.start)));
                    stream.read(input, page.start, page.bytes.data(), page.bytes.size());
                }
            }
            const auto& page=pages[current];
            const unsigned bits = page.bytes[size_t(i - page.start)];
            if (!bits) continue;
            unsigned mask = 255;
            if (i == first / 8) mask &= 255u << (first % 8);
            if (i == end / 8) mask &= (1u << (end % 8)) - 1;
            if (bits & mask) return false;
        }
        return true;
    }
};

void residentExtents(File& file, const Record& r, const Runs& mft, const Byte* b, u64 pos) {
    // Recovery re-reads the raw source, so map bytes covered by USA fixups
    // back to their actual stored position, even if a record spans MFT runs.
    unsigned at = unsigned(r.data.value() - b), remaining = r.data.size();
    while (remaining) {
        const unsigned within = at % r.stride;
        const bool tail = within >= r.stride - 2;
        const unsigned stored = tail ? r.usa + 2 * (at / r.stride + 1) + within - (r.stride - 2) : at;
        const unsigned length = std::min(remaining, r.stride - within - (tail ? 0 : 2));
        mft.visit(pos + stored, length, [&](u64 offset, u64 len) {
            file.extents.push_back({offset, len});
        });
        remaining -= length;
        at += length;
    }
}

bool fileName(File& file, const Attribute& attr) {
    const Byte* v = attr.value();
    if (dword(v + 56) & 0x10004e10) return false;
    bool low = false;
    for (unsigned i = 0; i < v[64]; ++i) {
        const auto c = wchar_t(word(v + 66 + 2 * i));
        if (c < 32 || c == L'/' || c == L'\\' || c == L':' ||
            low != (c >= 0xdc00 && c <= 0xdfff)) return false;
        low = c >= 0xd800 && c <= 0xdbff;
        file.name.push_back(c);
    }
    return !low && file.name != L"." && file.name != L"..";
}
} // namespace

void scanNtfs(Reader& input, const Hooks& hooks) {
    if (hooks.cancelled()) return;
    const Layout disk(input);
    Buffer block(disk.record);
    readExact(input, disk.firstMft, block.data(), block.size());
    Runs mft;
    const u64 size = systemStream(input, hooks, disk, mft, 0, block.data(), mft);
    if (hooks.cancelled()) return;
    if (size % disk.record || size < 16ull * disk.record ||
        mft.runs.front().offset != disk.firstMft || mft.overlaps())
        throw ScanError{L"NTFS 主文件表的大小或位置无效。"};
    Bitmap bitmap;
    bool checked = false;
    std::wstring warning;
    block.resize(1024 * 1024);
    hooks.progress(0, size);
    for (u64 pos = 0; pos < size;) {
        if (hooks.cancelled()) return;
        const size_t length = size_t(std::min<u64>(size - pos, block.size()));
        mft.read(input, pos, block.data(), length);
        bitmap.beginBatch();
        for (size_t off = 0; off < length; off += disk.record) {
            if (hooks.cancelled()) return;
            Byte* b = block.data() + off;
            if (pos + off < 16ull * disk.record || word(b + 22) || quad(b + 32)) continue;
            Record r;
            File file;
            if (!r.parse(b, disk) || !r.data.p || !r.name.p || r.list.p || r.special ||
                word(r.data.p + 12) || !fileName(file, r.name)) continue;
            file.origin = Origin::Ntfs;
            if (r.data.resident()) {
                file.size = r.data.size();
                if (!file.size) continue;
                residentExtents(file, r, mft, b, pos + off);
                file.note = L"文件内容保留在 NTFS 主文件表中";
            } else {
                Runs data;
                file.size = quad(r.data.p + 48);
                if (!file.size || file.size != quad(r.data.p + 56) ||
                    !data.append(r.data, disk) || file.size > data.bytes ||
                    data.bytes - file.size >= disk.cluster || data.overlaps()) continue;
                if (!checked) {
                    checked = true;
                    try { bitmap.open(input, hooks, disk, mft); }
                    catch (const ScanError& err) { warning = err.message; }
                }
                if (!warning.empty() || hooks.cancelled()) continue;
                for (auto& run : data.runs) {
                    if (!bitmap.free(input, hooks, run.offset / disk.cluster, run.length / disk.cluster))
                        break;
                    file.extents.push_back({run.offset, std::min(run.length, file.size - run.pos)});
                }
                if (file.extents.size() != data.runs.size()) continue;
                file.note = L"扫描时数据簇未占用，内容可能已被覆盖或清除";
            }
            hooks.found(std::move(file));
        }
        pos += length;
        hooks.progress(pos, size);
    }
    if (!warning.empty()) throw ScanError{warning};
}
} // namespace kaelo
