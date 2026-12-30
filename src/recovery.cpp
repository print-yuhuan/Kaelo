#include "recovery.hpp"
#include "disk_layout.hpp"

#include <windows.h>
#include <objbase.h>
#include <winioctl.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <cwctype>
#include <limits>
#include <map>
#include <unordered_map>

namespace kaelo {
namespace {
using std::wstring;
using std::to_wstring;
constexpr DWORD chunk = 1024 * 1024;

struct Handle {
    HANDLE h;
    explicit Handle(HANDLE value) : h(value) {}
    ~Handle() { if (*this) CloseHandle(h); }
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    explicit operator bool() const { return h && h != INVALID_HANDLE_VALUE; }
};

[[noreturn]] void error(wstring what, DWORD code = GetLastError()) {
    wchar_t why[512]{};
    FormatMessageW(FORMAT_MESSAGE_FROM_SYSTEM | FORMAT_MESSAGE_IGNORE_INSERTS, nullptr,
                   code, 0, why, DWORD(std::size(why)), nullptr);
    throw ScanError{what + L"（" + to_wstring(code) + L"）" + why};
}

wstring volumeDevice(const fs::path& path) {
    const auto& root = path.native();
    if (root.size() != 3 || root[0] < 'A' || root[0] > 'Z' || root.substr(1) != L":\\")
        throw ScanError{L"请选择本地磁盘分区。"};
    return L"\\\\.\\" + root.substr(0, 2);
}

void requireRegular(const fs::path& path) {
    const auto& p = path.native();
    if (!path.is_absolute() || p.find(L"\\\\.\\") == 0 || p.find(L"\\\\?\\") == 0 ||
        p.find(L':', 2) != wstring::npos)
        throw ScanError{L"请选择普通的磁盘镜像文件。"};
}

std::vector<DWORD> diskNumbers(HANDLE handle) {
    alignas(VOLUME_DISK_EXTENTS) Byte buf[sizeof(VOLUME_DISK_EXTENTS) + 127 * sizeof(DISK_EXTENT)]{};
    DWORD count = 0;
    auto* list = reinterpret_cast<VOLUME_DISK_EXTENTS*>(buf);
    if (!DeviceIoControl(handle, IOCTL_VOLUME_GET_VOLUME_DISK_EXTENTS, nullptr, 0, buf, sizeof buf,
                         &count, nullptr) || !list->NumberOfDiskExtents || list->NumberOfDiskExtents > 128 ||
        count < offsetof(VOLUME_DISK_EXTENTS, Extents) + sizeof(DISK_EXTENT) * list->NumberOfDiskExtents)
        throw ScanError{L"无法核对物理磁盘，请将文件恢复到另一块本地磁盘。"};
    std::vector<DWORD> result;
    for (DWORD i = 0; i < list->NumberOfDiskExtents; ++i)
        result.push_back(list->Extents[i].DiskNumber);
    return result;
}

// Keep the original handle open through preview and recovery. A replacement
// image or reconnected device at the same path must never supply the bytes.
class Input final : public Reader {
    Handle handle;
    u64 length = 0;
    static constexpr u64 unknown = std::numeric_limits<u64>::max();
    u64 cursor = unknown;
    DWORD sector = 1;
    struct Release { void operator()(Byte* p) const { VirtualFree(p, 0, MEM_RELEASE); } };
    std::unique_ptr<Byte, Release> aligned;
public:
    const bool live;
    explicit Input(const Source& s)
        : handle(CreateFileW(s.volume ? volumeDevice(s.path).c_str() : s.path.c_str(), GENERIC_READ,
                             s.volume ? FILE_SHARE_READ | FILE_SHARE_WRITE : FILE_SHARE_READ,
                             nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr)), live(s.volume) {
        if (!handle) {
            const auto code = GetLastError();
            if (live && code == ERROR_ACCESS_DENIED)
                throw ScanError{L"分区读取被拒绝。请以管理员身份运行 Kaelo，或选择磁盘镜像。"};
            error(L"无法打开数据源", code);
        }
        LARGE_INTEGER size{};
        if (live) {
            DWORD received = 0, serial = 0;
            if (!GetVolumeInformationW(s.path.c_str(), nullptr, 0, &serial, nullptr, nullptr, nullptr, 0)
                || serial != s.serial)
                throw ScanError{L"分区已更换或暂时不可用，请刷新磁盘列表。"};
            DWORD blocks, free, total;
            if (!GetDiskFreeSpaceW(s.path.c_str(), &blocks, &sector, &free, &total) ||
                sector < 512 || sector > 65536 || (sector & (sector - 1)))
                throw ScanError{L"无法确认分区的扇区大小。"};
            if (!DeviceIoControl(handle.h, IOCTL_DISK_GET_LENGTH_INFO, nullptr, 0, &size,
                                 sizeof size, &received, nullptr))
                error(L"无法读取分区长度");
            // Include final sectors reserved by the file system in raw reads.
            // This applies only to our read handle. No lock or dismount.
            DeviceIoControl(handle.h, FSCTL_ALLOW_EXTENDED_DASD_IO, nullptr, 0, nullptr, 0,
                            &received, nullptr);
            aligned.reset(static_cast<Byte*>(VirtualAlloc(nullptr, chunk + 2 * sector,
                                                          MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE)));
            if (!aligned) error(L"无法分配读取缓冲区");
        } else {
            BY_HANDLE_FILE_INFORMATION info{};
            if (GetFileType(handle.h) != FILE_TYPE_DISK || !GetFileInformationByHandle(handle.h, &info) ||
                info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY || !GetFileSizeEx(handle.h, &size))
                throw ScanError{L"无法读取镜像文件属性。"};
            if (u64(size.QuadPart) != s.capacity) throw ScanError{L"镜像大小已改变，请重新选择镜像。"};
        }
        if (size.QuadPart <= 0 || size.QuadPart % sector) throw ScanError{L"数据源为空或长度无效。"};
        length = u64(size.QuadPart);
    }
    u64 size() const override { return length; }
    std::vector<DWORD> disks() const { return diskNumbers(handle.h); }

