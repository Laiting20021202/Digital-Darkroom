#include "image.hpp"
#include "detail.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <stdexcept>

namespace {
using RGB=std::array<std::uint16_t,3>;
void check(bool ok,const char* message) { if(!ok) throw std::runtime_error(message); }
RGB sample(const dd::Image& im,const dd::Edits& e,int x,int y) {
    RGB p;
    dd::render_span(im,e,x,y,1,p.data());
    return p;
}

void test_source_effects() {
    dd::Image chart{65,49,{}};
    for(int y=0;y<49;++y) for(int x=0;x<65;++x) {
        float gray=.18f+(x==10 ? .04f : 0)+(x>=29 && x<=35 ? .06f : 0);
        chart.rgb.insert(chart.rgb.end(),3,gray);
    }
    auto level=[&](int x,const dd::Edits& e={}) { return sample(chart,e,x,24)[1]; };
    dd::Edits e;
    for(int sign:{-1,1}) {
        e.texture=75*sign;
        check(sign*(level(10,e)-level(10))>0,"texture direction");
        check(level(32,e)==level(32),"texture leaked across broad plateau");
        e={}; e.clarity=75*sign;
        check(sign*(level(32,e)-level(32))>0,"clarity direction");
        check(level(48,e)==level(48),"contrast changed flat region");
        e={}; e.dehaze=70*sign;
        check(sign*(level(48,e)-level(48))<0,"dehaze direction");
        e={};
    }

    for(bool purple:{true,false}) {
        dd::Image edge{9,9,{}};
        for(int y=0;y<9;++y) for(int x=0;x<9;++x) {
            if(x==4 || x==0)
                edge.rgb.insert(edge.rgb.end(),{purple?.4f:.15f,purple?.15f:.4f,purple?.4f:.15f});
            else edge.rgb.insert(edge.rgb.end(),3,x<4?.075f:.65f);
        }
        e={}; e.defringe=80;
        auto span=[](RGB p) { return std::abs(int(p[0])-p[1]); };
        check(span(sample(edge,e,4,4))<.35*span(sample(edge,{},4,4)),"fringe persists");
        check(sample(edge,e,0,4)==sample(edge,{},0,4),"colored region desaturated");
    }
}

void test_crop_effects() {
    dd::Image gray{101,101,std::vector<float>(101*101*3,.18f)};
    dd::Edits e;
    auto middle=sample(gray,e,50,50);
    e.geometry.right=e.geometry.bottom=.5;
    for(int sign:{-1,1}) {
        e.vignette=80*sign;
        check(sign*(sample(gray,e,50,50)[0]-middle[0])>0,"vignette ignores crop");
        check(sample(gray,e,25,25)==middle,"vignette shifted crop center");
        e.vignette=0; e.shading=80*sign;
        check(sample(gray,e,50,50)==middle,"lens shading shifted optical center");
        check(sign*(sample(gray,e,25,25)[0]-middle[0])>0,"lens shading ignores full frame");
        e.shading=0;
    }
    e.grain=90;
    int lighter=0,darker=0;
    for(int y=0;y<20;++y) for(int x=0;x<25;++x) {
        auto p=sample(gray,e,x,y);
        check(p[0]==p[1] && p[1]==p[2],"colored grain");
        lighter+=p[0]>middle[0]; darker+=p[0]<middle[0];
    }
    check(lighter>175 && darker>175,"grain missing or biased");
}

void test_geometry() {
    dd::Image ramp{81,55,{}};
    for(int y=0;y<55;++y) for(int x=0;x<81;++x)
        ramp.rgb.insert(ramp.rgb.end(),3,.1f+x*.004f+y*.003f);
    dd::Geometry crop;
    crop.left=.25;
    check(dd::output_xy(ramp,crop,0,0)[0]<0,"off-crop handle clamped");
    for(float distortion:{-100.f,0.f,100.f}) {
        dd::Geometry g;
        g.distortion=distortion;
        check(dd::source_xy(ramp,g,40,27)==std::array{40.,27.},"distortion moved image center");
        if(distortion) check(dd::source_xy(ramp,g,12,27)[0]>12,"missing distortion or auto-fit");
        for(double x:{0.,1.,40.,79.5,80.}) for(double y:{0.,27.,53.25,54.}) {
            auto [u,v]=dd::source_xy(ramp,g,x,y);
            auto [ox,oy]=dd::output_xy(ramp,g,u,v);
            check(std::hypot(ox-x,oy-y)<1.e-8,"full frame coordinate round trip");
        }
        g.angle=-13; g.left=.125; g.right=.875;
        for(int turn=0;turn<4;++turn) {
            g=dd::rotate(g,1);
            check(g.distortion==distortion,"rotation lost lens correction");
            dd::Edits e;
            e.geometry=g;
            auto [w,h]=dd::output_size(ramp,g);
            for(int y=0;y<h;y+=3) for(int x=0;x<w;x+=3) {
                auto [u,v]=dd::source_xy(ramp,g,x,y);
                check(u>=0 && u<=80 && v>=0 && v<=54,"invalid source coordinate");
                auto [ox,oy]=dd::output_xy(ramp,g,u,v);
                check(std::hypot(ox-x,oy-y)<1.e-8,"distorted coordinate round trip");
                float l=float(.1+u*.004+v*.003);
                float gray[]{l,l,l};
                RGB expected;
                dd::develop_span(gray,1,{},expected.data());
                check(std::abs(int(expected[0])-sample(ramp,e,x,y)[0])<=2,"off-target sampling");
            }
            e.texture=-47; e.clarity=33; e.dehaze=21; e.shading=50;
            e.defringe=81; e.vignette=-65; e.grain=42;
            dd::LocalEdit layer;
            layer.b={1,1}; layer.exposure=.75f;
            e.locals.push_back(layer);
            std::vector<std::uint16_t> row(w*3),parts(row.size());
            for(int y=0;y<h;++y) {
                dd::render_row(ramp,e,y,row.data());
                for(int x=0;x<w;x+=7)
                    dd::render_span(ramp,e,x,y,std::min(7,w-x),parts.data()+3*x);
                check(row==parts,"effect changes at partial span boundary");
            }
        }
    }
}

void test_tools() {
    dd::Image scene{257,161,{}};
    auto signal=[](float x){return .25f+.17f*std::sin(.34f*x);};
    for(int y=0;y<scene.height;++y) for(int x=0;x<scene.width;++x) {
        scene.rgb.insert(scene.rgb.end(),{signal(128+(x-128)/1.006f),signal(x),signal(128+(x-128)/.996f)});
    }
    dd::Edits e;
    check(dd::analyze_aberration(scene,e),"missing lateral CA");
    check(std::abs(e.ca_red-60)<=5 && std::abs(e.ca_blue+40)<=5,"wrong channel offset");
    auto residual=[&]() {
        std::vector<std::uint16_t> row(scene.width*3);
        dd::render_row(scene,e,80,row.data());
        double error=0;
        for(int x=3;x<scene.width-3;++x)
            error+=std::abs(int(row[x*3])-row[x*3+1])+std::abs(int(row[x*3+2])-row[x*3+1]);
        return error;
    };
    auto corrected=residual();
    e.geometry.optics=false;
    auto uncorrected=residual();
    std::printf("lateral CA, channel-error ratio %.4f\n",corrected/uncorrected);
    check(corrected<.2*uncorrected,"CA remains");
    check(!dd::analyze_aberration({32,32,std::vector<float>(3072,.2f)},e),"CA on featureless scene");
    dd::Image lamp{101,101,std::vector<float>(101*101*3,.03f)};
    for(int y=49;y<=51;++y) for(int x=49;x<=51;++x)
        std::fill_n(lamp.rgb.data()+3*(101*y+x),3,1.f);
    e={};e.glow=75;e.glow_warmth=85;e.glow_radius=100;
    auto halo=sample(lamp,e,53,50);
    check(halo[0]>halo[2] && halo[2]>sample(lamp,{},53,50)[2],"glow direction");
    check(sample(lamp,e,5,5)==sample(lamp,{},5,5),"glow spread");
    e.glow_direction=100;
    check(sample(lamp,e,57,50)[0]>sample(lamp,e,50,57)[0],"glow directionality");
    e={}; e.vignette=-90; e.vig_round=60; e.vig_feather=35; e.vig_mid=20;
    std::fill_n(lamp.rgb.data(),3,1.f);
    auto corner=sample(lamp,e,0,0);
    e.vig_protect=100;
    check(sample(lamp,e,0,0)[0]>corner[0],"highlight protection");
    e.grain=90;e.grain_size=75;e.grain_rough=22;e.process=11;e.glow=22;
    std::vector<std::uint16_t> full(303),parts(303);
    dd::render_row(lamp,e,50,full.data());
    for(int i=0;i<101;++i) dd::render_span(lamp,e,i,50,1,parts.data()+3*i);
    check(full==parts,"grain/halo seam");
}

void test_atmosphere() {
    // Boundary width, texture noise amplification, and neutral-veil removal.
    dd::Image im{257,9,{}};
    for(int y=0;y<im.height;++y) for(int x=0;x<im.width;++x) {
        float value=x<128 ? .08f:.47f;
        im.rgb.insert(im.rgb.end(),3,value);
    }
    dd::Edits e;
    e.clarity=60;
    for(int x=0;x<257;++x) if(x<124 || x>131)
        check(sample(im,e,x,4)==sample(im,{},x,4),"clarity halo outside support");
    for(int i=0;i<im.width*im.height;++i) {
        float v=i%2 ? .302f:.298f;
        std::fill_n(im.rgb.data()+3*i,3,v);
    }
    e={}; e.texture=50;
    auto difference=[&](const dd::Edits& edit){
        return sample(im,edit,81,4)[0]-sample(im,edit,80,4)[0];
    };
    check(difference(e)>difference({}) && difference(e)<2.2*difference({}),"unexpected sky noise boost");
    e={};e.dehaze=70;
    dd::Image veil{1,1,{.52f,.43f,.31f}};
    auto clear=sample(veil,e,0,0),base=sample(veil,{},0,0);
    check(clear[0]-clear[2]>base[0]-base[2] && clear[1]>clear[2],"veil color ordering");
}

void test_raw_detail() {
    dd::Image im{3200,33,{}};
    for(int y=0;y<im.height;++y) for(int x=0;x<im.width;++x) {
        float v=x>=128+y ? .68f : .18f;
        if(x==16) v+=.002f;
        if(x==32 || std::abs(x-50)<=2 || std::abs(x-96)<=4) v+=.025f;
        if(x>=175) v=.24f+.17f*std::erf((x-192+.41f)/(1.4f*std::sqrt(2.f)));
        im.rgb.insert(im.rgb.end(),3,v);
    }
    dd::Edits plain;
    plain.process=11;
    auto raw=plain;
    raw.raw_base=true;
    auto standard=raw;
    standard.raw_standard=true;
    check(sample(im,raw,32,16)==sample(im,plain,32,16),"RAW detail applied without camera data");
    check(sample(im,standard,50,16)==sample(im,plain,50,16),"standard profile on non-RAW");
    im.camera.valid=true;
    for(int i=0;i<3;++i) im.camera.from_rgb[i][i]=im.camera.to_rgb[i][i]=1;
    // Measure scene light before the camera tone curve changes the slope.
    auto level=[&](const dd::Edits& e,int x) {
        RGB out;
        float scene[3];
        dd::render_preview_span(im,e,x,16,1,out.data(),scene,false);
        return scene[1];
    };
    auto ratio=[&](int x) {
        auto amplitude=[&](const dd::Edits& e) {
            return level(e,x)-level(e,0);
        };
        return double(amplitude(raw))/amplitude(plain);
    };
    std::printf("RAW noise %.3f, narrow and broad contrast %.3f %.3f\n",ratio(16),ratio(32),ratio(50));
    check(ratio(16)<1 && ratio(16)>.8,"unexpected RAW noise response");
    check(ratio(32)>1.10 && ratio(32)<1.35 && ratio(50)>1.04,"RAW texture and local contrast");
    for(int x=125;x<165;++x) for(const auto& e:{raw,standard})
        check(level(e,x)==level(plain,x),"RAW halo across a strong diagonal");
    auto width=[&](const dd::Edits& e) {
        float prev=level(e,180),lo=0,hi=0;
        for(int x=181;x<=204;++x) {
            float next=level(e,x);
            if(e.raw_standard) check(next>=prev-1e-6f,"halo in RAW edge transition");
            auto crossing=[&](float target,float& pos) {
                if(prev<target && next>=target) pos=x-1+(target-prev)/(next-prev);
            };
            crossing(.104f,lo);
            crossing(.376f,hi);
            prev=next;
        }
        check(lo>0 && hi>lo,"missing RAW edge");
        return hi-lo;
    };
    std::printf("RAW 10-90%% edge width %.3f -> %.3f px\n",width(raw),width(standard));
    check(width(standard)<.85f*width(raw),"standard RAW did not resolve the soft edge");
    check(level(standard,16)<level(plain,16),"standard RAW amplified flat-field noise");
    check(level(standard,50)>level(raw,50),"standard RAW lost mid-scale relief");
    auto other=standard;
    other.camera_match=true;
    check(level(other,50)==level(raw,50),"standard detail leaked into camera matching");
    other=standard; other.hdr=true;
    check(level(other,50)==level(raw,50),"standard detail leaked into HDR");
    struct Tiles final : dd::TileSource {
        const dd::Image& im;
        explicit Tiles(const dd::Image& image):im(image){}
        void read(int x,int y,int w,int h,float* out) const override {
            for(int j=0;j<h;++j)
                std::copy_n(im.rgb.data()+3*((y+j)*im.width+x),3*w,out+3*j*w);
        }
    };
    dd::Image tiled{im.width,im.height,{}};
    tiled.camera=im.camera;
    tiled.tiles=std::make_shared<Tiles>(im);
    std::vector<std::uint16_t> full(3*im.width),part(full.size());
    auto manual=raw;
    manual.texture=20; manual.clarity=10;
    auto manualStandard=manual;
    manualStandard.raw_standard=true;
    manualStandard.sharpening=10;
    check(level(manualStandard,50)!=level(standard,50),"standard suppressed manual detail");
    for(const auto& e:{raw,standard,plain,manual,manualStandard,standard,raw}) {
        dd::render_row(im,e,16,full.data());
        for(int x=0;x<im.width;x+=17)
            dd::render_span(tiled,e,x,16,std::min(17,im.width-x),part.data()+3*x);
        check(full==part,"RAW detail changed at tile or partial span boundary");
    }
    std::vector<float> oldRow(full.size()),newRow(full.size());
    dd::render_float_row(tiled,raw,16,oldRow.data(),true);
    dd::render_float_row(tiled,standard,16,newRow.data(),true);
    check(newRow==oldRow,"standard RAW detail leaked into floating-point export");
}

void test_dehaze_silhouette() {
    // Blue sky above an island with a flat summit and sloping sides. Check both
    // preview and full-size radii without allocating a full 60 MP photograph.
    for(int width:{1440,9504}) {
        dd::Image im{width,129,{}};
        int mid=width/2;
        const std::array sky{.29f,.45f,.59f},rock{.08f,.25f,.44f};
        im.rgb.reserve(3*width*im.height);
        for(int y=0;y<im.height;++y) for(int x=0;x<width;++x) {
            const auto& color=y<64+std::max(0,std::abs(x-mid)-16) ? sky:rock;
            im.rgb.insert(im.rgb.end(),color.begin(),color.end());
        }
        dd::Edits e;
        e.process=11; e.texture=12; e.dehaze=75; e.vignette=2;
        const auto clear=sample(im,e,mid,16),dark=sample(im,e,mid,112);
        int peak=0;
        for(int y=32;y<96;++y) {
            auto p=sample(im,e,mid,y);
            auto ref=y<64 ? clear:dark;
            for(int k=0;k<3;++k) peak=std::max(peak,std::abs(int(p[k])-ref[k]));
        }
        std::printf("dehaze silhouette width %d, peak edge error %.3f / 255\n",width,peak/257.);
        check(peak<=257,"dehaze introduced a halo across the skyline");
        check(clear[0]+10*257<sample(im,{},mid,16)[0],"dehaze stopped removing the veil");
    }
}

void test_noise() {
    dd::Image im{131,101,{}};
    unsigned seed=12345;
    for(int y=0;y<im.height;++y) for(int x=0;x<im.width;++x) {
        seed=seed*1664525u+1013904223u;
        float noise=(float(seed>>24)/255.f-.5f)*.035f;
        float v=x==66 ? .38f:.04f;
        im.rgb.insert(im.rgb.end(),{v+noise,v,v-noise});
    }
    dd::Edits e;
    e.color_noise=85; e.denoise=60; e.luma_detail=72; e.luma_contrast=25;
    e.color_smooth=82;e.color_detail=58;
    dd::detail::Filter filter(e);
    auto read=[&](int x,int y){return filter.apply(im.rgb.data(),im.width,im.height,x,y);};
    double before=0,after=0;
    for(int y=4;y<97;++y) for(int x=4;x<58;++x) {
        auto c=read(x,y);
        auto p=im.rgb.data()+3*(y*im.width+x);
        before+=std::pow(p[0]-p[2],2);
        after+=std::pow(c[0]-c[2],2);
    }
    std::printf("chroma RMS ratio %.4f, fine-edge contrast ratio %.4f\n",
                std::sqrt(after/before),(read(66,50)[1]-read(65,50)[1])/.34f);
    check(std::sqrt(after/before)<=.75,"insufficient chroma reduction");
    check(read(66,50)[1]-read(65,50)[1]>=.9f*.34f,"fine edge softened");
    auto base=sample(im,e,66,50);
    e.sharpening=35; e.sharpen_detail=85;
    check(sample(im,e,66,50)[1]>base[1],"sharpen detail");
}

void test_boundaries() {
    dd::Image single{1,1,{.2f,.2f,.2f}};
    dd::Edits e;
    e.texture=e.clarity=e.shading=e.vignette=e.defringe=e.geometry.distortion=100;
    check(sample(single,e,0,0)==sample(single,{},0,0),"single pixel shifted");
    for(float* field:{&e.texture,&e.clarity,&e.shading,&e.vignette,&e.defringe,
                      &e.geometry.distortion,&e.dehaze,&e.grain}) {
        for(float bad:{NAN,101.f,field==&e.grain || field==&e.defringe ? -1.f : -101.f}) {
            *field=bad;
            try { sample(single,e,0,0); }
            catch(const std::invalid_argument&) { *field=0; continue; }
            check(false,"invalid setting accepted");
        }
    }
}
} // namespace
int main() {
    test_source_effects();
    test_crop_effects();
    test_geometry();
    test_boundaries();
    test_tools();
    test_noise();
    test_atmosphere();
    test_raw_detail();
    test_dehaze_silhouette();
}
