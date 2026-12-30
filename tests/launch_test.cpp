#include "launch.hpp"
#include <iostream>
#include <stdexcept>

using kaelo::Launch;
void require(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}
int main() {
    try {
        Launch app;
        app.parse(L"\"C:\\Program Files\\Kaelo.exe\" \"C:\\测试 文件.img\"");
        require(app.arguments==std::vector<std::wstring>{L"C:\\测试 文件.img"},"spaced path");
        int attempts=0;
        auto success=[&](const std::wstring& args) {
            ++attempts;
            Launch retry;
            retry.parse((L"Kaelo.exe "+args).c_str());
            require(retry.retried && retry.arguments==app.arguments,"preserve command line");
            retry.preferences.startElevated=true;
            require(!retry.relaunch(false,[](const auto&)->DWORD{throw std::runtime_error("loop");}),"retry");
            return DWORD(ERROR_SUCCESS);
        };
        require(!app.relaunch(false,success) && attempts==0,"normal startup");
        app.preferences.startElevated=true;
        require(!app.relaunch(true,success) && attempts==0,"already elevated");
        require(app.relaunch(false,success) && attempts==1,"image launch");
        app.arguments={L"--deep",L"D:"};
        require(app.relaunch(false,success),"deep scan");
        app.arguments={L"--quick",L"C:"};
        require(app.relaunch(false,success),"quick scan");
        app.arguments.clear();
        require(app.relaunch(false,success),"plain launch");
        app.arguments={L"",L"quote\"here",L"end\\",L"two\\\\\""};
        require(app.relaunch(false,success),"argument escaping");
        require(!app.relaunch(false,[](auto&){return ERROR_CANCELLED;}) &&
                app.notice.find(L"已取消")!=std::wstring::npos,"UAC cancellation falls back");
        require(!app.relaunch(false,[](auto&){return ERROR_ACCESS_DENIED;}) &&
                app.notice.find(L"无法")!=std::wstring::npos,"failure falls back");
        app.preferences.error=L"bad file";
        require(!app.relaunch(false,success) && attempts==5,"fail closed");
        std::cout<<"Startup policy OK\n";
    } catch(const std::exception& e) { std::cerr<<e.what()<<'\n';return 1; }
}