    bool read(u64 offset, void* dst, size_t count) override {
        if (offset > length || count > length - offset) return false;
        auto* out = static_cast<Byte*>(dst);
        while (count) {
            DWORD n = DWORD(std::min<size_t>(chunk, count));
            auto request = disk::window(offset, n, sector);
            LARGE_INTEGER pos{};
            pos.QuadPart = request.start;
            DWORD got = 0;
            // The session gives the handle to one worker at a time. A full
            // synchronous read already moves it to the next physical sector.
            if ((cursor != request.start && !SetFilePointerEx(handle.h, pos, nullptr, FILE_BEGIN)) ||
                !ReadFile(handle.h, live ? aligned.get() : out, request.size, &got, nullptr) || got != request.size) {
                cursor = unknown;
                return false;
            }
            cursor = request.start + request.size;
            if (live) std::memcpy(out, aligned.get() + request.skip, n);
            out += n;
            count -= n;
            offset += n;
        }
        return true;
    }
};

wstring finalFolder(const Handle& dir, bool localOnly) {
    const DWORD flags = FILE_NAME_NORMALIZED | (localOnly ? VOLUME_NAME_GUID : VOLUME_NAME_DOS);
    wstring path(32768, 0);
    DWORD n = GetFinalPathNameByHandleW(dir.h, path.data(), DWORD(path.size()), flags);
    if (!n || n >= path.size()) throw ScanError{L"无法确认目标目录的实际位置，请选择本地磁盘上的文件夹。"};
    path.resize(n);
    if (path.back() != L'\\') path += L'\\';
    return path;
}

// A mounted VHD may be backed by a file that grows on the source drive even
// though the volume reports a different disk number. Query metadata only.
void checkBacking(DWORD disk) {
    const auto device = L"\\\\.\\PhysicalDrive" + to_wstring(disk);
    Handle drive(CreateFileW(device.c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                             nullptr, OPEN_EXISTING, 0, nullptr));
    STORAGE_PROPERTY_QUERY query{};
    query.PropertyId = StorageDeviceProperty;
    query.QueryType = PropertyStandardQuery;
    alignas(STORAGE_DEVICE_DESCRIPTOR) Byte storage[4096]{};
    DWORD bytes = 0;
    if (!drive || !DeviceIoControl(drive.h, IOCTL_STORAGE_QUERY_PROPERTY, &query, sizeof query,
                                   storage, sizeof storage, &bytes, nullptr) ||
        bytes < offsetof(STORAGE_DEVICE_DESCRIPTOR, RawDeviceProperties))
        throw ScanError{L"无法确认磁盘类型，请使用可识别的本地物理磁盘，或先制作镜像。"};
    disk::requirePhysical(reinterpret_cast<STORAGE_DEVICE_DESCRIPTOR*>(storage)->BusType);
}

void differentDisk(const Input& input, const wstring& dir) {
    const auto end = dir.find(L'}');
    if (dir.find(L"\\\\?\\Volume{") != 0 || end == wstring::npos)
        throw ScanError{L"无法确认目标分区，请选择本地目录。"};
    Handle dest(CreateFileW(dir.substr(0, end + 1).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            nullptr, OPEN_EXISTING, 0, nullptr));
    if (!dest) error(L"无法访问目标分区");
    auto source = input.disks();
    const auto target = diskNumbers(dest.h);
    disk::independent(source, target);
    for (auto id : source) checkBacking(id);
    for (auto id : target) checkBacking(id);
}

wstring safeName(wstring name) {
    for (auto& c : name)
        if (c < 32 || std::wcschr(L"<>:\"/\\|?*", c) || (c >= 0x202a && c <= 0x202e) ||
            (c >= 0x2066 && c <= 0x2069)) c = L'_';
    while (!name.empty() && (name.back() == L'.' || name.back() == L' ')) name.pop_back();
    if (name.empty()) name = L"Kaelo";
    wstring base = name.substr(0, name.find(L'.'));
    while (!base.empty() && base.back() == L' ') base.pop_back();
    for (auto& c : base) c = wchar_t(std::towupper(c));
    if (base == L"CON" || base == L"NUL" || base == L"AUX" || base == L"PRN" ||
        base == L"CONIN$" || base == L"CONOUT$" ||
        (base.size() == 4 && (base.substr(0,3) == L"COM" || base.substr(0,3) == L"LPT")
         && std::wcschr(L"0123456789¹²³", base[3]))) name.insert(0, 1, L'_');
    if (name.size() > 224) {
        auto ext = fs::path(name).extension().wstring();
        name.resize(192);
        if (name.back() >= 0xd800 && name.back() <= 0xdbff) name.pop_back();
        if (ext.size() <= 32) name += ext;
    }
    return name;
}

void validate(const Reader& input, const File& file) {
    u64 rest = file.size;
    if (!rest) throw ScanError{L"文件长度无效。"};
    for (auto e : file.extents) {
        if (!e.length || e.offset > input.size() || e.length > input.size() - e.offset)
            throw ScanError{L"文件数据超出源范围。"};
        rest -= std::min(rest, e.length);
    }
    if (rest) throw ScanError{L"文件数据段不完整。"};
}

template<class Accept>
bool transfer(Reader& input, const File& file, u64 count, Byte* buffer, const Stop& stop, Accept accept) {
    validate(input, file);
    for (auto e : file.extents) {
        while (count && e.length) {
            if (stop()) return false;
            const DWORD n = DWORD(std::min<u64>({chunk, e.length, count}));
            if (!input.read(e.offset, buffer, n)) throw ScanError{L"源数据读取失败，请检查介质连接。"};
            accept(buffer, n);
            count -= n;
            e.offset += n;
            e.length -= n;
        }
        if (!count) break;
    }
    return !stop();
}

// Only commit complete files. Deletion on error acts on our own, still-open
// temporary handle and never on a path supplied by a file-system record.
class Output {
    Handle handle;
    bool committed = false;
    static HANDLE create(const wstring& folder) {
        GUID id{};
        wchar_t guid[40]{};
        if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, guid, 40))
            throw ScanError{L"无法生成临时文件名。"};
        return CreateFileW((folder + L".kaelo-" + guid + L".partial").c_str(), GENERIC_WRITE | DELETE,
                           0, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    }
public:
    explicit Output(const wstring& folder) : handle(create(folder)) {
        if (!handle) error(L"无法在目标目录新建文件");
    }
    ~Output() {
        if (!committed) {
            FILE_DISPOSITION_INFO remove{TRUE};
            SetFileInformationByHandle(handle.h, FileDispositionInfo, &remove, sizeof remove);
        }
    }
    void write(const Byte* p, DWORD n) {
        DWORD wrote = 0;
        if (!WriteFile(handle.h, p, n, &wrote, nullptr) || wrote != n) error(L"写入失败");
    }
    void finish(const wstring& folder, const wstring& name, unsigned& next) {
        if (!FlushFileBuffers(handle.h)) error(L"写入未完成");
        const fs::path leaf(name);
        for (unsigned tries = 0; tries < 10000; ++tries) {
            const wstring file = next ? leaf.stem().wstring() + L" (" + to_wstring(next) + L")" +
                                         leaf.extension().wstring() : name;
            ++next;
            const auto path = folder + file;
            const DWORD length = DWORD(path.size() * sizeof(wchar_t));
            std::vector<Byte> buffer(sizeof(FILE_RENAME_INFO) + length);
            auto* info = reinterpret_cast<FILE_RENAME_INFO*>(buffer.data());
            info->ReplaceIfExists = FALSE;
            info->FileNameLength = length;
            std::memcpy(info->FileName, path.c_str(), length);
            if (SetFileInformationByHandle(handle.h, FileRenameInfo, info, DWORD(buffer.size()))) {
                committed = true;
                return;
            }
            const DWORD code = GetLastError();
            if (code != ERROR_ALREADY_EXISTS && code != ERROR_FILE_EXISTS &&
                GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) error(L"无法保存文件", code);
        }
        throw ScanError{L"同名文件过多，请换一个空文件夹。"};
    }
};
} // namespace

