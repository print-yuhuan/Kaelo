#pragma once

#include <cstdint>
#include <functional>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace kaelo {
using u64 = std::uint64_t;
using Byte = std::uint8_t;

// All offsets and byte counts are relative to the open volume or image.
struct Reader {
    virtual ~Reader() = default;
    virtual u64 size() const = 0;
    // Exact reads only. False means the range is unavailable or out of bounds.
    virtual bool read(u64 offset, void* dst, size_t count) = 0;
};

struct Extent {
    u64 offset = 0, length = 0;
};

enum class Origin { Ntfs, Fat, Signature };
struct File {
    std::wstring name;      // leaf only
    u64 size = 0;
    Origin origin = Origin::Signature;
    std::vector<Extent> extents; // in file order, may include final cluster padding
    // Shared UI descriptions. Only assign static storage, never a parsed
    // name or temporary string from a scan buffer.
    std::wstring_view note;
};

struct Hooks {
    std::function<bool()> cancelled;
    std::function<void(u64 done, u64 total)> progress;
    std::function<void(File)> found;
    bool verifying = false; // pre-export pass on a live volume
};

// Implementations return on cancellation. Throw ScanError for unsupported
// layouts, bad metadata or I/O errors, so partial scans are never called complete.
struct ScanError { std::wstring message; };
void scanNtfs(Reader&, const Hooks&);
void scanFat(Reader&, const Hooks&);
void carve(Reader&, const Hooks&);
}
