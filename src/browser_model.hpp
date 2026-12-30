#pragma once

#include "recovery.hpp"
#include <windows.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <cwchar>
#include <mutex>
#include <optional>
#include <string_view>
#include <thread>
#include <utility>

namespace desktop {
namespace fs = kaelo::fs;

struct BrowseEntry {
    fs::path path;
    bool directory = false;
    std::uint64_t size = 0;
    bool image = false;
};
struct BrowseListing {
    fs::path dir, selected;
    std::vector<BrowseEntry> entries;
    std::wstring error;
};
struct BrowsePlace {
    fs::path path;
    std::string name, icon;
};

inline std::vector<BrowsePlace> browsePlaces() {
    std::vector<BrowsePlace> places;
    // Do not probe the media or verify redirected profile folders on the UI thread.
    auto add = [&](REFKNOWNFOLDERID id, const char* name, const char* icon) {
        PWSTR raw = nullptr;
        const auto hr = SHGetKnownFolderPath(id, KF_FLAG_DONT_VERIFY, nullptr, &raw);
        std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> owner(raw, CoTaskMemFree);
        if (SUCCEEDED(hr) && raw && *raw) places.push_back({raw, name, icon});
    };
    add(FOLDERID_Desktop, "桌面", "desktop");
    add(FOLDERID_Downloads, "下载", "save");
    add(FOLDERID_Documents, "文档", "file");
    const DWORD mask = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (!(mask & (1u << i))) continue;
        std::wstring root = L"A:\\";
        root[0] += wchar_t(i);
        places.push_back({root, std::string(1, char('A' + i)) + " 盘", "drive"});
    }
    return places;
}

