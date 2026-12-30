#include "preview.hpp"

#include <windows.h>
#include <objbase.h>
#include <cstdio>
#include <iostream>

namespace {
using namespace kaelo;
using Bytes = std::vector<Byte>;

void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

Bytes makePdf() {
    std::string pdf = "%PDF-1.4\n";
    std::vector<size_t> offsets;
    auto object = [&](const std::string& value) {
        offsets.push_back(pdf.size());
        pdf += std::to_string(offsets.size()) + " 0 obj\n" + value + "\nendobj\n";
    };
    auto contents = [&](const std::string& commands) {
        object("<< /Length " + std::to_string(commands.size()) + " >>\nstream\n" + commands + "endstream");
    };
    object("<< /Type /Catalog /Pages 2 0 R >>");
    object("<< /Type /Pages /Kids [3 0 R 5 0 R] /Count 2 >>");
    object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 300 600] /Resources << >> /Contents 4 0 R >>");
    contents("1 0 0 rg\n75 150 150 300 re f\n");
    object("<< /Type /Page /Parent 2 0 R /MediaBox [0 0 10000 5000] /Resources << >> /Contents 6 0 R >>");
    contents("0 0 1 rg\n2500 1250 5000 2500 re f\n");
    const auto xref = pdf.size();
    const auto count = std::to_string(offsets.size() + 1);
    pdf += "xref\n0 " + count + "\n0000000000 65535 f \n";
    for (const auto offset : offsets) {
        char entry[32]{};
        std::snprintf(entry, sizeof(entry), "%010zu 00000 n \n", offset);
        pdf += entry;
    }
    pdf += "trailer\n<< /Size " + count + " /Root 1 0 R >>\nstartxref\n" + std::to_string(xref) + "\n%%EOF\n";
    return Bytes(pdf.begin(), pdf.end());
}

void run() {
    const auto pdf = makePdf();
    File file;
    file.name = L"测试.pdf";
    file.size = pdf.size();
    Preview out;
    for (unsigned page : {0u, 1u}) {
        previewPdf(file, pdf, page, out);
        require(out.kind == PreviewKind::Pdf && out.format == L"PDF" && out.pageCount == 2 &&
                out.page == page && out.message.empty() && out.text.empty(), "PDF page metadata");
        const auto w = out.width, h = out.height;
        require(w > 0 && h > 0 && w <= 2048 && h <= 2048 && out.rgba.size() == size_t(w * h * 4),
                "bounded RGBA image");
        require(page ? w == h * 2 && w >= 1500 : h == w * 2 && h >= 1500, "PDF aspect ratio and resolution");
        const auto* corner = out.rgba.data();
        require(corner[0] == 255 && corner[1] == 255 && corner[2] == 255 && corner[3] == 255,
                "opaque white paper");
        const auto* center = corner + 4 * (w * (h / 2) + w / 2);
        require(center[page ? 2 : 0] > 220 && center[page ? 0 : 2] < 30 && center[1] < 30 &&
                center[3] == 255, "red first page, blue second page");
    }
    auto fallback = [&](const Bytes& data, u64 size, unsigned page) {
        file.size = size;
        previewPdf(file, data, page, out);
        require(out.kind == PreviewKind::Binary && out.format == L"PDF" && !out.message.empty() &&
                out.text.empty() && out.rgba.empty() && !out.width && !out.height, "PDF fallback");
    };
    fallback(pdf, pdf.size(), 2);
    fallback(pdf, pdf.size() + 1, 0);
    fallback(pdf, previewInputLimit + 1, 0);
    const Bytes broken{'%', 'P', 'D', 'F', '-', '1', '.', '4', '\n', 'x'};
    fallback(broken, broken.size(), 0);
}
}

int main() {
    if (FAILED(CoInitializeEx(nullptr, COINIT_MULTITHREADED))) return 1;
    try {
        run();
        std::cout << "PDF preview OK\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << '\n';
        CoUninitialize();
        return 1;
    }
    CoUninitialize();
    return 0;
}
