#include "preferences.hpp"

#include <windows.h>
#include <objbase.h>

#include <fstream>
#include <iostream>
#include <iterator>
#include <stdexcept>

namespace {
namespace fs = std::filesystem;
using kaelo::loadPreferences;
using kaelo::savePreferences;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

struct Temp {
    fs::path dir;
    Temp() {
        const auto base = fs::temp_directory_path();
        GUID guid{};
        wchar_t id[40]{};
        require(SUCCEEDED(CoCreateGuid(&guid)) && StringFromGUID2(guid, id, 40), "temporary name");
        dir = base / (std::wstring(L"preferences-test-") + id);
        require(fs::create_directory(dir), "create test directory");
    }
    ~Temp() {
        std::error_code ignored;
        fs::remove_all(dir, ignored);
    }
};

std::string contents(const fs::path& path) {
    std::ifstream stream(path, std::ios::binary);
    require(bool(stream), "open fixture");
    return {std::istreambuf_iterator<char>(stream), std::istreambuf_iterator<char>()};
}

void rejected(const fs::path& path) {
    const auto p = loadPreferences(path);
    require(!p.error.empty() && !p.startElevated, "failed load must fall back to standard");
}

void run() {
    Temp temp;
    const auto folder = temp.dir / L"共享配置";
    const auto file = folder / L"config.ini";
    auto p = loadPreferences(file);
    require(!p.startElevated && p.error.empty() && fs::is_regular_file(file), "first launch");
    const auto standard = contents(file);
    require(standard == "[startup]\r\nprivilege=standard\r\n", "only launch mode stored");
    require(savePreferences(true, file).empty(), "enable elevated");
    p = loadPreferences(file);
    require(p.startElevated && p.error.empty(), "load elevated");
    require(savePreferences(false, file).empty() && contents(file) == standard, "return to standard");

    for (const auto& broken : {std::string(), std::string("privilege=elevated\n"),
            std::string("[startup]\nprivilege=elevated\nextra=1\n"), std::string(500, 'A')}) {
        std::ofstream(file, std::ios::binary) << broken;
        rejected(file);
        require(contents(file) == broken, "invalid configuration must not be reset on startup");
    }
    require(savePreferences(false, file).empty(), "explicit repair");
    require(SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_READONLY), "mark read-only");
    const auto error = savePreferences(true, file);
    require(SetFileAttributesW(file.c_str(), FILE_ATTRIBUTE_NORMAL), "remove read-only marker");
    require(!error.empty() && contents(file) == standard, "read-only file intact");

    HANDLE held = CreateFileW(file.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                              OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    require(held != INVALID_HANDLE_VALUE, "hold file against rename");
    const auto busy = savePreferences(true, file);
    CloseHandle(held);
    require(!busy.empty() && contents(file) == standard, "failed replace leaves old file");
    require(std::distance(fs::directory_iterator(folder), fs::directory_iterator{}) == 1,
            "temporary file cleaned after failure");

    const auto alias = temp.dir / L"alias.ini";
    fs::create_hard_link(file, alias);
    rejected(alias);
    require(!savePreferences(true, alias).empty() && contents(file) == standard, "reject hard links");
    fs::remove(alias);
    rejected(folder);
    require(!savePreferences(true, folder).empty() && fs::is_directory(folder), "reject directory");
    rejected(folder / L"config.ini:alternate");
    rejected(folder / L"NUL.ini");

    // Symlink creation can be unavailable for an ordinary user.
    std::error_code ec;
    const auto link = temp.dir / L"redirect";
    fs::create_directory_symlink(folder, link, ec);
    if (!ec) {
        rejected(link / L"config.ini");
        require(!savePreferences(true, link / L"config.ini").empty(), "reject redirected directory");
        fs::remove(link);
    }
    fs::create_symlink(file, alias, ec);
    if (!ec) {
        rejected(alias);
        require(!savePreferences(true, alias).empty(), "reject linked file");
    }
    require(contents(file) == standard, "special entries cannot change target");
}
} // namespace

int main() {
    try { run(); }
    catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
    return 0;
}
