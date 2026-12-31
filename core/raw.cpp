#include "image.hpp"

#include <libraw/libraw.h>

#include <algorithm>
#include <cmath>
#include <memory>
#include <stdexcept>
#include <string>
#include <string_view>

namespace dd {
namespace {

void check(int status) {
    if (status != LIBRAW_SUCCESS)
        throw std::runtime_error(std::string("RAW 解碼失敗：") + libraw_strerror(status));
}

void check_size(const libraw_image_sizes_t& s) {
    if (s.width < 2 || s.height < 2 ||
        s.width + s.left_margin > s.raw_width || s.height + s.top_margin > s.raw_height ||
        std::uint64_t(s.raw_width) * s.raw_height > 160'000'000 ||
        std::uint64_t(s.width) * s.height > 120'000'000)
        throw std::runtime_error("RAW 尺寸無效或超過 120 MP");
}

struct Calibration {
    const libraw_colordata_t& c;
    float gain[4]{};

    explicit Calibration(const libraw_colordata_t& color) : c(color) {
        const auto valid = [](const float* m) {
            return m[0] > 0 && m[1] > 0 && m[2] > 0;
        };
        const float* wb = valid(c.cam_mul) ? c.cam_mul : c.pre_mul;
        if (!valid(wb) && !c.as_shot_wb_applied)
            throw std::runtime_error("無法讀取 RAW 白平衡資料");
        for (int i = 0; i < 4; ++i) {
            gain[i] = c.as_shot_wb_applied ? 1.f : wb[i == 3 && wb[3] <= 0 ? 1 : i] / wb[1];
            if (!std::isfinite(gain[i]) || gain[i] <= 0 || gain[i] > 128)
                throw std::runtime_error("RAW 白平衡資料異常");
        }
        // An unknown camera can leave LibRaw's default identity matrix in place.
        bool identity = true;
        for (int i = 0; i < 3; ++i) {
            const auto& row = c.rgb_cam[i];
            for (int j = 0; j < 3; ++j)
                identity &= row[j] == (i == j ? 1.f : 0.f);
            float strength = std::abs(row[0]) + std::abs(row[1]) + std::abs(row[2]);
            if (!std::isfinite(strength) || strength < 0.01f || strength > 128)
                throw std::runtime_error("無法取得有效的相機色彩矩陣");
        }
        if (identity && !c.cam_xyz[0][0] && !c.cmatrix[0][0])
            throw std::runtime_error("缺少相機色彩矩陣");
        auto rows = c.cblack[4], cols = c.cblack[5];
        if ((rows == 0) != (cols == 0) ||
            std::uint64_t(rows) * cols > std::size(c.cblack) - 6)
            throw std::runtime_error("RAW 黑電平校正區域無效");
    }

    float normalize(unsigned sample, int channel, int x, int y) const {
        auto rows = c.cblack[4], cols = c.cblack[5];
        float black = float(c.black) + c.cblack[channel];
        if (rows) black += c.cblack[6 + (y % rows) * cols + x % cols];
        if (c.maximum <= black) throw std::runtime_error("RAW 黑白電平資料無效");
        return std::max(0.f, sample - black) * gain[channel] / (c.maximum - black);
    }
};

struct Bayer {
    // LibRaw numbers the two green sites separately for split black levels.
    int site[2][2];
    int channel(int x, int y) const { return site[y & 1][x & 1]; }
    int color(int x, int y) const {
        const int index = channel(x, y);
        return index == 3 ? 1 : index;
    }

