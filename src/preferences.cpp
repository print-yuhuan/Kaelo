#include "preferences.hpp"

#include <windows.h>
#include <objbase.h>
#include <sddl.h>
#include <array>
#include <cstring>
#include <memory>
#include <string_view>
#include <vector>

namespace kaelo {
std::filesystem::path preferencesPath() {
    return LR"(C:\Users\Public\Documents\Kaelo\config.ini)";
}

namespace {
using Path = std::filesystem::path;
struct Failure { std::wstring message; };
[[noreturn]] void fail(const wchar_t* message, DWORD code = GetLastError()) {
    throw Failure{std::wstring(message) + L"（Windows 错误 " + std::to_wstring(code) + L"）。"};
}

struct Close { void operator()(HANDLE h) const { CloseHandle(h); } };
using Handle = std::unique_ptr<void, Close>;
constexpr DWORD probeFlags = FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT;

// New shared objects must remain accessible when a later instance runs
// with a different token. Keep the directory itself under its owner's
// control. Interactive users may create files and replace the settings.
struct Security {
    SECURITY_ATTRIBUTES attributes{sizeof(SECURITY_ATTRIBUTES), nullptr, FALSE};
    explicit Security(bool directory) {
        const auto acl = directory
            ? L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FA;;;OW)(A;;0x1200ab;;;IU)"
            : L"D:P(A;;FA;;;SY)(A;;FA;;;BA)(A;;FA;;;OW)(A;;0x13019f;;;IU)";
        if (!ConvertStringSecurityDescriptorToSecurityDescriptorW(acl, SDDL_REVISION_1,
                &attributes.lpSecurityDescriptor, nullptr))
            fail(L"无法设置共享配置的访问权限");
    }
    ~Security() { LocalFree(attributes.lpSecurityDescriptor); }
};

void checkName(const Path& name) {
    const auto& s = name.native();
    if (s.empty() || s.back() == L' ' || s.back() == L'.' ||
        s.find_first_of(L"<>:\"/\\|?*") != s.npos || s.find(L'\0') != s.npos)
        throw Failure{L"配置路径包含无效的文件名。"};
    auto stem = s.substr(0, s.find(L'.'));
    while (!stem.empty() && stem.back() == L' ') stem.pop_back();
    for (auto& c : stem) if (c >= L'a' && c <= L'z') c -= L'a' - L'A';
    if (stem == L"CON" || stem == L"NUL" || stem == L"AUX" || stem == L"PRN" ||
        stem == L"CONIN$" || stem == L"CONOUT$" ||
        (stem.size() == 4 && (stem.compare(0, 3, L"COM") == 0 || stem.compare(0, 3, L"LPT") == 0)
         && std::wstring_view(L"0123456789¹²³").find(stem[3]) != std::wstring_view::npos))
        throw Failure{L"不能使用设备名称保存配置。"};
}

// Inspect each component without following links, then deny rename/deletion
// for the rest of the operation. Never loosen an existing directory's ACL.
std::vector<Handle> pinDirectories(const Path& file) {
    const auto root = file.root_name().native();
    if (root.size() != 2 || root[1] != L':' || !file.has_root_directory() ||
        file.native().size() > 32760)
        throw Failure{L"请使用本地磁盘上的完整配置路径。"};
    checkName(file.filename());
    const auto folder = file.parent_path();
    std::vector<Handle> pins;
    auto path = file.root_path();
    for (const auto& name : folder.relative_path()) {
        checkName(name);
        path /= name;
        auto open = [&] {
            return CreateFileW(path.c_str(), FILE_TRAVERSE | FILE_READ_ATTRIBUTES,
                FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, probeFlags, nullptr);
        };
        auto raw = open();
        if (raw == INVALID_HANDLE_VALUE && GetLastError() == ERROR_FILE_NOT_FOUND) {
            Security security(true);
            // Only our own settings folder needs the shared permissions.
            if (!CreateDirectoryW(path.c_str(), path == folder ? &security.attributes : nullptr) &&
                GetLastError() != ERROR_ALREADY_EXISTS) fail(L"无法创建配置目录");
            raw = open();
        }
        if (raw == INVALID_HANDLE_VALUE) fail(L"无法访问配置目录");
        Handle dir(raw);
        BY_HANDLE_FILE_INFORMATION info{};
        if (!GetFileInformationByHandle(dir.get(), &info)) fail(L"无法核对配置目录");
        if (!(info.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ||
            (info.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT))
            throw Failure{L"配置目录不是普通目录，或路径中存在链接。"};
        pins.push_back(std::move(dir));
    }
    return pins;
}

// Return an empty handle only for an absent file. A denied or malformed
// entry must never be mistaken for first launch.
Handle existing(const Path& file, bool writing) {
    HANDLE raw = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                             OPEN_EXISTING, probeFlags, nullptr);
    if (raw == INVALID_HANDLE_VALUE) {
        if (GetLastError() == ERROR_FILE_NOT_FOUND) return {};
        fail(L"无法打开启动权限配置");
    }
    Handle h(raw);
    BY_HANDLE_FILE_INFORMATION info{};
    if (GetFileType(raw) != FILE_TYPE_DISK || !GetFileInformationByHandle(raw, &info) ||
        info.nNumberOfLinks != 1 || (info.dwFileAttributes &
            (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_DEVICE)))
        throw Failure{L"配置文件不是普通文件，或存在链接。"};
    if (writing && (info.dwFileAttributes & FILE_ATTRIBUTE_READONLY))
        throw Failure{L"配置文件为只读，无法保存启动权限。"};
    return h;
}

bool parse(HANDLE h) {
    constexpr auto invalid = L"启动权限配置无效。原文件已保留，可在设置中重新保存。";
    std::array<char, 128> data{};
    DWORD bytes = 0;
    if (!ReadFile(h, data.data(), DWORD(data.size()), &bytes, nullptr)) fail(L"无法读取启动权限配置");
    if (bytes == data.size()) throw Failure{invalid};
    std::string_view text(data.data(), bytes);
    if (text.substr(0, 3) == "\xef\xbb\xbf") text.remove_prefix(3);
    if (text.substr(0, 11) == "[startup]\r\n") text.remove_prefix(11);
    else if (text.substr(0, 10) == "[startup]\n") text.remove_prefix(10);
    else throw Failure{invalid};
    if (!text.empty() && text.back() == '\n') {
        text.remove_suffix(1);
        if (!text.empty() && text.back() == '\r') text.remove_suffix(1);
    }
    if (text == "privilege=standard") return false;
    if (text == "privilege=elevated") return true;
    throw Failure{invalid};
}

// Publish the fully flushed file by its open handle. A collision on first
// launch is harmless: the caller reads the winning file instead.
bool publish(const Path& file, bool elevated, bool replace) {
    GUID id{};
    wchar_t suffix[40]{};
    if (FAILED(CoCreateGuid(&id)) || !StringFromGUID2(id, suffix, 40))
        throw Failure{L"无法生成临时配置文件名。"};
    const auto temp = file.parent_path() / (std::wstring(suffix) + L".tmp");
    Security security(false);
    HANDLE raw = CreateFileW(temp.c_str(), GENERIC_WRITE | DELETE, 0, &security.attributes,
                             CREATE_NEW, FILE_FLAG_OPEN_REPARSE_POINT, nullptr);
    if (raw == INVALID_HANDLE_VALUE) fail(L"无法新建临时配置文件");
    Handle h(raw);
    struct Discard {
        HANDLE handle;
        ~Discard() {
            FILE_DISPOSITION_INFO remove{TRUE};
            if (handle) SetFileInformationByHandle(handle, FileDispositionInfo, &remove, sizeof remove);
        }
    } discard{raw};
    const std::string_view text = elevated ? "[startup]\r\nprivilege=elevated\r\n" :
                                             "[startup]\r\nprivilege=standard\r\n";
    DWORD written = 0;
    if (!WriteFile(raw, text.data(), DWORD(text.size()), &written, nullptr) || written != text.size() ||
        !FlushFileBuffers(raw)) fail(L"无法完整写入启动权限配置");
    const auto length = DWORD(file.native().size() * sizeof(wchar_t));
    std::vector<unsigned char> storage(sizeof(FILE_RENAME_INFO) + length);
    auto* info = reinterpret_cast<FILE_RENAME_INFO*>(storage.data());
    info->ReplaceIfExists = replace;
    info->FileNameLength = length;
    std::memcpy(info->FileName, file.c_str(), length);
    if (!SetFileInformationByHandle(raw, FileRenameInfo, info, DWORD(storage.size()))) {
        const DWORD code = GetLastError();
        if (!replace && (code == ERROR_FILE_EXISTS || code == ERROR_ALREADY_EXISTS)) return false;
        fail(L"无法替换启动权限配置，请检查写入权限或文件占用情况", code);
    }
    discard.handle = nullptr;
    return true;
}
} // namespace

Preferences loadPreferences(const std::filesystem::path& file) {
    try {
        auto pins = pinDirectories(file);
        auto h = existing(file, false);
        if (!h) {
            if (publish(file, false, false)) return {};
            h = existing(file, false);
            if (!h) throw Failure{L"启动权限配置已移除，请重试。"};
        }
        return {parse(h.get()), {}};
    } catch (const Failure& e) { return {false, e.message}; }
      catch (...) { return {false, L"无法读取启动权限配置。"}; }
}

std::wstring savePreferences(bool startElevated, const std::filesystem::path& file) {
    try {
        auto pins = pinDirectories(file);
        // Replace by name, never truncate or write through an existing entry.
        const bool replace = bool(existing(file, true));
        if (!publish(file, startElevated, replace)) return L"启动权限配置已变更，请重新保存。";
        return {};
    } catch (const Failure& e) { return e.message; }
      catch (...) { return L"无法保存启动权限配置。"; }
}
} // namespace kaelo
