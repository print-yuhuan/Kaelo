#include "trim.hpp"
#include <cstdio>
#include <cstdlib>

namespace {
using kaelo::TrimResult;
namespace detail = kaelo::trim_detail;
#define CHECK(x) do { if (!(x)) { std::fprintf(stderr,"line %d: %s\n",__LINE__,#x); std::exit(1); } } while (0)

void parsing() {
    using detail::parseOutput;
    CHECK(parseOutput("NTFS DisableDeleteNotify = 0  (Disabled)\r\nReFS DisableDeleteNotify = 1 (Enabled)\r\n") == true);
    CHECK(parseOutput("ReFS DisableDeleteNotify = 0\r\n NTFS\tDisableDeleteNotify = 1 (已启用)\r\n") == false);
    CHECK(parseOutput("\xef\xbb\xbfntfs : DisableDeleteNotify=0（已禁用）") == true);
    CHECK(parseOutput("NTFS 禁用删除通知＝1") == false);
    const std::wstring utf16 = L"\ufeffNTFS DisableDeleteNotify = 0 (無効)\r\n";
    CHECK(parseOutput({reinterpret_cast<const char*>(utf16.data()),utf16.size()*sizeof(wchar_t)}) == true);
    for (const auto* output : {"", "ReFS DisableDeleteNotify = 0", "XNTFS DisableDeleteNotify = 1",
            "NTFS5 DisableDeleteNotify = 0", "NTFS OtherSetting = 1", "NTFS DisableDeleteNotify = 2",
            "NTFS DisableDeleteNotify is not currently set", "NTFS DisableDeleteNotify = 10",
            "NTFS DisableDeleteNotify = 1 ReFS DisableDeleteNotify = 0",
            "NTFS DisableDeleteNotify = 0\nNTFS DisableDeleteNotify = 1",
            "NTFS DisableDeleteNotify = ?\nReFS DisableDeleteNotify = 0"})
        CHECK(!parseOutput(output).has_value());
}

void simulatedChanges() {
    CHECK(std::wstring_view(detail::queryArgs) == L"behavior query DisableDeleteNotify");
    CHECK(std::wstring_view(detail::setArgs(true)) == L"behavior set DisableDeleteNotify NTFS 0");
    CHECK(std::wstring_view(detail::setArgs(false)) == L"behavior set DisableDeleteNotify NTFS 1");
    for (bool desired : {true,false}) {
        int reads = 0, writes = 0;
        TrimResult current{!desired,{}}, next{desired,{}}, execution;
        auto simulate = [&] {
            reads = writes = 0;
            return detail::apply(desired,
                [&]{ return ++reads == 1 ? current : next; },
                [&](bool target){ CHECK(target == desired && reads == 1); ++writes; return execution; });
        };
        auto result = simulate();
        CHECK(reads == 2 && writes == 1 && result.enabled == desired && result.error.empty() && !result.cancelled);
        next.enabled = !desired;
        result = simulate();
        CHECK(reads == 2 && writes == 1 && result.enabled == !desired && !result.error.empty());
        execution.error = L"模拟命令失败";
        result = simulate();
        CHECK(reads == 2 && writes == 1 && result.error == execution.error && result.enabled == !desired);
        execution = {};
        next = {std::nullopt,L"模拟查询失败"};
        result = simulate();
        CHECK(reads == 2 && writes == 1 && !result.enabled && !result.error.empty());
        execution.cancelled = true;
        result = simulate();
        CHECK(reads == 1 && writes == 1 && result.cancelled && result.enabled == !desired);
        current.enabled = desired;
        result = simulate();
        CHECK(reads == 1 && !writes && result.enabled == desired && !result.cancelled);
        current = next;
        result = simulate();
        CHECK(reads == 1 && !writes && !result.enabled && !result.error.empty());
    }
}
}

int main() {
    parsing();
    simulatedChanges();
    // The only real OS operation in these tests is an unprivileged read.
    const auto result = kaelo::queryTrim();
    CHECK(!result.cancelled && result.enabled.has_value() == result.error.empty());
    if (result.enabled)
        std::printf("NTFS delete notifications: %s\n",*result.enabled ? "enabled" : "disabled");
    else
        std::puts("NTFS delete notification query unavailable. State remains unknown.");
    return 0;
}
