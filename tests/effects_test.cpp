#include "image.hpp"

#include <algorithm>
#include <cmath>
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
}
