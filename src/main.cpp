#include "launch.hpp"
#include "recovery.hpp"
#include <objbase.h>

int eui_app_run();

namespace {
DWORD requestElevation(const std::wstring& args) {
    wchar_t exe[32768]{};
    const DWORD n=GetModuleFileNameW(nullptr,exe,32768);
    if(!n || n>=32768) return ERROR_BAD_PATHNAME;
    SHELLEXECUTEINFOW info{sizeof info};
    info.fMask=SEE_MASK_FLAG_NO_UI|SEE_MASK_NOASYNC;
    info.lpVerb=L"runas";
    info.lpFile=exe;
    info.lpParameters=args.c_str();
    info.nShow=SW_SHOWNORMAL;
    const HRESULT init=CoInitializeEx(nullptr,COINIT_APARTMENTTHREADED);
    const bool started=ShellExecuteExW(&info)!=FALSE;
    const DWORD error=GetLastError();
    if(SUCCEEDED(init)) CoUninitialize();
    return started?ERROR_SUCCESS:error?error:ERROR_GEN_FAILURE;
}
}

int main() {
    using namespace kaelo;
    launch.parse(GetCommandLineW());
    if(launch.arguments.size()==1 && !launch.arguments.front().empty()) {
        // Resolve a relative image path before Windows changes the working
        // directory for an elevated process or the EUI application runner.
        std::error_code ec;
        const auto file=fs::absolute(launch.arguments.front(),ec);
        if(!ec) launch.arguments.front()=file.wstring();
    }
    launch.preferences=loadPreferences();
    // Ask before EUI creates a window so there is only one visible instance.
    if(launch.relaunch(administrator(),requestElevation)) return 0;
    return eui_app_run();
}
