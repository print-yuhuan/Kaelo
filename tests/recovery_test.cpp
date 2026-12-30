#include "recovery.hpp"
#include "disk_layout.hpp"

#include <windows.h>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <numeric>
#include <utility>

using namespace kaelo;

namespace {
#define CHECK(test) do { if (!(test)) throw std::runtime_error("line " + std::to_string(__LINE__) + ": " #test); } while (0)

bool never() { return false; }
void quiet(u64, u64) {}

template<class Action>
void expectError(Action action) {
    try { action(); }
    catch (const ScanError& e) { CHECK(!e.message.empty()); return; }
    throw std::runtime_error("Expected ScanError");
}

void writeFile(const fs::path& path, const std::string& bytes) {
    std::ofstream out(path, std::ios::binary);
    out.write(bytes.data(), static_cast<std::streamsize>(bytes.size()));
    out.close();
    CHECK(out);
}

std::string readFile(const fs::path& path) {
    std::ifstream input(path, std::ios::binary);
    CHECK(input);
    return std::string(std::istreambuf_iterator<char>(input), {});
}

// Own a fresh directory for the synthetic test only. The command-line sample
// and the exported results of manual runs never participate in cleanup.
struct Scratch {
    fs::path root = fs::canonical(fs::temp_directory_path()) /
        (L"Kaelo-test-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()));
    fs::path output = root / L"恢复文件";
    Scratch() {
        CHECK(fs::create_directory(root));
        CHECK(fs::create_directory(output));
    }
    ~Scratch() {
        try {
            if (fs::canonical(root) != root || fs::canonical(output) != output) return;
            for (const auto& entry : fs::directory_iterator(output)) fs::remove(entry.path());
            fs::remove(output);
            for (const auto& entry : fs::directory_iterator(root)) fs::remove(entry.path());
            fs::remove(root);
        } catch (const fs::filesystem_error&) {}
    }
};

struct Faulty : Reader {
    Reader& source;
    explicit Faulty(Reader& r) : source(r) {}
    u64 size() const override { return source.size(); }
    bool read(u64 pos, void* dst, size_t size) override {
        return pos != 0 && source.read(pos, dst, size); // fail on the second extent
    }
};

void synthetic() {
    disk::independent({0,2},{1});
    expectError([] {disk::independent({2,3},{0,3});});
    expectError([] {disk::independent({2},{});});
    disk::requirePhysical(BusTypeUsb);
    disk::requirePhysical(BusTypeNvme);
    expectError([] {disk::requirePhysical(BusTypeFileBackedVirtual);});
    expectError([] {disk::requirePhysical(BusTypeSpaces);});
    expectError([] {disk::requirePhysical(BusTypeUnknown);});
    for (DWORD sector : {1,512,4096,65536}) {
        for (DWORD n : {1,1024,1048576}) {
            for (u64 at : {0ull,511ull,4095ull,65535ull,0x100000004ull}) {
                auto r=disk::window(at,n,sector);
                CHECK(r.start%sector==0 && r.size%sector==0 && r.start+r.skip==at);
                CHECK(r.skip<sector && r.size>=r.skip+n && r.size<r.skip+n+sector);
            }
        }
    }
    Scratch temp;
    const auto image = temp.root / L"合成镜像.img";
    const auto& dir = temp.output;
    const std::string data("CD...EF__A\0B", 12);
    const std::string expected("A\0BCDEF", 7);
    writeFile(image, data);
    const auto source = imageSource(image);
    CHECK(!source.volume && source.capacity == data.size());
    auto input = openSource(source);
    CHECK(input->size() == data.size());
    HANDLE writeAttempt = CreateFileW(image.c_str(), GENERIC_WRITE,
        FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
    const DWORD lockError = GetLastError();
    if (writeAttempt != INVALID_HANDLE_VALUE) CloseHandle(writeAttempt);
    CHECK(writeAttempt == INVALID_HANDLE_VALUE && lockError == ERROR_SHARING_VIOLATION);

    Byte byte = 0;
    CHECK(!input->read(data.size(), &byte, 1));
    CHECK(!input->read(std::numeric_limits<u64>::max(), &byte, 1));
    const File file{L"原件.bin", expected.size(), Origin::Ntfs, {{9, 3}, {0, 2}, {5, 4}}, {}};
    const std::vector<Byte> bytes(expected.begin(), expected.end());
    CHECK(prefix(*input, file, 0).empty());
    CHECK(prefix(*input, file, 4) == std::vector<Byte>(bytes.begin(), bytes.begin() + 4));
    CHECK(prefix(*input, file, 8192) == bytes);

    // Reject a bad second file before committing the first.
    File invalid = file;
    invalid.extents.back().offset = input->size() - 1;
    expectError([&]{ prefix(*input, invalid, 1); });
    expectError([&]{ recover(*input, {file, invalid}, {0, 1}, dir, never, quiet); });
    invalid.extents.pop_back();
    expectError([&]{ recover(*input, {invalid}, {0}, dir, never, quiet); });
    expectError([&]{ recover(*input, {file}, {1}, dir, never, quiet); });
    CHECK(fs::is_empty(dir));

    u64 done = 0;
    auto cancelled = recover(*input, {file}, {0}, dir, [&]{ return done > 0; },
        [&](u64 n, u64 total){ CHECK(total == expected.size()); done = n; });
    CHECK(done > 0 && done < expected.size() && cancelled.cancelled);
    CHECK(!cancelled.written && !cancelled.failed && !cancelled.bytes && fs::is_empty(dir));
    Faulty faulty(*input);
    auto failed = recover(faulty, {file}, {0}, dir, never, quiet);
    CHECK(failed.failed == 1 && !failed.written && !failed.bytes && !failed.cancelled);
    CHECK(!failed.details.empty() && fs::is_empty(dir));

    writeFile(dir / file.name, "keep");
    done = 0;
    auto report = recover(*input, {file, file}, {0, 1}, dir, never,
        [&](u64 n, u64 total){
            CHECK(total == expected.size() * 2 && done <= n && n <= total);
            done = n;
        });
    CHECK(report.written == 2 && !report.failed && !report.cancelled);
    CHECK(report.bytes == expected.size() * 2 && done == report.bytes);
    CHECK(readFile(dir / file.name) == "keep");
    CHECK(readFile(dir / L"原件 (1).bin") == expected);
    CHECK(readFile(dir / L"原件 (2).bin") == expected);

    const std::pair<const wchar_t*, const wchar_t*> names[] = {
        {L"..\\escape.txt", L".._escape.txt"}, {L"CON.txt", L"_CON.txt"},
        {L"Lpt3", L"_Lpt3"}, {L"photo:meta?.jpg. ", L"photo_meta_.jpg"},
        {L"a\u202egpj.txt", L"a_gpj.txt"}, {L"..", L"Kaelo"}
    };
    auto renamed = file;
    for (const auto& [original, safe] : names) {
        renamed.name = original;
        CHECK(recover(*input, {renamed}, {0}, dir, never, quiet).written == 1);
        CHECK(readFile(dir / safe) == expected);
    }
    CHECK(!fs::exists(temp.root / L"escape.txt"));
    renamed.name = image.filename().wstring();
    CHECK(recover(*input, {renamed}, {0}, temp.root, never, quiet).written == 1);
    CHECK(readFile(temp.root / L"合成镜像 (1).img") == expected);
    input.reset();
    CHECK(readFile(image) == data);
}

void sample(const fs::path& image, const fs::path& output) {
    auto input = openSource(imageSource(fs::absolute(image)));
    CHECK(fs::create_directory(output)); // refuse to reuse an existing output
    for (bool deep : {false, true}) {
        std::vector<File> files;
        scan(*input, deep, {never, quiet, [&](File f){ files.push_back(std::move(f)); }});
        std::cout << (deep ? "deep" : "quick") << " found " << files.size() << " files\n";
        CHECK(files.size() == (deep ? 3u : 4u));
        std::vector<size_t> indices(files.size());
        std::iota(indices.begin(), indices.end(), size_t{0});
        const auto dir = output / (deep ? L"deep" : L"quick");
        CHECK(fs::create_directory(dir));
        auto report = recover(*input, files, indices, dir, never, quiet);
        if (report.failed) throw ScanError{report.details};
        CHECK(report.written == files.size() && !report.cancelled);
        u64 bytes = 0;
        size_t count = 0;
        for (const auto& item : fs::directory_iterator(dir)) {
            CHECK(item.is_regular_file() && item.file_size() > 0);
            bytes += item.file_size();
            ++count;
        }
        CHECK(count == files.size() && bytes == report.bytes);
    }
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc == 3) sample(argv[1], fs::absolute(argv[2]));
        else if (argc == 1) synthetic();
        else throw std::runtime_error("Usage: recovery_test [sample.img new_output_directory]");
        return 0;
    } catch (const ScanError& error) {
        std::wcerr << error.message << L'\n';
    } catch (const std::exception& error) {
        std::cerr << error.what() << '\n';
    }
    return 1;
}
