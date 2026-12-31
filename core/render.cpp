#include "image.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace dd {
namespace {

void check(const Image& im) {
    if (im.width < 1 || im.height < 1 || im.width > 120000000 / im.height ||
        im.rgb.size() != size_t(im.width) * im.height * 3)
        throw std::invalid_argument("影像尺寸或資料無效");
}

// Interpolation avoids quantizing near-black linear values to an 8-bit preview.
std::uint16_t encode(float value) {
    static const auto table = [] {
        std::array<float, 32769> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            double x = double(i) / (t.size() - 1);
            t[i] = float(65535.0 * (x <= .0031308 ? 12.92*x : 1.055*std::pow(x,1/2.4)-.055));
        }
        return t;
    }();
    if (!(value > 0)) return 0;
    if (value >= 1) return 65535;
    float u = value * (table.size()-1);
    auto index = static_cast<size_t>(u);
    return static_cast<std::uint16_t>(std::lerp(table[index], table[index+1], u-index)+.5f);
}
} // namespace

Image preview(const Image& im, int longest_edge) {
    check(im);
    if (longest_edge < 1) throw std::invalid_argument("無效的預覽大小");
    int edge = std::max(im.width, im.height);
    if (longest_edge >= edge) return im;
    const double scale = double(longest_edge) / edge;
    Image out{std::max(1, int(std::lround(im.width*scale))),
              std::max(1, int(std::lround(im.height*scale))), {}};
    out.rgb.resize(size_t(out.width)*out.height*3);
    for (int y=0; y<out.height; ++y) {
        const int y0 = int(int64_t(y)*im.height/out.height);
        const int y1 = int(int64_t(y+1)*im.height/out.height);
        for (int x=0; x<out.width; ++x) {
            int x0 = int(int64_t(x)*im.width/out.width);
            int x1 = int(int64_t(x+1)*im.width/out.width);
            auto* dst = &out.rgb[(size_t(y)*out.width+x)*3];
            for (int j=y0; j<y1; ++j) {
                auto* row = &im.rgb[(size_t(j)*im.width+x0)*3];
                for (int i=x0; i<x1; ++i, row+=3)
                    for (int k=0; k<3; ++k) dst[k] += row[k];
            }
            for (int k=0; k<3; ++k) dst[k] /= float((y1-y0)*(x1-x0));
        }
    }
    return out;
}

void render_row(const Image& im, const Edits& e, int y, std::uint16_t* out) {
    check(im);
    if (y < 0 || y >= im.height || !out) throw std::invalid_argument("無效的影像列");
    const float gain = std::exp2(e.exposure);
    const float red = gain * std::exp2(e.temperature*.006f + e.tint*.002f);
    const float blue = gain * std::exp2(-e.temperature*.006f + e.tint*.002f);
    const float green = gain * std::exp2(-e.tint*.004f);
    const float high = std::exp2(e.highlights*.012f)-1.f;
    const float low = std::exp2(e.shadows*.016f)-1.f;
    const float saturation = 1.f + e.saturation*.01f;
    const float* src = im.rgb.data()+size_t(y)*im.width*3;
    for (int x=0; x<im.width; ++x, src+=3, out+=3) {
        float r=src[0]*red, g=src[1]*green, b=src[2]*blue;
        float luma = .2126f*r + .7152f*g + .0722f*b;
        float l = std::max(luma, 0.f);
        // Smooth luminance masks preserve RGB ratios and avoid hard shadow boundaries.
        float scale = (1 + low * (.095f/(l+.095f))) *
                      (1 + high * (l/(l+.32f))) *
                      (1 + e.contrast*.008f * ((l-.18f)/(l+.18f)));
        float maxc = std::max({r,g,b});
        float chroma = std::clamp((maxc-std::min({r,g,b})) / std::max(maxc,.001f),0.f,1.f);
        float sat = saturation * (1+e.vibrance*.01f*(1-chroma));
        out[0] = encode((luma + (r-luma)*sat)*scale);
        out[1] = encode((luma + (g-luma)*sat)*scale);
        out[2] = encode((luma + (b-luma)*sat)*scale);
    }
}
} // namespace dd
