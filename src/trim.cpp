#include "trim.hpp"
#include "recovery.hpp"

#include <windows.h>
#include <objbase.h>
#include <shellapi.h>
#include <cstring>
#include <vector>

namespace kaelo {
namespace {
using std::wstring;
using std::wstring_view;
constexpr DWORD outputLimit = 16 * 1024;

wstring decode(std::string_view bytes) {
    if (bytes.empty() || bytes.size() > outputLimit) return {};
    if (bytes.substr(0,2) == "\xff\xfe" || (bytes.size() >= 2 && bytes[1] == 0)) {
        if (bytes.size() % sizeof(wchar_t)) return {};
        wstring text(bytes.size()/sizeof(wchar_t), 0);
        std::memcpy(text.data(), bytes.data(), bytes.size());
        return text;
    }
    wstring text(bytes.size(), 0);
    int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, bytes.data(), int(bytes.size()),
                                text.data(), int(text.size()));
    if (!n) n = MultiByteToWideChar(CP_OEMCP, 0, bytes.data(), int(bytes.size()), text.data(), int(text.size()));
    text.resize(n);
    return text;
}

wstring_view strip(wstring_view value) {
    constexpr wchar_t spaces[] = L" \r\t\u00a0\u3000";
    auto first = value.find_first_not_of(spaces);
    if (first == value.npos) return {};
    return value.substr(first, value.find_last_not_of(spaces)-first+1);
}

bool equal(wstring_view a, wstring_view b) {
    return a.size() == b.size() &&
           CompareStringOrdinal(a.data(), int(a.size()), b.data(), int(b.size()), TRUE) == CSTR_EQUAL;
}

struct Handle {
    HANDLE h = nullptr;
    explicit Handle(HANDLE value = nullptr) : h(value) {}
    Handle(const Handle&) = delete;
    Handle& operator=(const Handle&) = delete;
    ~Handle() { if (h && h != INVALID_HANDLE_VALUE) CloseHandle(h); }
};

wstring systemDirectory() {
    wchar_t path[MAX_PATH+1]{};
    const auto n = GetSystemDirectoryW(path, MAX_PATH+1);
    return n && n <= MAX_PATH ? wstring(path,n) : wstring{};
}

TrimResult failed(wstring message, DWORD code = 0) {
    if (code) message += L"（代码 " + std::to_wstring(code) + L"）";
    return {std::nullopt,std::move(message)};
}

TrimResult waitForExit(HANDLE process, bool writing) {
    if (!process) return failed(L"无法获取系统工具的进程句柄。");
    const auto status = WaitForSingleObject(process, writing ? 30000 : 10000);
    if (status == WAIT_TIMEOUT) return failed(L"系统工具响应超时，请稍后刷新状态。");
    DWORD code = 0;
    if (status != WAIT_OBJECT_0 || !GetExitCodeProcess(process,&code))
        return failed(L"无法确认系统工具的运行结果。", GetLastError());
    if (code) return failed(writing ? L"系统未能完成 NTFS TRIM 设置。"
                                    : L"无法查询 NTFS TRIM，请检查管理员权限。", code);
    return {};
}

TrimResult runSet(bool enabled) {
    const auto dir = systemDirectory();
    if (dir.empty()) return failed(L"无法定位 Windows 系统目录。");
    const auto tool = dir + L"\\fsutil.exe";
    struct Apartment {
        HRESULT hr = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
        ~Apartment() { if (SUCCEEDED(hr)) CoUninitialize(); }
    } com;
    if (FAILED(com.hr) && com.hr != RPC_E_CHANGED_MODE) return failed(L"无法初始化系统授权组件。");

    SHELLEXECUTEINFOW info{};
    info.cbSize = sizeof(info);
    info.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC | SEE_MASK_FLAG_NO_UI;
    info.lpVerb = administrator() ? L"open" : L"runas";
    info.lpFile = tool.c_str();
    info.lpParameters = trim_detail::setArgs(enabled);
    info.lpDirectory = dir.c_str();
    info.nShow = SW_HIDE;
    if (!ShellExecuteExW(&info)) {
        const auto code = GetLastError();
        if (code == ERROR_CANCELLED) return {std::nullopt,{},true};
        return failed(L"无法启动 NTFS TRIM 设置。",code);
    }
    Handle process(info.hProcess);
    return waitForExit(process.h,true);
}
} // namespace

