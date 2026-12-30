#pragma once
#include <functional>
#include <optional>
#include <string>
#include <string_view>

namespace kaelo {
struct TrimResult {
    std::optional<bool> enabled; // The NTFS delete-notification policy, not a drive's TRIM capability.
    std::wstring error;
    bool cancelled = false;
};

TrimResult queryTrim();
// Call on a worker only after explicit confirmation of the system-wide change.
TrimResult changeTrim(bool enabled);

namespace trim_detail {
inline constexpr wchar_t queryArgs[] = L"behavior query DisableDeleteNotify";
constexpr const wchar_t* setArgs(bool enabled) {
    return enabled ? L"behavior set DisableDeleteNotify NTFS 0"
                   : L"behavior set DisableDeleteNotify NTFS 1";
}
std::optional<bool> parseOutput(std::string_view output);
TrimResult apply(bool enabled, const std::function<TrimResult()>& read,
                 const std::function<TrimResult(bool)>& write);
}
}
