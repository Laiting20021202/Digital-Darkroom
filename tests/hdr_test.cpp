#include "image.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

static void check(bool ok,const char* reason) {
    if(!ok) throw std::runtime_error(reason);
}
template<class F>
static void invalid(F run) {
    try { run(); } catch(const std::invalid_argument&) { return; }
    throw std::runtime_error("accepted invalid HDR input");
}
static std::vector<float> row(const dd::Image& im,const dd::Edits& e,int y=0) {
    std::vector<float> result(3*dd::output_size(im,e.geometry).width);
    dd::render_hdr_row(im,e,y,result.data());
    return result;
}
static void near(float actual,float expected) {
    check(std::abs(actual-expected)<.0001f,"unexpected linear HDR sample");
}
static void check_range() {
    dd::Image highlights{4,1,{.18f,.25f,.5f, 1,1,1, 2,2,2, 4,2,.125f}};
    dd::Edits e;
    check(row(highlights,e)==highlights.rgb,"default TIFF32 must keep linear highlights");
    e.hdr=true;
    check(row(highlights,e)==highlights.rgb,"HDR flag changed scene values");
    std::uint16_t sdr[12],preview[12];
    dd::render_row(highlights,{},0,sdr);
    dd::render_row(highlights,e,0,preview);
    check(sdr[3]==65535 && sdr[6]==65535,"unexpected SDR headroom");
    check(preview[0]==sdr[0] && preview[3]<preview[6] && preview[6]<preview[9],"HDR shoulder");
    e.headroom=1;
    auto limited=row(highlights,e);
    near(limited[9],2); near(limited[10],1); near(limited[11],.0625f);
    e.headroom=4; e.exposure=2;
    auto lifted=row(highlights,e);
    near(lifted[0],.72f); near(lifted[6],8); near(lifted[9],16);
    e.exposure=-1;
    near(row(highlights,e)[9],2);
    for(float value:{0.f,4.01f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}) {
        e.headroom=value;
        invalid([&] { row(highlights,e); });
        invalid([&] { dd::render_row(highlights,e,0,preview); });
    }
    invalid([&] { dd::render_hdr_row(highlights,{},0,nullptr); });
    invalid([&] { row(highlights,{},1); });
    invalid([&] { row(dd::Image{1,1,{}},{}); });
    invalid([&] { row(dd::Image{1,1,{NAN,0,1}},{}); });
}

static void check_ramps() {
    dd::Image ramp{1025,1,{}};
    for(int i=0;i<ramp.width;++i) ramp.rgb.insert(ramp.rgb.end(),3,i/64.f);
    std::vector<std::uint16_t> display(ramp.rgb.size());
    dd::Edits e;
    e.hdr=true;
    for(float stops:{1.f,2.f,3.5f,4.f}) for(float high:{-100.f,-15.f,0.f,100.f}) {
        e.headroom=stops; e.highlights=high;
        auto values=row(ramp,e);
        dd::render_row(ramp,e,0,display.data());
        for(int i=0;i<ramp.width;++i) {
            int j=3*i;
            check(values[j]>=0 && values[j]<=std::exp2(stops),"invalid HDR range");
            near(values[j],values[j+1]); near(values[j+1],values[j+2]);
            if(i) {
                check(values[j]>=values[j-3],"HDR gray reversal");
                check(display[j]>=display[j-3],"preview gray reversal");
            }
        }
        if(stops>=2 && high<=0)
            check(values[3*64]<values[3*128] && values[3*128]<values[3*256],"lost over-white detail");
    }
    e={}; e.points[0]={{0,0},{.5f,.5f},{1,1}};
    auto linear=row(ramp,e);
    near(linear[3*128],2); near(linear[3*256],4);
    e.points[0][1].y=.45f;
    auto toned=row(ramp,e);
    check(toned[3*128]>1 && toned[3*128]<linear[3*128],"HDR curve missing");
}

static void check_effects() {
    dd::Image im{15,11,{}};
    for(int y=0;y<im.height;++y) for(int x=0;x<im.width;++x)
        im.rgb.insert(im.rgb.end(),{.04f+x*.1f,.12f+y*.09f,.2f+((x+y)%3)*.08f});
    dd::Edits e; e.hdr=true;
    e.geometry={1};
    near(row(im,e)[0],im.rgb[(im.height-1)*im.width*3]);
    e.geometry.angle=-7; e.geometry.vertical=23; e.geometry.distortion=-12;
    auto base=row(im,e,5);
    e.texture=21; e.clarity=14; e.sharpening=70; e.denoise=22; e.vignette=-15;
    auto detailed=row(im,e,5);
    check(base!=detailed,"missing detail in HDR");
    dd::LocalEdit m; m.a={1,1};m.b={1,0};m.exposure=.7f;
    e.locals.push_back(m);
    auto masked=row(im,e,5);
    check(detailed!=masked,"missing local edits in HDR");
    e.hsl[0].hue=40; e.grades[3]={120,20,0};
    auto graded=row(im,e,5);
    check(graded!=masked,"missing color tools in HDR");
    e.grain=50;
    auto grain=row(im,e,5);
    check(graded!=grain && grain==row(im,e,5),"grain missing or inconsistent");
    int w=dd::output_size(im,e.geometry).width;
    std::vector<std::uint16_t> full(w*3), partial(w*3);
    dd::render_row(im,e,5,full.data());
    for(int x=0;x<w;++x) dd::render_span(im,e,x,5,1,partial.data()+3*x);
    check(full==partial,"HDR preview must be independent of span boundaries");
}

int main() {
    check_range();
    check_ramps();
    check_effects();
}