bool administrator() {
    Handle token([] { HANDLE h = nullptr; OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &h); return h; }());
    TOKEN_ELEVATION status{};
    DWORD bytes = 0;
    return token && GetTokenInformation(token.h, TokenElevation, &status, sizeof status, &bytes)
           && status.TokenIsElevated;
}

std::vector<Source> volumes() {
    std::vector<Source> list;
    const DWORD drives = GetLogicalDrives();
    DWORD oldMode = 0;
    SetThreadErrorMode(SEM_FAILCRITICALERRORS, &oldMode);
    for (unsigned i = 0; i < 26; ++i) {
        if (!(drives & (1u << i))) continue;
        wstring root = L"A:\\";
        root[0] += wchar_t(i);
        UINT type = GetDriveTypeW(root.c_str());
        if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE) continue;
        wchar_t label[261]{}, format[64]{};
        ULARGE_INTEGER capacity{}, available{};
        DWORD serial = 0;
        if (!GetVolumeInformationW(root.c_str(), label, 261, &serial, nullptr, nullptr, format, 64) ||
            !GetDiskFreeSpaceExW(root.c_str(), nullptr, &capacity, &available) || !capacity.QuadPart) continue;
        const bool usb = type == DRIVE_REMOVABLE;
        list.push_back({root, *label ? label : (usb ? L"可移动磁盘" : L"本地磁盘"), format,
                        capacity.QuadPart, available.QuadPart, true, usb, serial});
    }
    SetThreadErrorMode(oldMode, nullptr);
    return list;
}

