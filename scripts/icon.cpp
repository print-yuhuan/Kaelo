#define _CRT_SECURE_NO_WARNINGS
#define NANOSVG_IMPLEMENTATION
#define NANOSVGRAST_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#define STBI_WRITE_NO_STDIO
#include "nanosvg.h"
#include "nanosvgrast.h"
#include "glfw/deps/stb_image_write.h"
#include "../third_party/EUI-NEO/core/render/svg_downsample.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <memory>
#include <stdexcept>
#include <string>

namespace {
using Bytes = std::vector<unsigned char>;
constexpr std::array sizes{16, 20, 24, 28, 32, 36, 40, 48, 56, 64, 72, 80, 96, 128, 256};

void appendPng(void* context, void* data, int size) {
    auto& out = *static_cast<Bytes*>(context);
    const auto* p = static_cast<const unsigned char*>(data);
    out.insert(out.end(), p, p + size);
}

Bytes buildIcon(std::string& svg) {
    std::unique_ptr<NSVGimage, decltype(&nsvgDelete)> image(nsvgParse(svg.data(), "px", 96), nsvgDelete);
    if (!image || !image->shapes || !std::isfinite(image->width) || image->width <= 0 ||
        image->width != image->height) throw std::runtime_error("Expected a square SVG with visible shapes");
    std::unique_ptr<NSVGrasterizer, decltype(&nsvgDeleteRasterizer)> raster(
        nsvgCreateRasterizer(), nsvgDeleteRasterizer);
    if (!raster) throw std::runtime_error("Could not initialize NanoSVG");

    // Leave room for ICONDIR and all ICONDIRENTRY records, then append PNGs.
    Bytes ico(6 + sizes.size() * 16);
    const auto put = [&](size_t offset, size_t value, unsigned count) {
        for (unsigned i = 0; i < count; ++i)
            ico[offset + i] = static_cast<unsigned char>(value >> (8 * i));
    };
    put(2, 1, 2);
    put(4, sizes.size(), 2);
    for (size_t i = 0; i < sizes.size(); ++i) {
        const int edge = sizes[i];
        const int samples = edge <= 64 ? 8 : 4;
        const int side = edge * samples;
        Bytes rgba(side * side * 4);
        nsvgRasterize(raster.get(), image.get(), 0, 0, side / image->width,
                      rgba.data(), side, side, side * 4);
        auto pixels = core::render::image::downsampleSvg(rgba, edge, samples);
        const auto begin = ico.size();
        if (pixels.empty() || !stbi_write_png_to_func(appendPng, &ico, edge, edge, 4, pixels.data(), edge * 4))
            throw std::runtime_error("Could not encode PNG");
        const auto entry = 6 + i * 16;
        put(entry, edge, 1); // 256 is encoded as 0 in an ICO directory
        put(entry + 1, edge, 1);
        put(entry + 4, 1, 2);
        put(entry + 6, 32, 2);
        put(entry + 8, ico.size() - begin, 4);
        put(entry + 12, begin, 4);
    }
    return ico;
}
}

int wmain(int argc, wchar_t** argv) {
    try {
        if (argc != 3) throw std::runtime_error("Usage: icon_tool input.svg output.ico");
        std::ifstream input(std::filesystem::path(argv[1]), std::ios::binary);
        if (!input) throw std::runtime_error("Cannot open input SVG");
        std::string svg(std::istreambuf_iterator<char>{input}, {});
        if (svg.empty() || input.bad()) throw std::runtime_error("Cannot read input SVG");
        const auto ico = buildIcon(svg);
        std::ofstream output(std::filesystem::path(argv[2]), std::ios::binary);
        output.write(reinterpret_cast<const char*>(ico.data()), static_cast<std::streamsize>(ico.size()));
        output.close();
        if (!output) throw std::runtime_error("Cannot write output ICO");
        return 0;
    } catch (const std::exception& error) {
        std::fprintf(stderr, "icon_tool: %s\n", error.what());
        return 1;
    }
}