std::optional<bool> trim_detail::parseOutput(std::string_view output) {
    const auto text = decode(output);
    if (text.find(L'\0') != text.npos) return {};
    wstring_view lines(text);
    if (!lines.empty() && lines.front() == L'\ufeff') lines.remove_prefix(1);
    std::optional<bool> result;
    while (!lines.empty()) {
        auto end = lines.find(L'\n');
        auto line = strip(lines.substr(0,end));
        lines.remove_prefix(end == lines.npos ? lines.size() : end+1);
        if (!equal(line.substr(0,4),L"NTFS")) continue;
        if (line.size() <= 4 || line.find_first_of(L" \t:\uff1a\u3000\u00a0",4) != 4) continue;
        if (result.has_value()) return {}; // Ambiguous output, even if the two rows agree.
        line = strip(line.substr(4));
        if (!line.empty() && (line.front() == L':' || line.front() == L'：')) line = strip(line.substr(1));
        const auto delimiter = line.find_first_of(L"=＝");
        if (delimiter == line.npos) return {};
        const auto label = strip(line.substr(0,delimiter));
        if (!equal(label,L"DisableDeleteNotify") && label != L"禁用删除通知" && label != L"停用刪除通知")
            return {};
        const auto value = strip(line.substr(delimiter+1));
        if (value.empty() || (value[0] != L'0' && value[0] != L'1')) return {};
        const auto tail = strip(value.substr(1));
        if (!tail.empty() && !((tail.front() == L'(' && tail.back() == L')') ||
                               (tail.front() == L'（' && tail.back() == L'）'))) return {};
        // The localized suffix describes DisableDeleteNotify, not TRIM itself.
        result = value[0] == L'0';
    }
    return result;
}

TrimResult queryTrim() {
    const auto dir = systemDirectory();
    if (dir.empty()) return failed(L"无法定位 Windows 系统目录。");
    const auto tool = dir + L"\\fsutil.exe";
    auto command = L"\"" + tool + L"\" " + trim_detail::queryArgs;
    SECURITY_ATTRIBUTES sa{sizeof(sa),nullptr,TRUE};
    Handle reader, writer;
    if (!CreatePipe(&reader.h,&writer.h,&sa,outputLimit))
        return failed(L"无法创建查询管道。",GetLastError());
    Handle sink(CreateFileW(L"\\\\.\\NUL",GENERIC_READ|GENERIC_WRITE,FILE_SHARE_READ|FILE_SHARE_WRITE,
                            &sa,OPEN_EXISTING,0,nullptr));
    if (sink.h == INVALID_HANDLE_VALUE) return failed(L"无法初始化系统查询。",GetLastError());

    // Restrict inheritance to redirected output and NUL, never any source device.
    SIZE_T bytes = 0;
    InitializeProcThreadAttributeList(nullptr,1,0,&bytes);
    std::vector<BYTE> storage(bytes);
    auto list = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    if (!bytes || !InitializeProcThreadAttributeList(list,1,0,&bytes))
        return failed(L"无法初始化查询进程。",GetLastError());
    struct ListGuard {
        LPPROC_THREAD_ATTRIBUTE_LIST list;
        ~ListGuard() { DeleteProcThreadAttributeList(list); }
    } guard{list};
    HANDLE handles[] = {writer.h,sink.h};
    if (!UpdateProcThreadAttribute(list,0,PROC_THREAD_ATTRIBUTE_HANDLE_LIST,handles,sizeof(handles),nullptr,nullptr))
        return failed(L"无法限定查询进程的句柄。",GetLastError());
    STARTUPINFOEXW si{};
    si.StartupInfo.cb = sizeof(si);
    si.StartupInfo.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
    si.StartupInfo.wShowWindow = SW_HIDE;
    si.StartupInfo.hStdOutput = writer.h;
    si.StartupInfo.hStdInput = si.StartupInfo.hStdError = sink.h;
    si.lpAttributeList = list;
    PROCESS_INFORMATION pi{};
    if (!CreateProcessW(tool.c_str(),command.data(),nullptr,nullptr,TRUE,
                        CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT,nullptr,dir.c_str(),&si.StartupInfo,&pi))
        return failed(L"无法启动系统查询。",GetLastError());
    Handle process(pi.hProcess), thread(pi.hThread);
    auto status = waitForExit(process.h,false);
    if (!status.error.empty()) return status;

    // fsutil emits only a few lines. Read exactly the buffered bytes after exit;
    // the parent's writer remains open so a missing result cannot block on EOF.
    DWORD length = 0, read = 0;
    if (!PeekNamedPipe(reader.h,nullptr,0,nullptr,&length,nullptr) || !length || length > outputLimit)
        return failed(L"系统没有返回可识别的 NTFS TRIM 状态。");
    std::string output(length,0);
    if (!ReadFile(reader.h,output.data(),length,&read,nullptr) || length != read)
        return failed(L"未能读完系统查询结果。");
    const auto value = trim_detail::parseOutput(output);
    if (!value) return failed(L"无法识别 NTFS 删除通知状态。");
    return {value,{}};
}

TrimResult trim_detail::apply(bool enabled, const std::function<TrimResult()>& read,
                              const std::function<TrimResult(bool)>& write) {
    const auto before = read();
    if (!before.error.empty() || before.cancelled) return before;
    if (!before.enabled) return failed(L"未确认当前 NTFS TRIM 状态，已停止操作。");
    if (*before.enabled == enabled) return before;
    const auto command = write(enabled);
    if (command.cancelled) return {before.enabled,{},true};
    auto after = read();
    if (!command.error.empty()) return {after.enabled,command.error};
    if (!after.enabled || !after.error.empty())
        return failed(L"已执行设置，但未能核实 NTFS TRIM 状态。"+after.error);
    if (*after.enabled != enabled) after.error = L"系统返回的 NTFS TRIM 状态与目标不一致。";
    return after;
}

TrimResult changeTrim(bool enabled) {
    return trim_detail::apply(enabled,queryTrim,runSet);
}
}