Source imageSource(const fs::path& path) {
    requireRegular(path);
    std::error_code ec;
    const u64 bytes = fs::file_size(path, ec);
    if (ec || !bytes || !fs::is_regular_file(path, ec))
        throw ScanError{L"请选择可读取的非空磁盘镜像。"};
    return {path, path.filename().wstring(), L"镜像", bytes};
}

std::unique_ptr<Reader> openSource(const Source& source) {
    if (!source.volume) requireRegular(source.path);
    return std::make_unique<Input>(source);
}

void scan(Reader& input, bool deep, const Hooks& hooks) {
    if (deep) return carve(input, hooks);
    Byte header[11]{};
    if (input.size() >= sizeof header && !input.read(0, header, sizeof header))
        throw ScanError{L"无法读取引导扇区。"};
    if (!std::memcmp(header + 3, "NTFS    ", 8)) scanNtfs(input, hooks);
    else scanFat(input, hooks);
}

std::vector<Byte> prefix(Reader& input, const File& file, size_t limit, ExtendPrefix extend, const Stop& stop) {
    validate(input, file);
    std::vector<Byte> bytes(std::min(file.size, u64(limit)));
    size_t used = 0;
    for (auto extent : file.extents) {
        while (extent.length && used < bytes.size()) {
            if (stop && stop()) return {};
            const size_t n = std::min<u64>({chunk, extent.length, bytes.size()-used});
            if (!input.read(extent.offset, bytes.data()+used, n))
                throw ScanError{L"源数据读取失败，请检查介质连接。"};
            extent.offset += n;
            extent.length -= n;
            used += n;
            if (used == bytes.size() && used < file.size && extend) {
                if (stop && stop()) return {};
                const auto target = std::min(file.size, u64(extend(bytes)));
                if (target > used) bytes.resize(target);
                extend = {};
            }
        }
        if (used == bytes.size()) break;
    }
    return bytes;
}

