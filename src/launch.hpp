#pragma once
#include "preferences.hpp"
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <string_view>
#include <vector>

namespace kaelo {
// Only the process started by runas is marked as a retry. The marker never
// confers privileges. The application checks its actual token separately.
struct Launch {
    Preferences preferences;
    std::vector<std::wstring> arguments;
    std::wstring notice;
    bool retried=false;

    void parse(const wchar_t* command) {
        arguments.clear();
        int argc=0;
        auto argv=CommandLineToArgvW(command,&argc);
        if(!argv) return;
        retried=argc>1 && std::wstring_view(argv[1])==L"--kaelo-elevated";
        for(int i=retried?2:1;i<argc;++i) arguments.emplace_back(argv[i]);
        LocalFree(argv);
    }

    // Quote according to CommandLineToArgvW, including trailing backslashes
    // in paths and spaces in the name of an image dropped onto the executable.
    std::wstring parameters() const {
        std::wstring text=L"--kaelo-elevated";
        for(const auto& arg:arguments) {
            text+=L" \"";
            size_t slashes=0;
            for(wchar_t c:arg) {
                if(c==L'\\') { ++slashes;continue; }
                text.append(c==L'"'?slashes*2+1:slashes,L'\\');
                text+=c;
                slashes=0;
            }
            text.append(slashes*2,L'\\');
            text+=L'"';
        }
        return text;
    }

    template<class Request>
    bool relaunch(bool elevated, Request request) {
        if(elevated || !preferences.startElevated || !preferences.error.empty()) return false;
        const auto code=retried?DWORD(ERROR_ELEVATION_REQUIRED):request(parameters());
        if(code==ERROR_SUCCESS) return true;
        notice=code==ERROR_CANCELLED?L"已取消管理员授权，本次将以普通权限运行。":
                                      L"无法取得管理员权限，本次将以普通权限运行。";
        notice+=L"\n\n可在「程序配置」中更改默认启动方式。";
        return false;
    }
};
inline Launch launch;
} // namespace kaelo
