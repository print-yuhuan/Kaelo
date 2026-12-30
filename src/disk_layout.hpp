#pragma once
#include "scan.hpp"
#include <algorithm>
#include <windows.h>
#include <winioctl.h>

namespace kaelo::disk {
struct ReadWindow {
    u64 start;
    DWORD skip;
    DWORD size;
};

// Callers first bound the request by the partition length and buffer size.
// Physical reads must start and end on whole logical sectors, including the
// small unaligned reads used by NTFS resident streams and the FAT parsers.
inline ReadWindow window(u64 offset, DWORD count, DWORD sector) {
    const DWORD head = DWORD(offset % sector);
    return {offset - head, head, ((head + count + sector - 1) / sector) * sector};
}

inline void independent(const std::vector<DWORD>& source, const std::vector<DWORD>& target) {
    if (source.empty() || target.empty())
        throw ScanError{L"无法核对物理磁盘，请选择其他目标位置。"};
    for (auto id : target)
        if (std::find(source.begin(), source.end(), id) != source.end())
            throw ScanError{L"目标目录与源分区在同一块物理磁盘上，请换一块磁盘保存。"};
}

inline void requirePhysical(STORAGE_BUS_TYPE bus) {
    if (bus == BusTypeFileBackedVirtual || bus == BusTypeSpaces || bus == BusTypeVirtual ||
        bus == BusTypeUnknown)
        throw ScanError{L"无法确认磁盘的底层位置，请使用独立物理磁盘或扫描镜像。"};
}
}
