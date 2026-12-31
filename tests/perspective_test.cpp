#include "image.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace {
void check(bool ok, const char* what) {
    if (!ok) throw std::runtime_error(what);
}
void verify(const dd::Image& im, dd::Geometry g) {
    const auto [w,h]=dd::output_size(im,g);
    const auto rotated=dd::rotate(g,1);
    const auto size=dd::output_size(im,rotated);
    check(size.width==h && size.height==w,"quarter-turn dimensions");
    dd::Edits e;
    e.geometry=g;
    std::vector<std::uint16_t> row(w*3), span(w*3);
    for (int y : {0,h/2,h-1}) {
        dd::render_row(im,e,y,row.data());
        check(*std::min_element(row.begin(),row.end())==65535,"empty border");
        int start=w/3;
        dd::render_span(im,e,start,y,w-start,span.data());
        check(std::equal(row.begin()+start*3,row.end(),span.begin()),"viewport differs");
        for (double x : {0.,.33*(w-1),.5*(w-1),double(w-1)}) {
            auto [sx,sy]=dd::source_xy(im,g,x,y);
            auto [ox,oy]=dd::output_xy(im,g,sx,sy);
            check(std::hypot(ox-x,oy-y)<1e-7,"projected mask round trip");
            auto [u,v]=dd::source_xy(im,rotated,h-1-y,x);
            check(std::hypot(u-sx,v-sy)<1e-7,"rotated perspective");
        }
    }
}
}

int main() {
    dd::Image im{97,66,std::vector<float>(97*66*3,1)};
    for (int turn=0;turn<4;++turn)
        for (float angle : {-45.f,0.f,11.f})
            for (float d : {-100.f,0.f,100.f})
                for (float v : {-100.f,100.f})
                    for (float h : {-100.f,100.f})
                        for (float a : {-100.f,0.f,100.f}) {
                            dd::Geometry g{turn,angle,0,0,1,1,d,v,h,a};
                            verify(im,g);
                            g.left=.2; g.top=.1; g.bottom=.8;
                            verify(im,g);
                        }

    for (float sign : {-1.f,1.f}) {
        dd::Geometry g;
        g.vertical=sign*100;
        auto top=dd::source_xy(im,g,96,0), bottom=dd::source_xy(im,g,96,65);
        check(sign*(top[0]-bottom[0])>1,"vertical keystone direction");
        g={}; g.horizontal=sign*100;
        auto left=dd::source_xy(im,g,0,65), right=dd::source_xy(im,g,96,65);
        check(sign*(left[1]-right[1])>1,"horizontal keystone direction");
        g={}; g.aspect=sign*100;
        auto [x,y]=dd::source_xy(im,g,96,65);
        check(sign>0 ? x<96 && y==65 : x==96 && y<65,"aspect axis");
    }
    for (auto field : {&dd::Geometry::vertical,&dd::Geometry::horizontal,&dd::Geometry::aspect}) {
        for (float v : {101.f,-101.f,std::numeric_limits<float>::quiet_NaN()}) {
            dd::Geometry g;
            g.*field=v;
            try { dd::output_size(im,g); return 1; }
            catch(const std::invalid_argument&) {}
        }
    }
    // Nonuniform source exercises actual interpolation and local edits.
    for (int i=0;i<97*66*3;++i) im.rgb[i]=(i%127)*.005f;
    dd::Edits e;
    e.geometry={1,7,.05,.12,.83,.9,20,54,-60,77};
    auto [w,h]=dd::output_size(im,e.geometry);
    auto [u,v]=dd::source_xy(im,e.geometry,w/2,h/2);
    dd::LocalEdit mask;
    mask.kind=dd::LocalKind::brush;
    mask.path={{float((u+.5)/im.width),float((v+.5)/im.height)}};
    mask.exposure=1;
    std::vector<std::uint16_t> row(w*3), local(w*3), span(w*3);
    dd::render_row(im,e,h/2,row.data());
    e.locals.push_back(mask);
    dd::render_row(im,e,h/2,local.data());
    check(local[3*(w/2)]>row[3*(w/2)],"mask displaced");
    dd::render_span(im,e,3,h/2,w-3,span.data());
    check(std::equal(local.begin()+9,local.end(),span.begin()),"local viewport differs");
}
