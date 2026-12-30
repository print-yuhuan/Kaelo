#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace core::render::image {

// NanoSVG 和 PNG 均使用非预乘 RGBA。每个输出像素覆盖 scale × scale 个采样点。
// 在累加前转换到线性光并预乘透明度，避免白色细线变暗或透明区域的颜色渗入边缘。
inline std::vector<unsigned char> downsampleSvg(const std::vector<unsigned char>& pixels,
                                                int edge, int scale) {
    if (edge <= 0 || scale <= 0) return {};
    const auto n = static_cast<std::size_t>(edge);
    const auto k = static_cast<std::size_t>(scale);
    if (n > pixels.size() / k) return {};
    const auto side = n * k;
    if (side > pixels.size() / side / 4 || side * side * 4 != pixels.size()) return {};
    if (k == 1) return pixels;
    const auto count = k * k;
    if (count > UINT64_MAX / (65536ull * 255)) return {};

    // sRGB 与 16 位线性光之间的转换只建表一次。按相邻色阶的中点填充反向表。
    struct Transfer {
        std::array<std::uint16_t, 256> linear;
        std::array<unsigned char, 65536> srgb;
        Transfer() {
            auto decode = [](double v) {
                const double s = v / 255.0;
                return 65535.0 * (s <= 0.04045 ? s / 12.92 : std::pow((s + 0.055) / 1.055, 2.4));
            };
            std::size_t pos = 0;
            for (int i = 0; i < 256; ++i) {
                linear[i] = static_cast<std::uint16_t>(std::lround(decode(i)));
                const auto end = i == 255 ? srgb.size() : static_cast<std::size_t>(std::ceil(decode(i + 0.5)));
                while (pos < end) srgb[pos++] = static_cast<unsigned char>(i);
            }
        }
    };
    static const Transfer table;
    std::vector<unsigned char> out(n * n * 4);
    for (std::size_t y = 0; y < n; ++y) {
        for (std::size_t x = 0; x < n; ++x) {
            std::uint64_t rgb[3]{}, alpha = 0;
            for (std::size_t dy = 0; dy < k; ++dy) {
                const auto* p = pixels.data() + ((y * k + dy) * side + x * k) * 4;
                for (std::size_t dx = 0; dx < k; ++dx, p += 4) {
                    const unsigned a = p[3];
                    if (!a) continue;
                    alpha += a;
                    for (int c = 0; c < 3; ++c) rgb[c] += table.linear[p[c]] * a;
                }
            }
            if (!alpha) continue;
            auto* dst = out.data() + (y * n + x) * 4;
            dst[3] = static_cast<unsigned char>((alpha + count / 2) / count);
            for (int c = 0; c < 3; ++c) dst[c] = table.srgb[(rgb[c] + alpha / 2) / alpha];
        }
    }
    return out;
}

} // namespace core::render::image
