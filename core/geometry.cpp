#include "local.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace dd {
namespace {
void validate(const Geometry& g) {
    if (g.turns < 0 || g.turns > 3 || !(std::abs(g.angle) <= 45) ||
        !(0 <= g.left && g.left < g.right && g.right <= 1 &&
          0 <= g.top && g.top < g.bottom && g.bottom <= 1))
        throw std::invalid_argument("裁切或旋轉範圍無效");
}

struct Layout {
    Size frame, crop;
    int left, top;
    double cosine, sine;
};

// Round in the original axis direction so half-pixel boundaries and very
// narrow crops select the same pixels before and after a quarter turn.
std::pair<int,int> bounds(double lo, double hi, int extent, bool reverse) {
    if (reverse) {
        std::swap(lo, hi);
        lo = 1-lo;
        hi = 1-hi;
    }
    const double tolerance = 2 * std::numeric_limits<double>::epsilon() * extent;
    const int first = std::min(extent-1, int(std::lround(lo*extent + tolerance)));
    const int end = std::max(first+1, int(std::lround(hi*extent + tolerance)));
    if (reverse) return {extent-end, extent-first};
    return {first, end};
}

Layout layout(const Image& image, const Geometry& g) {
    validate(g);
    if (image.width <= 0 || image.height <= 0 ||
        std::uint64_t(image.width) * image.height > 120'000'000)
        throw std::invalid_argument("影像尺寸無效或超過 120 MP");
    int w = image.width, h = image.height;
    if (g.turns % 2) std::swap(w, h);
    const double angle = g.angle * std::numbers::pi / 180;
    double c = std::cos(angle), s = std::sin(angle);
    // Fit a centered rectangle of the same aspect ratio inside the tilted frame.
    const double scale = 1 / (c + std::abs(s) * std::max(double(w)/h, double(h)/w));
    w = std::max(1, int(std::lround(w * scale)));
    h = std::max(1, int(std::lround(h * scale)));
    const auto [left,right] = bounds(g.left, g.right, w, g.turns == 1 || g.turns == 2);
    const auto [top,bottom] = bounds(g.top, g.bottom, h, g.turns >= 2);
    // Compose quarter turns exactly, with no sin(pi/2) rounding at pixel centers.
    for (int i = 0; i < g.turns; ++i) {
        std::swap(c, s);
        c = -c;
    }
    return {{w,h}, {right-left,bottom-top}, left, top, c, s};
}

std::array<double,2> inverse(const Image& image,const Layout& l,double x,double y) {
    double dx=x+l.left-(l.frame.width-1)*.5, dy=y+l.top-(l.frame.height-1)*.5;
    return {l.cosine*dx + l.sine*dy + (image.width-1)*.5,
            l.cosine*dy - l.sine*dx + (image.height-1)*.5};
}

void render(const Image& image, const Edits& edits, const Layout& l,
            int x, int y, int count, std::uint16_t* out) {
    const int w = image.width, h = image.height;
    if (!out || (!image.raw && std::size_t(w)*h*3 != image.rgb.size()) ||
        x < 0 || y < 0 || y >= l.crop.height || count < 1 || x > l.crop.width - count)
        throw std::invalid_argument("無效的影像資料或輸出範圍");
    detail::Filter filter(edits);
    if (edits.locals.empty() && !image.raw && !filter.active() && edits.geometry.angle == 0 && !edits.geometry.turns) {
        develop_span(image.rgb.data()+((y+l.top)*w+x+l.left)*3,count,edits,out);
        return;
    }
    thread_local detail::RawTiles tiles;
    if(image.raw) tiles.bind(image,edits.v3,filter);
    auto pixel=[&](int u,int v) -> detail::RGB {
        if(image.raw) return tiles.pixel(image,u,v);
        if(filter.active()) return filter.apply(image.rgb.data(),w,h,u,v);
        const auto* p=image.rgb.data()+(v*w+u)*3;
        return {p[0],p[1],p[2]};
    };
    // Only gather the visible scanline. Interpolate in scene-linear RGB before tone mapping.
    thread_local std::vector<float> line;
    line.resize(3*count);
    auto [u0,v0]=inverse(image,l,x,y);
    if (edits.geometry.angle == 0) {
        int u = int(u0), v = int(v0);
        for (int i = 0; i < count; ++i) {
            auto p=pixel(u,v);
            std::copy_n(p.data(),3,line.data()+3*i);
            u += int(l.cosine);
            v -= int(l.sine);
        }
    } else {
        for (int i = 0; i < count; ++i) {
            const double u = std::clamp(u0+i*l.cosine, 0., double(w-1));
            const double v = std::clamp(v0-i*l.sine, 0., double(h-1));
            const int x0 = int(u), y0 = int(v), x1 = std::min(x0+1,w-1), y1 = std::min(y0+1,h-1);
            const float fx = float(u-x0), fy = float(v-y0);
            const auto a=pixel(x0,y0),b=pixel(x1,y0),c=pixel(x0,y1),d=pixel(x1,y1);
            for (int k = 0; k < 3; ++k) {
                float top = a[k] + fx*(b[k]-a[k]), bottom = c[k] + fx*(d[k]-c[k]);
                line[3*i+k] = top + fy*(bottom-top);
            }
        }
    }
    if(!edits.locals.empty()) {
        auto source=[&](int i) {
            auto [u,v]=inverse(image,l,x+i,y);
            return std::array{std::clamp(u,0.,double(w-1)),std::clamp(v,0.,double(h-1))};
        };
        local::apply(image,edits.locals,line.data(),count,source,pixel);
    }
    develop_span(line.data(), count, edits, out);
}
} // namespace

float mask_weight(const LocalEdit& edit,Point uv,int w,int h) {
    return local::Mask(edit,w,h).weight(uv);
}

Size output_size(const Image& image, const Geometry& g) {
    return layout(image, g).crop;
}

std::array<double,2> source_xy(const Image& image,const Geometry& geometry,double x,double y) {
    if(!std::isfinite(x) || !std::isfinite(y)) throw std::invalid_argument("座標無效");
    auto [u,v]=inverse(image,layout(image,geometry),x,y);
    return {std::clamp(u,0.,double(image.width-1)),std::clamp(v,0.,double(image.height-1))};
}

Geometry rotate(Geometry g, int quarter_turns) {
    validate(g);
    for (int i = (quarter_turns % 4 + 4) % 4; i > 0; --i)
        g = {(g.turns + 1) % 4, g.angle, 1-g.bottom, g.left, 1-g.top, g.right};
    return g;
}

void render_span(const Image& image, const Edits& edits, int x, int y, int count,
                 std::uint16_t* out) {
    render(image, edits, layout(image, edits.geometry), x, y, count, out);
}

void render_row(const Image& image, const Edits& edits, int y, std::uint16_t* out) {
    const auto l = layout(image, edits.geometry);
    render(image, edits, l, 0, y, l.crop.width, out);
}
} // namespace dd