namespace browser_detail {
using View = std::wstring_view;
using kaelo::ScanError;

inline bool equal(View a, View b) {
    return a.size() == b.size() &&
        CompareStringOrdinal(a.data(), int(a.size()), b.data(), int(b.size()), TRUE) == CSTR_EQUAL;
}
inline bool isImage(View name) {
    auto dot = name.rfind(L'.');
    if (dot == View::npos) return false;
    const auto ext = name.substr(dot + 1);
    for (auto type : {L"img", L"ima", L"raw", L"dd", L"bin", L"001"})
        if (equal(ext, type)) return true;
    return false;
}

// Win32 also interprets reserved DOS device names with an extension or
// padding, e.g. "NUL.img" or "COM1 .bin". Never pass these to file APIs.
inline bool ordinary(View name) {
    if (name.empty() || name.back() == L'.' || name.back() == L' ' ||
        name.find_first_of(L"<>:\"/\\|?*") != View::npos) return false;
    for (auto ch : name) if (ch < 32) return false;
    auto stem = name.substr(0, name.find(L'.'));
    while (!stem.empty() && stem.back() == L' ') stem.remove_suffix(1);
    for (auto reserved : {L"CON", L"NUL", L"AUX", L"PRN", L"CONIN$", L"CONOUT$", L"CLOCK$"})
        if (equal(stem, reserved)) return false;
    return !(stem.size() == 4 && std::wcschr(L"0123456789¹²³", stem[3]) &&
             (equal(stem.substr(0, 3), L"COM") || equal(stem.substr(0, 3), L"LPT")));
}

inline fs::path normalize(const fs::path& input) {
    std::wstring text = input.native();
    std::replace(text.begin(), text.end(), L'/', L'\\');
    View s(text);
    while (!s.empty() && s.front() == L' ') s.remove_prefix(1);
    while (!s.empty() && s.back() == L' ') s.remove_suffix(1);
    if (s.size() >= 2 && s.front() == L'"' && s.back() == L'"') s = s.substr(1, s.size() - 2);
    const ScanError invalid{L"请输入完整的盘符路径或共享路径，不支持设备名和特殊路径。"};
    fs::path root;
    if (s.size() >= 3 && s.substr(1, 2) == L":\\" &&
        ((s[0] >= L'A' && s[0] <= L'Z') || (s[0] >= L'a' && s[0] <= L'z'))) {
        root = s.substr(0, 3);
        s.remove_prefix(3);
    } else if (s.substr(0, 2) == L"\\\\") {
        const auto sep = s.find(L'\\', 2);
        if (sep == View::npos || !ordinary(s.substr(2, sep - 2))) throw invalid;
        auto end = s.find(L'\\', sep + 1);
        if (end == View::npos) end = s.size();
        const auto share = s.substr(sep + 1, end - sep - 1);
        if (!ordinary(share) || equal(share, L"PIPE") || equal(share, L"MAILSLOT") ||
            equal(share, L"IPC$")) throw invalid;
        root = s.substr(0, end);
        s.remove_prefix(end);
    } else throw invalid;

    fs::path path = root;
    while (!s.empty()) {
        auto n = s.find(L'\\');
        const auto part = s.substr(0, n);
        s.remove_prefix(n == View::npos ? s.size() : n + 1);
        if (part.empty() || part == L".") continue;
        if (part == L"..") {
            if (path != root) path = path.parent_path();
            continue;
        }
        if (!ordinary(part)) throw invalid;
        path /= part;
    }
    return path;
}

[[noreturn]] inline void fail(DWORD code) {
    switch (code) {
    case ERROR_ACCESS_DENIED:
    case ERROR_LOGON_FAILURE: throw ScanError{L"没有访问权限，请检查文件夹权限或共享连接。"};
    case ERROR_FILE_NOT_FOUND:
    case ERROR_PATH_NOT_FOUND:
    case ERROR_INVALID_DRIVE: throw ScanError{L"找不到该路径，请检查名称或刷新目录。"};
    case ERROR_BAD_NETPATH:
    case ERROR_BAD_NET_NAME:
    case ERROR_NETWORK_UNREACHABLE: throw ScanError{L"无法连接共享文件夹，请检查网络和共享路径。"};
    case ERROR_NOT_READY:
    case ERROR_DEVICE_NOT_CONNECTED: throw ScanError{L"磁盘尚未就绪，请检查设备连接。"};
    case ERROR_FILENAME_EXCED_RANGE: throw ScanError{L"路径太长，请选择层级较浅的目录。"};
    default: throw ScanError{L"无法读取该位置，请检查路径后重试（错误 " + std::to_wstring(code) + L"）。"};
    }
}

struct Search {
    HANDLE handle;
    ~Search() { if (handle != INVALID_HANDLE_VALUE) FindClose(handle); }
};
struct Interrupted {};

template<class Check>
BrowseListing readDirectory(const fs::path& input, bool folderOnly, Check check) {
    BrowseListing out;
    out.dir = normalize(input);
    std::wstring target;
    // GetFileAttributesW does not accept a bare UNC share. Search it directly.
    const bool share = out.dir.native().compare(0, 2, L"\\\\") == 0 &&
                       out.dir.parent_path() == out.dir.root_path();
    if (!share) {
        check();
        const DWORD attr = GetFileAttributesW(out.dir.c_str());
        if (attr == INVALID_FILE_ATTRIBUTES) fail(GetLastError());
        if (attr & FILE_ATTRIBUTE_DEVICE) throw ScanError{L"无法浏览设备路径。"};
        if (!(attr & FILE_ATTRIBUTE_DIRECTORY)) {
            if (folderOnly) throw ScanError{L"该路径指向文件，请选择一个文件夹。"};
            target = out.dir.filename().native();
            out.dir = out.dir.parent_path();
        }
    }

    const auto pattern = out.dir / L"*";
    WIN32_FIND_DATAW data{};
    check();
    Search search{FindFirstFileW(pattern.c_str(), &data)};
    if (search.handle == INVALID_HANDLE_VALUE) {
        const DWORD code = GetLastError();
        if (code == ERROR_FILE_NOT_FOUND && target.empty()) return out;
        fail(code);
    }
    for (;;) {
        check();
        const View leaf(data.cFileName);
        const bool folder = (data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
        if ((folder || !folderOnly) && !(data.dwFileAttributes & FILE_ATTRIBUTE_DEVICE) && ordinary(leaf)) {
            const auto size = (kaelo::u64(data.nFileSizeHigh) << 32) | data.nFileSizeLow;
            out.entries.push_back({out.dir / data.cFileName, folder, folder ? 0 : size, !folder && isImage(leaf)});
            if (!folder && !target.empty() && (leaf == target || (out.selected.empty() &&
                    (equal(target, leaf) || equal(target, data.cAlternateFileName)))))
                out.selected = out.entries.back().path;
        }
        if (!FindNextFileW(search.handle, &data)) {
            const DWORD code = GetLastError();
            if (code != ERROR_NO_MORE_FILES) fail(code);
            break;
        }
    }
    if (!target.empty() && out.selected.empty()) fail(ERROR_FILE_NOT_FOUND);
    const size_t prefix = pattern.native().size() - 1;
    std::sort(out.entries.begin(), out.entries.end(), [&](const BrowseEntry& a, const BrowseEntry& b) {
        check();
        if (a.directory != b.directory) return a.directory;
        const auto left = a.path.c_str() + prefix, right = b.path.c_str() + prefix;
        const int order = CompareStringEx(LOCALE_NAME_USER_DEFAULT, SORT_DIGITSASNUMBERS | NORM_IGNORECASE,
                                          left, -1, right, -1, nullptr, nullptr, 0);
        return order == CSTR_LESS_THAN || ((order == CSTR_EQUAL || !order) && std::wcscmp(left, right) < 0);
    });
    return out;
}
} // namespace browser_detail

// A single worker owns all directory handles. New requests replace queued work,
// invalidate any unpublished result, and interrupt a pending synchronous read.
class BrowserModel {
    struct Request {
        fs::path path;
        bool folderOnly;
        std::uint64_t id;
        void (*onComplete)();
    };
    std::atomic<std::uint64_t> generation{0};
    std::mutex mutex;
    std::condition_variable wake;
    std::optional<Request> pending;
    std::optional<BrowseListing> ready;
    std::thread worker;
    bool closing = false;