// A live, mounted source may have allocated the clusters since the first scan.
// Check again before opening any output. Images are held deny-write instead.
void verifyRecords(Reader& input, const std::vector<File>& files,
                   const std::vector<size_t>& indices, const Stop& stop) {
    // Files stay immutable for the entire export. Reference the existing
    // names instead of copying every name twice during record verification.
    std::multimap<std::pair<u64,std::wstring_view>, const File*> wanted;
    for (auto index : indices) {
        const auto& f = files.at(index);
        if (f.origin != Origin::Signature) {
            validate(input, f);
            wanted.emplace(std::make_pair(f.extents.front().offset,std::wstring_view(f.name)), &f);
        }
    }
    if (wanted.empty()) return;
    scan(input, false, {
        [&]{ return wanted.empty() || stop(); },
        [](u64,u64){},
        [&](File candidate) {
            auto range = wanted.equal_range({candidate.extents.front().offset, candidate.name});
            for (auto it = range.first; it != range.second; ++it) {
                const auto& f = *it->second;
                if (candidate.size == f.size && candidate.origin == f.origin &&
                    std::equal(f.extents.begin(), f.extents.end(),
                               candidate.extents.begin(), candidate.extents.end(),
                               [](Extent a, Extent b){return a.offset == b.offset && a.length == b.length;})) {
                    wanted.erase(it);
                    break;
                }
            }
        },
        true
    });
    if (!wanted.empty() && !stop())
        throw ScanError{L"部分删除记录已改变或数据簇被重新占用。请重新扫描后再恢复。"};
}

Report recover(Reader& input, const std::vector<File>& files, const std::vector<size_t>& indices,
               const fs::path& destination, const Stop& stop, const Progress& progress) {
    if (indices.empty()) throw ScanError{L"请先勾选需要恢复的文件。"};
    const auto* source = dynamic_cast<Input*>(&input);
    const bool live = source && source->live;
    Handle dir(CreateFileW(destination.c_str(), FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           nullptr, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, nullptr));
    if (!dir) error(L"无法打开目标目录");
    const auto folder = finalFolder(dir, live);
    if (live) differentDisk(*source, folder);
    u64 total = 0, done = 0;
    for (size_t i : indices) {
        if (i >= files.size() || files[i].size > std::numeric_limits<u64>::max() - total)
            throw ScanError{L"所选文件数据无效。"};
        validate(input, files[i]);
        total += files[i].size;
    }
    ULARGE_INTEGER available{};
    if (!GetDiskFreeSpaceExW(folder.c_str(), &available, nullptr, nullptr)) error(L"无法核对剩余空间");
    if (total > available.QuadPart) throw ScanError{L"目标磁盘剩余空间不足。"};
    Report report;
    if (live) verifyRecords(input, files, indices, stop);
    if (stop()) { report.cancelled = true; return report; }
    std::vector<Byte> buffer(chunk);
    std::unordered_map<wstring, unsigned> suffixes;
    progress(0, total);
    for (size_t i : indices) {
        if (stop()) { report.cancelled = true; break; }
        const auto& f = files[i];
        u64 start = done;
        try {
            const auto name = safeName(f.name);
            Output out(folder);
            if (!transfer(input, f, f.size, buffer.data(), stop, [&](Byte* data, DWORD n) {
                out.write(data, n);
                progress(done += n, total);
            })) { report.cancelled = true; break; }
            out.finish(folder, name, suffixes[name]);
            ++report.written;
            report.bytes += f.size;
        } catch (const ScanError& e) {
            if (++report.failed <= 10) report.details += safeName(f.name) + L"  ·  " + e.message + L"\n";
        }
        progress(done = start + f.size, total);
    }
    return report;
}
}
