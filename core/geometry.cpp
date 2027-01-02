#include "local.hpp"
#include "camera.hpp"
#include "analysis.hpp"
#include "tone.hpp"
#include "effects.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <stdexcept>
#include <utility>

namespace dd {
namespace {
void validate(const Geometry& g) {
    if (g.turns < 0 || g.turns > 3 || !(std::abs(g.angle) <= 45) || !(std::abs(g.distortion)<=100) ||
        !(g.scale>=50 && g.scale<=200 && std::abs(g.shift_x)<=100 && std::abs(g.shift_y)<=100) ||
        !(std::abs(g.vertical)<=100 && std::abs(g.horizontal)<=100 && std::abs(g.aspect)<=100) ||
        !(0 <= g.left && g.left < g.right && g.right <= 1 &&
          0 <= g.top && g.top < g.bottom && g.bottom <= 1))
        throw std::invalid_argument("裁切或旋轉範圍無效");
}

struct Perspective {
    double x, y, bias, stretch_x, stretch_y;
};

struct Layout {
    Size frame, crop;
    int left, top;
    double cosine, sine, radial, zoom;
    Perspective project;
    double sx,sy,tx,ty;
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
    // Positive correction draws compressed barrel edges inward in the input.
    // For the opposite sign, fit the most expanded sample (a corner) into
    // the inscribed frame. The radial derivative stays positive at both limits.
    double d=g.optics ? .0024*g.distortion:0;
    double frame2=.25*(double(w-1)*(w-1)+double(h-1)*(h-1));
    double radius2=.25*(double(image.width-1)*(image.width-1)+double(image.height-1)*(image.height-1));
    double radial=d/std::max(1.,radius2);
    Perspective project{};
    if (g.horizontal || g.vertical || g.aspect) {
        // Inverse homography in centered image coordinates. Add the maximum
        // possible denominator loss so even the widest corner stays in frame.
        double rx = .5*(w-1), ry = .5*(h-1);
        double kx = .0028*g.horizontal, ky = .0028*g.vertical;
        // A rounded inscribed rectangle can extend a fraction of a pixel past
        // the outermost center. Keep the mapping invertible at the edges.
        double fit = 1;
        double ex = std::abs(c)*rx + std::abs(s)*ry;
        double ey = std::abs(s)*rx + std::abs(c)*ry;
        if (ex && image.width > 1) fit = std::min(fit,.5*(image.width-1)/ex);
        if (ey && image.height > 1) fit = std::min(fit,.5*(image.height-1)/ey);
        project = {rx ? kx/rx : 0, ry ? ky/ry : 0, 1+std::abs(kx)+std::abs(ky),
                   fit*std::exp2(-.005*std::max(0.f,g.aspect)),
                   fit*std::exp2(.005*std::min(0.f,g.aspect))};
    }
    double dx=g.shift_x*.008,dy=g.shift_y*.008;
    double scale_xy=100./g.scale;
    if(g.constrain) scale_xy=std::min(scale_xy,1-std::max(std::abs(dx),std::abs(dy)));
    return {{w,h}, {right-left,bottom-top}, left, top, c, s,
            radial,1/(1+std::max(0.,-radial*frame2)),project,
            g.flip_x ? -scale_xy:scale_xy,g.flip_y ? -scale_xy:scale_xy,
            dx*(w-1)*.5,dy*(h-1)*.5};
}

std::array<double,2> inverse(const Image& image,const Layout& l,double x,double y) {
    double dx=x+l.left-(l.frame.width-1)*.5, dy=y+l.top-(l.frame.height-1)*.5;
    dx=dx*l.sx+l.tx; dy=dy*l.sy+l.ty;
    const auto& p = l.project;
    if (p.bias) {
        double d = std::max(.001,p.bias + p.x*dx + p.y*dy);
        dx *= p.stretch_x/d;
        dy *= p.stretch_y/d;
    }
    if(l.radial) {
        double scale=l.zoom*(1-l.radial*(dx*dx+dy*dy));
        dx*=scale; dy*=scale;
    }
    return {l.cosine*dx + l.sine*dy + (image.width-1)*.5,
            l.cosine*dy - l.sine*dx + (image.height-1)*.5};
}

void render(const Image& image, const Edits& edits, const Layout& l,
            int x, int y, int count, std::uint16_t* out, float* linear=nullptr,bool hdr_output=false,float* scene=nullptr,bool reuse=false) {
    const int w = image.width, h = image.height;
    if ((!out && !linear) || (!image.tiled() && std::size_t(w)*h*3 != image.rgb.size()) ||
        x < 0 || y < 0 || y >= l.crop.height || count < 1 || x > l.crop.width - count)
        throw std::invalid_argument("無效的影像資料或輸出範圍");
    const camera::Balance balance(image.camera,edits);
    // Pasting RAW settings onto an ordinary image must skip sensor processing.
    const bool raw=image.camera.valid;
    auto finish=[&](const float* row) {
        if(edits.process>=11) tone::wide_span(row,count,edits,x,y,balance.active,hdr_output,linear,out,
                                            raw?&image.camera.reference:nullptr);
        else if(linear || edits.hdr) tone::hdr_span(row,count,edits,x,y,linear,out,balance.active);
        else {
            if(balance.active) tone::balanced_span(row,count,edits,out);
            else develop_span(row,count,edits,out);
            if(edits.grain) effects::grain(out,count,x,y,edits);
        }
    };
    if(reuse && scene) { finish(scene); return; }
    detail::Filter filter(edits);
    effects::Filter effects(edits,w,h,raw,!image.tiled()&&!filter.active()?image.rgb.data():nullptr,hdr_output);
    if(image.tiled()) effects.cache_raw_detail(filter);
    const bool resample=edits.geometry.angle || l.radial || l.project.bias ||
        l.sx!=1 || l.sy!=1 || l.tx || l.ty;
    if (!resample && !edits.geometry.turns && !image.tiled() && !balance.active && !filter.active() && edits.locals.empty() &&
        !effects.active() && !edits.vignette && !edits.grain) {
        const float* row=image.rgb.data()+((y+l.top)*w+x+l.left)*3;
        if(scene) std::copy_n(row,3*count,scene);
        finish(row);
        return;
    }
    thread_local detail::SourceTiles tiles;
    if(image.tiled()) tiles.bind(image,edits.v3,filter,edits.process>=10 && edits.recover);
    effects::PixelCache<512> neighborhood;
    effects::PixelCache<16> resampled;
    auto detail=[&](int u,int v) { return filter.apply(image.rgb.data(),w,h,u,v); };
    auto base=[&](int u,int v) -> detail::RGB {
        if(image.tiled()) return tiles.pixel(image,u,v);
        if(filter.active()) return effects.active() ? neighborhood.get(u,v,w,detail) : detail(u,v);
        const auto* p=image.rgb.data()+(v*w+u)*3;
        return {p[0],p[1],p[2]};
    };
    auto adjust=[&](int u,int v) {
        auto p=base(u,v);
        return balance.apply(effects.active() ? effects.apply(u,v,p,base) : p);
    };
    auto pixel=[&](int u,int v) {
        return resample && effects.active() ? resampled.get(u,v,w,adjust) : adjust(u,v);
    };
    auto source=[&](int i) {
        auto [u,v]=inverse(image,l,x+i,y);
        return std::array{std::clamp(u,0.,double(w-1)),std::clamp(v,0.,double(h-1))};
    };
    // Only gather the visible scanline. Interpolate in scene-linear RGB before tone mapping.
    thread_local std::vector<float> line;
    line.resize(3*count);
    if (!resample) {
        auto [u0,v0]=source(0);
        int u = int(u0), v = int(v0);
        for (int i = 0; i < count; ++i) {
            auto p=pixel(u,v);
            std::copy_n(p.data(),3,line.data()+3*i);
            u += int(l.cosine);
            v -= int(l.sine);
        }
    } else {
        for (int i = 0; i < count; ++i) {
            auto [u,v]=source(i);
            auto p=local::bilinear(u,v,w,h,pixel);
            std::copy_n(p.data(),3,line.data()+3*i);
        }
    }
    if(!edits.locals.empty()) local::apply(image,edits.locals,line.data(),count,source,pixel,base);
    if(edits.vignette) effects::vignette(line.data(),count,x,y,l.crop,edits);
    if(scene) std::copy_n(line.data(),3*count,scene);
    finish(line.data());
    if(!edits.geometry.constrain) for(int i=0;i<count;++i) {
        auto [u,v]=inverse(image,l,x+i,y);
        if(u<-.5 || v<-.5 || u>w-.5 || v>h-.5) {
            if(linear) std::fill_n(linear+3*i,3,0.f);
            if(out) std::fill_n(out+3*i,3,0);
        }
    }
}
} // namespace

bool upright(const Image& small,Geometry& g,Upright mode,const std::vector<Guide>& guides) {
    return analysis::solve(small,g,mode,guides);
}

bool analyze_aberration(const Image& small,Edits& e) {
    return analysis::aberration(small,e);
}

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

std::array<double,2> output_xy(const Image& image,const Geometry& geometry,double sx,double sy) {
    if(!std::isfinite(sx) || !std::isfinite(sy)) throw std::invalid_argument("座標無效");
    const auto l=layout(image,geometry);
    double u=sx-.5*(image.width-1),v=sy-.5*(image.height-1);
    if(l.radial && (u || v)) {
        // Invert the monotone cubic along the source ray. Outside the visible
        // frame use its tangent, so off-crop handles never fold back into view.
        double source=std::hypot(u,v),target=source/l.zoom;
        double limit=.5*std::hypot(l.frame.width-1,l.frame.height-1);
        double k=l.radial, edge=limit*(1-k*limit*limit);
        double r=std::min(limit,target);
        if(target>edge) r=limit+(target-edge)/(1-3*k*limit*limit);
        else for(int i=0;i<7;++i)
            r-=(r*(1-k*r*r)-target)/(1-3*k*r*r);
        u*=r/source; v*=r/source;
    }
    double dx=l.cosine*u-l.sine*v, dy=l.sine*u+l.cosine*v;
    const auto& p = l.project;
    if (p.bias) {
        dx /= p.stretch_x;
        dy /= p.stretch_y;
        // Off-frame mask handles beyond the vanishing line stay offscreen.
        double d = p.bias/std::max(1e-6,1-p.x*dx-p.y*dy);
        dx *= d;
        dy *= d;
    }
    return {(dx-l.tx)/l.sx+.5*(l.frame.width-1)-l.left,
            (dy-l.ty)/l.sy+.5*(l.frame.height-1)-l.top};
}

Geometry rotate(Geometry g, int quarter_turns) {
    validate(g);
    for (int i = (quarter_turns % 4 + 4) % 4; i > 0; --i) {
        auto previous=g;
        g.turns=(g.turns+1)%4;
        std::swap(g.flip_x,g.flip_y);
        g.shift_x=-previous.shift_y;
        g.shift_y=previous.shift_x;
        g.horizontal=-previous.vertical;
        g.vertical=previous.horizontal;
        g.aspect=-previous.aspect;
        g.left=1-previous.bottom;
        g.top=previous.left;
        g.right=1-previous.top;
        g.bottom=previous.right;
    }
    return g;
}

void render_span(const Image& image, const Edits& edits, int x, int y, int count,
                 std::uint16_t* out) {
    render(image, edits, layout(image, edits.geometry), x, y, count, out);
}

void render_preview_span(const Image& image,const Edits& edits,int x,int y,int count,
                         std::uint16_t* out,float* scene,bool reuse) {
    render(image,edits,layout(image,edits.geometry),x,y,count,out,nullptr,false,scene,reuse);
}

void render_row(const Image& image, const Edits& edits, int y, std::uint16_t* out) {
    const auto l = layout(image, edits.geometry);
    render(image, edits, l, 0, y, l.crop.width, out);
}

void render_float_row(const Image& image,const Edits& edits,int y,float* rgb,bool hdr_output) {
    if(edits.process<11) throw std::invalid_argument("浮點廣色域需要新版顯影");
    const auto l=layout(image,edits.geometry);
    render(image,edits,l,0,y,l.crop.width,nullptr,rgb,hdr_output);
}

void render_hdr_row(const Image& image,const Edits& edits,int y,float* rgb) {
    const auto l=layout(image,edits.geometry);
    render(image,edits,l,0,y,l.crop.width,nullptr,rgb,true);
    if(edits.process>=11) {
        float limit=std::exp2(edits.headroom);
        for(int i=0;i<l.crop.width;++i,rgb+=3) {
            auto c=tone::destination({rgb[0],rgb[1],rgb[2]},Space::srgb,limit);
            rgb[0]=c.r; rgb[1]=c.g; rgb[2]=c.b;
        }
    }
}
} // namespace dd