    explicit Bayer(LibRaw& raw) {
        int counts[3]{};
        for (int y = 0; y < 2; ++y)
            for (int x = 0; x < 2; ++x) {
                site[y][x] = raw.COLOR(y, x);
                if (site[y][x] < 0 || site[y][x] > 3)
                    throw std::runtime_error("無效的 Bayer 色彩排列");
                ++counts[color(x, y)];
            }
        bool repeats = true;
        for (int y = 2; y < 8; ++y)
            for (int x = 0; x < 2; ++x)
                repeats &= raw.COLOR(y, x) == channel(x, y);
        if (!repeats || counts[0] != 1 || counts[1] != 2 || counts[2] != 1 ||
            (color(0, 0) == 1) != (color(1, 1) == 1))
            throw std::runtime_error("目前僅支援標準 Bayer 色彩濾鏡排列");
    }
};

} // namespace

Image load_raw(const std::filesystem::path& path) {
    // The decoder alone can exceed the stack size of a mobile worker thread.
    auto raw = std::make_unique<LibRaw>();
    check(raw->open_file(path.string().c_str()));
    auto& d = raw->imgdata;
    const auto& s = d.sizes;
    const auto& id = d.idata;
    check_size(s);
    const bool linear = id.dng_version && id.filters == 0;
    if ((!linear && id.filters < 1000) || raw->is_fuji_rotated() || id.colors != 3 ||
        raw->is_floating_point() ||
        std::string_view(id.cdesc, 3) != "RGB" || s.pixel_aspect != 1.0)
        throw std::runtime_error("目前支援標準 Bayer RAW 及三色整數 Linear DNG");

    check(raw->unpack());
    if (raw->error_count()) throw std::runtime_error("RAW 資料不完整或損壞");
    check_size(s);
    const auto& data = d.rawdata;
    const unsigned channels = linear ? (data.color3_image ? 3 : 4) : 1;
    if ((linear ? !data.color3_image && !data.color4_image : !data.raw_image) ||
        s.raw_pitch < s.raw_width * channels * sizeof(std::uint16_t) ||
        s.raw_pitch % (channels * sizeof(std::uint16_t)))
        throw std::runtime_error("不支援此 RAW 像素格式");

    const Calibration cal(d.color);
    const int w = s.width, h = s.height;
    const bool transpose = s.flip & 4;
    Image result{transpose ? h : w, transpose ? w : h, {}};
    result.rgb.resize(std::size_t(w) * h * 3);
    const auto store = [&](int x, int y, float r, float g, float b) {
        if (s.flip & 1) x = w - 1 - x;
        if (s.flip & 2) y = h - 1 - y;
        if (transpose) std::swap(x, y);
        float* dst = result.rgb.data() + (std::size_t(y) * result.width + x) * 3;
        for (const auto& row : d.color.rgb_cam)
            *dst++ = row[0] * r + row[1] * g + row[2] * b;
    };
    const std::size_t stride = s.raw_pitch / (channels * sizeof(std::uint16_t));
    if (linear) {
        for (int y = 0; y < h; ++y) {
            const auto base = (s.top_margin + y) * stride + s.left_margin;
            for (int x = 0; x < w; ++x) {
                const auto* p = data.color3_image ? data.color3_image[base + x]
                                                  : data.color4_image[base + x];
                store(x, y, cal.normalize(p[0], 0, x, y), cal.normalize(p[1], 1, x, y),
                      cal.normalize(p[2], 2, x, y));
            }
        }
        return result;
    }

    const Bayer bayer(*raw);
    // Only three calibrated rows are needed. Reflect the first and last samples
    // across the image edge so that the Bayer phase stays intact.
    std::array<std::vector<float>, 3> rows;
    for (auto& row : rows) row.resize(w + 2);
    const auto prepare = [&](int y) {
        float* row = rows[y % 3].data() + 1;
        const auto* pixels = data.raw_image + (s.top_margin + y) * stride + s.left_margin;
        for (int x = 0; x < w; ++x)
            row[x] = cal.normalize(pixels[x], bayer.channel(x, y), x, y);
        row[-1] = row[1];
        row[w] = row[w - 2];
    };
    prepare(0);
    for (int y = 0; y < h; ++y) {
        if (y + 1 < h) prepare(y + 1);
        const auto* top = rows[(y == 0 ? 1 : y - 1) % 3].data() + 1;
        const auto* mid = rows[y % 3].data() + 1;
        const auto* bot = rows[(y == h - 1 ? h - 2 : y + 1) % 3].data() + 1;
        const bool red_row = bayer.color(0, y) == 0 || bayer.color(1, y) == 0;
        for (int x = 0; x < w; ++x) {
            const float horizontal = (mid[x - 1] + mid[x + 1]) * 0.5f;
            const float vertical = (top[x] + bot[x]) * 0.5f;
            if (bayer.color(x, y) == 1) {
                store(x, y, red_row ? horizontal : vertical, mid[x],
                      red_row ? vertical : horizontal);
            } else {
                const float opposite = (top[x - 1] + top[x + 1] + bot[x - 1] + bot[x + 1]) * 0.25f;
                const float green = (horizontal + vertical) * 0.5f;
                store(x, y, red_row ? mid[x] : opposite, green, red_row ? opposite : mid[x]);
            }
        }
    }
    return result;
}

} // namespace dd
