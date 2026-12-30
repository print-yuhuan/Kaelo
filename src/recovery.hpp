#pragma once

#include "scan.hpp"
#include <filesystem>
#include <memory>

namespace kaelo {
namespace fs = std::filesystem;

struct Source {
    fs::path path;  // volume root (X:\) or a regular image file
    std::wstring label, format;
    u64 capacity = 0, available = 0;
    bool volume = false, removable = false;
    unsigned serial = 0;
};
std::vector<Source> volumes();
Source imageSource(const fs::path& path);
bool administrator();
std::unique_ptr<Reader> openSource(const Source& source);
void scan(Reader& input, bool deep, const Hooks& hooks);
// Optionally request a longer prefix once the initial header is available.
using ExtendPrefix = std::function<size_t(const std::vector<Byte>&)>;
using Stop = std::function<bool()>;
std::vector<Byte> prefix(Reader& input, const File& file, size_t limit, ExtendPrefix extend = {},
                         const Stop& stop = {});

using Progress = std::function<void(u64, u64)>;
void verifyRecords(Reader& input, const std::vector<File>& files,
                   const std::vector<size_t>& indices, const Stop& stop);
struct Report {
    size_t written = 0, failed = 0;
    u64 bytes = 0;
    bool cancelled = false;
    std::wstring details;
};
Report recover(Reader& input, const std::vector<File>& files,
               const std::vector<size_t>& indices, const fs::path& destination,
               const Stop& stop, const Progress& progress);
}
