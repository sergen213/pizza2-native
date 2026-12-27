#include "encode.h"
#include <ConvectionKernels.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace pc2::art {
namespace {
using Pixel = std::array<float, 4>;
struct Level { int w = 0, h = 0; std::vector<Pixel> px; };

Pixel premultiplied(uint32_t p) {
    const float a = float(p >> 24), k = a / 255;
    return {float(p & 255) * k, float(p >> 8 & 255) * k, float(p >> 16 & 255) * k, a};
}
// Half the width, and turned on its side: twice gives half the size.
Level half_turned(const Level& in) {
    Level out{in.h, std::max(1, in.w / 2), {}};
    out.px.resize(size_t(out.w) * size_t(out.h));
    const float step = float(in.w) / float(out.h);
    for (int x = 0; x < out.h; ++x) {
        const float from = float(x) * step, to = std::min(float(in.w), from + step);
        for (int y = 0; y < in.h; ++y) {
            Pixel sum{};
            for (int i = int(from); i < in.w && float(i) < to; ++i) {
                const float part = (std::min(to, float(i + 1)) - std::max(from, float(i))) / step;
                for (size_t c = 0; c < 4; ++c) sum[c] += in.px[size_t(y) * size_t(in.w) + size_t(i)][c] * part;
            }
            out.px[size_t(x) * size_t(out.w) + size_t(y)] = sum;
        }
    }
    return out;
}
void encode(const Level& level, BlockFormat format, std::byte* out) {
    static const cvtt::Options options = [] {
        cvtt::Options o;
        o.flags = cvtt::Flags::BC7_FastIndexing | cvtt::Flags::Uniform | cvtt::Flags::BC7_RespectPunchThrough | cvtt::Flags::S3TC_Paranoid;
        return o;
    }();
    static const cvtt::BC7EncodingPlan plan = [] { // everything instead of 40 takes five times as long and gains 0.1 dB
        cvtt::BC7EncodingPlan p;
        cvtt::Kernels::ConfigureBC7EncodingPlanFromQuality(p, 40);
        return p;
    }();
    const int columns = (level.w + 3) / 4, count = columns * ((level.h + 3) / 4);
    constexpr int kAtOnce = int(cvtt::NumParallelBlocks);
    for (int first = 0; first < count; first += kAtOnce) {
        cvtt::PixelBlockU8 in[kAtOnce];
        for (int b = 0; b < kAtOnce; ++b) {
            const int at = std::min(first + b, count - 1), left = at % columns * 4, top = at / columns * 4;
            for (int i = 0; i < 16; ++i) { // the edge goes on beyond the picture
                const Pixel& p = level.px[size_t(std::min(top + i / 4, level.h - 1)) * size_t(level.w) + size_t(std::min(left + i % 4, level.w - 1))];
                for (size_t c = 0; c < 4; ++c) in[b].m_pixels[i][c] = uint8_t(std::lround(std::clamp(p[c], 0.f, 255.f)));
            }
        }
        uint8_t blocks[kAtOnce * 16];
        if (format == BlockFormat::Bc1) cvtt::Kernels::EncodeBC1(blocks, in, options);
        else cvtt::Kernels::EncodeBC7(blocks, in, options, plan);
        const size_t bytes = block_bytes(format);
        std::copy_n(reinterpret_cast<const std::byte*>(blocks), size_t(std::min(kAtOnce, count - first)) * bytes, out + size_t(first) * bytes);
    }
}
} // namespace

formats::BlockPicture encode_blocks(const formats::Image& image, BlockFormat format) {
    formats::BlockPicture out;
    if (image.width <= 0 || image.height <= 0) return out;
    out.width = image.width; out.height = image.height;
    out.format = format;
    out.size = formats::blocks_size(image.width, image.height, format);
    out.levels = std::make_shared_for_overwrite<std::byte[]>(out.size);
    Level level{image.width, image.height, {}};
    level.px.resize(image.rgba.size());
    std::ranges::transform(image.rgba, level.px.begin(), premultiplied);
    for (std::byte* to = out.levels.get();; level = half_turned(half_turned(level))) {
        encode(level, format, to);
        to += size_t((level.w + 3) / 4) * size_t((level.h + 3) / 4) * block_bytes(format);
        if (level.w == 1 && level.h == 1) return out;
    }
}

Difference compare(const formats::Image& image, const formats::BlockPicture& blocks) {
    double all = 0, worst = 0;
    size_t seen = 0;
    const std::byte* block = blocks.levels.get();
    for (int y = 0; y < image.height; y += 4)
        for (int x = 0; x < image.width; x += 4, block += block_bytes(blocks.format)) {
            uint32_t got[16];
            blocks.format == BlockFormat::Bc1 ? formats::decode_bc1_block(block, got) : formats::decode_bc7_block(block, got);
            double sum = 0;
            int pixels = 0;
            for (int i = 0; i < 16; ++i) {
                if (x + i % 4 >= image.width || y + i / 4 >= image.height) continue;
                ++pixels;
                const uint32_t want = image.rgba[size_t(y + i / 4) * size_t(image.width) + size_t(x + i % 4)];
                if (!(want >> 24) && !got[i]) continue;
                ++seen;
                const Pixel p = premultiplied(want);
                for (size_t c = 0; c < 4; ++c) { const double d = std::lround(p[c]) - double(got[i] >> 8 * c & 255); sum += d * d; }
            }
            all += sum;
            worst = std::max(worst, sum / (4 * pixels));
        }
    if (all == 0) return {};
    return {10 * std::log10(255.0 * 255.0 * 4 * double(seen) / all), std::sqrt(worst)};
}
} // namespace pc2::art
