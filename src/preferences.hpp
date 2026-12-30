#pragma once

#include <filesystem>
#include <string>

namespace kaelo {
struct Preferences {
    bool startElevated = false;
    std::wstring error;
};

std::filesystem::path preferencesPath();
Preferences loadPreferences(const std::filesystem::path& file = preferencesPath());
std::wstring savePreferences(bool startElevated, const std::filesystem::path& file = preferencesPath());
} // namespace kaelo