    void run() {
        SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, nullptr);
        for (;;) {
            Request job;
            {
                std::unique_lock<std::mutex> lock(mutex);
                wake.wait(lock, [&]{ return closing || pending; });
                if (closing) return;
                job = std::move(*pending);
                pending.reset();
            }
            BrowseListing result;
            try {
                result = browser_detail::readDirectory(job.path, job.folderOnly, [&] {
                    if (generation.load(std::memory_order_relaxed) != job.id) throw browser_detail::Interrupted{};
                });
            } catch (const browser_detail::Interrupted&) { continue; }
              catch (const kaelo::ScanError& e) { result.error = e.message; }
              catch (...) { result.error = L"读取目录失败，请检查路径或选择其他文件夹。"; }
            {
                std::lock_guard<std::mutex> lock(mutex);
                if (job.id != generation) continue;
                ready = std::move(result);
            }
            if (job.onComplete) job.onComplete();
        }
    }
    void invalidate() {
        ++generation;
        pending.reset();
        ready.reset();
        if (worker.joinable()) CancelSynchronousIo(worker.native_handle());
    }
public:
    void request(const fs::path& path, bool folderOnly, void (*onComplete)() = nullptr) {
        std::lock_guard<std::mutex> lock(mutex);
        if (closing) return;
        invalidate();
        if (!worker.joinable()) worker = std::thread(&BrowserModel::run, this);
        pending = Request{path, folderOnly, generation.load(), onComplete};
        wake.notify_one();
    }
    bool poll(BrowseListing& listing) {
        std::lock_guard<std::mutex> lock(mutex);
        // A superseded read can start just after the first cancellation.
        // While the replacement is still queued, it cannot be the active I/O.
        if (pending) CancelSynchronousIo(worker.native_handle());
        if (!ready) return false;
        listing = std::move(*ready);
        ready.reset();
        return true;
    }
    void cancel() {
        std::lock_guard<std::mutex> lock(mutex);
        invalidate();
    }
    void shutdown() {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (closing) return;
            closing = true;
            invalidate();
            wake.notify_one();
        }
        if (worker.joinable()) {
            // Cover the race between a cancellation check and entry into a
            // blocking redirector call. Never detach a thread using this model.
            while (WaitForSingleObject(worker.native_handle(), 25) == WAIT_TIMEOUT)
                CancelSynchronousIo(worker.native_handle());
            worker.join();
        }
    }
    ~BrowserModel() { shutdown(); }
};
} // namespace desktop
