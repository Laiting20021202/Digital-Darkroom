#include "image.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}
template<class F>
void invalid(F fn) {
    try { fn(); } catch (const std::invalid_argument&) { return; }
    throw std::runtime_error("invalid geometry accepted");
}

using Pixels = std::vector<std::uint16_t>;
Pixels render(const dd::Image& image, dd::Geometry g) {
    auto [w,h] = dd::output_size(image, g);
    Pixels result(w*h*3);
    dd::Edits e;
    e.geometry = g;
    for (int y = 0; y < h; ++y) {
        auto* row = result.data()+3*w*y;
        dd::render_row(image, e, y, row);
        if (w > 1) {
            Pixels partial((w-1)*3);
            dd::render_span(image, e, 1, y, w-1, partial.data());
            check(std::equal(partial.begin(),partial.end(),row+3), "span differs from row");
        }
    }
    return result;
}
} // namespace

int main() {
    dd::Image im{3,2,{}};
    for (int i = 1; i <= 6; ++i) im.rgb.insert(im.rgb.end(), {i*.1f,i*.07f,i*.02f});
    const auto ref = render(im,{});
    check(dd::source_xy(im,{1},0,0)==std::array<double,2>{0.,1.},"clockwise coordinate");
    check(dd::source_xy(im,{1},1,2)==std::array<double,2>{2.,0.},"last rotated coordinate");
    invalid([&]{ dd::source_xy(im,{},NAN,0); });
    invalid([&]{ dd::sample_linear(im,3,0,true); });
    auto sample=dd::sample_linear(im,1,1,true);
    check(sample[0]==im.rgb[12],"RGB source sample");
    auto pick = [&](std::initializer_list<int> order) {
        Pixels result;
        for (int i : order) result.insert(result.end(),ref.begin()+3*(i-1),ref.begin()+3*i);
        return result;
    };
    check(render(im,{1}) == pick({4,1,5,2,6,3}), "clockwise");
    check(render(im,{2}) == pick({6,5,4,3,2,1}), "half turn");
    check(render(im,dd::rotate({},-1)) == pick({3,6,2,5,1,4}), "counterclockwise");
    dd::Geometry crop{0,0,.25,0,1,.5};
    check(render(im,crop) == pick({2,3}), "crop");
    check(dd::source_xy(im,crop,0,0)==std::array<double,2>{1.,0.},"crop coordinate");
    auto turned = dd::rotate(crop,1);
    check(turned == dd::Geometry{1,0,.5,.25,1,1}, "rotate bounds");
    check(render(im,turned) == pick({2,3}), "crop after rotation");
    check(dd::rotate(turned,3) == crop, "round trip");
    check(render(im,{0,0,.999,.999,1,1}) == pick({6}), "one pixel crop");
    for (double left : {.5, .500001, .999}) {
        dd::Geometry edge{0,0,left,0,1,1};
        check(render(im,dd::rotate(edge,2)) == pick({6,3}), "reversed odd-width boundary");
    }

    // A horizontal linear gradient remains affine under bilinear interpolation.
    dd::Image ramp{11,11,{}};
    for (int i = 0; i < 121; ++i) ramp.rgb.insert(ramp.rgb.end(),3,(i%11)*.1f);
    auto size = dd::output_size(ramp,{0,30});
    check(size.width == 8 && size.height == 8, "inscribed dimensions");
    auto tilted = render(ramp,{0,30}), reversed = render(ramp,{0,-30});
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            float gray = float((5 + (x-3.5)*std::sqrt(.75) + (y-3.5)*.5)*.1);
            float in[]{gray,gray,gray};
            std::uint16_t expected[3];
            dd::develop_span(in,1,{},expected);
            auto sample = tilted[3*(8*y+x)];
            check(std::abs(int(sample)-expected[0]) <= 1, "angle sign or interpolation");
            check(sample == reversed[3*(8*(7-y)+x)], "opposite angle");
        }
    }
    for (int turn = 0; turn < 4; ++turn)
        for (float angle : {-45.f,-8.f,.01f,45.f}) {
            auto pixels = render({19,7,std::vector<float>(19*7*3,1)}, {turn,angle});
            check(std::all_of(pixels.begin(), pixels.end(), [](auto n){ return n == 65535; }),
                  "straightening introduced empty borders");
        }

    // Isolate each filter on a neutral patch with deterministic chroma/luma noise.
    dd::Image patch{36,36,{}};
    for(int y=0;y<36;++y) for(int x=0;x<36;++x) {
        float l=.18f+((3*x+2*y)%7-3)*.002f;
        float c=((5*x+9*y)%11-5)*.002f;
        patch.rgb.insert(patch.rgb.end(),{l+c,l,l-c});
    }
    auto deviation=[&](const dd::Edits& e) {
        std::uint16_t row[108];
        double chroma=0,variation=0;
        for(int y=0;y<36;++y) {
            dd::render_row(patch,e,y,row);
            for(int x=1;x<36;++x) {
                chroma+=std::abs(int(row[3*x])-row[3*x+2]);
                variation+=std::abs(int(row[3*x+1])-row[3*x-2]);
            }
        }
        return std::array{chroma,variation};
    };
    auto base=deviation({});
    dd::Edits levels;
    levels.color_noise=65;
    check(deviation(levels)[0] < .75*base[0],"chroma denoise");
    levels={}; levels.denoise=65;
    check(deviation(levels)[1] < .75*base[1],"luminance denoise");
    levels={}; levels.sharpening=60;
    auto enhanced=deviation(levels);
    check(enhanced[1]>base[1],"sharpening");
    levels.masking=85;
    check(deviation(levels)[1]<enhanced[1],"sharpen masking");
    levels.radius=NAN;
    invalid([&]{ deviation(levels); });
    invalid([&]{ dd::output_size(im, {4}); });
    invalid([&]{ dd::output_size(im, {0,-45.1f}); });
    invalid([&]{ dd::output_size(im, {0,std::numeric_limits<float>::quiet_NaN()}); });
    invalid([&]{ dd::output_size(im, {0,0,0,.7,1,.7}); });
    invalid([&]{ dd::output_size(im, {0,0,0,0,1.01,1}); });
    std::uint16_t out[9];
    invalid([&]{ dd::render_span(im,{},0,1,0,out); });
    invalid([&]{ dd::render_span(im,{},2,1,std::numeric_limits<int>::max(),out); });
    invalid([&]{ dd::render_span(im,{},-1,0,1,out); });
    invalid([&]{ dd::render_row(im,{},0,nullptr); });
    invalid([&]{ dd::render_row({3,2,{}},{},0,out); });
}
