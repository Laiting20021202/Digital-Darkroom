#include "image.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

using RGB=std::array<std::uint16_t,3>;

static void require(bool ok,const char* what) {
    if(!ok) throw std::runtime_error(what);
}

static RGB at(const dd::Image& image,const dd::Edits& e,int x,int y) {
    RGB color;
    dd::render_span(image,e,x,y,1,color.data());
    return color;
}

static dd::Point center(int x,int y,int w,int h) {
    return {(x+.5f)/w,(y+.5f)/h};
}

static void weights() {
    dd::LocalEdit m;
    m.a={.2f,.5f}; m.b={.8f,.5f}; m.feather=1;
    auto sample=[&](float x,float y) { return dd::mask_weight(m,{x,y},200,100); };
    require(sample(.1f,.6f)==1 && sample(.9f,.5f)==0,"linear ends");
    require(std::abs(sample(.5f,.2f)-.5f)<1e-5f,"linear midpoint");
    m.opacity=.3f; m.invert=true;
    require(sample(.9f,.5f)==.3f && sample(.1f,.5f)==0,"inverted opacity");
    m.enabled=false;
    require(sample(.9f,.5f)==0,"disabled mask");
    m={}; m.kind=dd::LocalKind::radial; m.a={.5f,.5f}; m.b={.75f,.9f};
    require(sample(.5f,.5f)==1 && sample(.75f,.5f)==0,"ellipse");
    require(std::abs(sample(.6875f,.5f)-.5f)<1e-5f,"feathered edge");
    m.b=m.a; m.invert=true;
    require(sample(.1f,.3f)==0,"empty ellipse");
    m={}; m.kind=dd::LocalKind::brush; m.radius=.1f; m.feather=0;
    m.path={{.1f,.2f},{.7f,.2f},{.7f,.9f}};
    require(sample(.4f,.29f)==1 && sample(.4f,.31f)==0,"continuous brush");
    require(sample(.74f,.65f)==1 && sample(.76f,.65f)==0,"isotropic brush on a wide photo");
    m.opacity=.5f;
    m.path.insert(m.path.end(),{{.7f,.9f},{.7f,.2f},{.1f,.2f}});
    require(sample(.4f,.2f)==.5f,"crossing stroke must not accumulate");
    m.invert=true;
    require(sample(.4f,.2f)==0 && sample(.4f,.6f)==.5f,"inverted brush");
    m.kind=dd::LocalKind::clone; m.a={.5f,.5f};
    require(sample(.5f,.5f)==.5f && sample(.7f,.5f)==0,"repairs ignore inversion");
}

static void render_masks() {
    dd::Image im{41,29,std::vector<float>(41*29*3,.18f)};
    dd::Edits e;
    dd::LocalEdit m;
    m.kind=dd::LocalKind::brush; m.radius=.11f;
    m.a=center(10,8,41,29); m.exposure=1;
    e.locals.push_back(m);
    require(at(im,e,10,8)==at(im,{.exposure=1},10,8),"local exposure");
    require(at(im,e,30,10)==at(im,{},30,10),"unaffected background");
    e.locals[0].opacity=.5f;
    dd::Image blend{1,1,{.27f,.27f,.27f}};
    require(at(im,e,10,8)==at(blend,{},0,0),"linear blend");
    e.locals[0].enabled=false;
    require(at(im,e,10,8)==at(im,{},10,8),"disabled layer");
    e.locals={m,m};
    require(at(im,e,10,8)==at(im,{.exposure=2},10,8),"stacked layers");
    auto expected=at(im,e,10,8);
    e.geometry={1};
    require(at(im,e,20,10)==expected,"rotation follows the subject");
    e.geometry={0,0,5./41,4./29,.90,.80};
    require(at(im,e,5,4)==expected,"crop follows the subject");
    e.geometry={3,-8.5f,.05,.06,.98,.92};
    e.locals={m};
    auto [w,h]=dd::output_size(im,e.geometry);
    std::vector<std::uint16_t> row(3*w);
    for(int y=0;y<h;++y) {
        dd::render_row(im,e,y,row.data());
        for(int x=0;x<w;++x) {
            auto [u,v]=dd::source_xy(im,e.geometry,x,y);
            float a=dd::mask_weight(m,{float((u+.5)/im.width),float((v+.5)/im.height)},im.width,im.height);
            float f=.18f*(1+a);
            dd::Image patch{1,1,{f,f,f}};
            require(std::abs(int(at(patch,{},0,0)[0])-row[x*3])<=1,"straightened mask location");
        }
    }
    e.geometry={}; e.locals={m};
    auto& brush=e.locals.front();
    for(int i=0;i<512;++i)
        brush.path.push_back({i/511.f,.5f+.3f*std::sin(i*.03f)});
    for(int y=0;y<im.height;++y) {
        std::vector<std::uint16_t> scan(im.width*3);
        dd::render_row(im,e,y,scan.data());
        for(int x=0;x<im.width;++x) {
            float weight=dd::mask_weight(brush,center(x,y,im.width,im.height),im.width,im.height);
            float f=.18f*(1+weight);
            dd::Image patch{1,1,{f,f,f}};
            require(std::abs(int(at(patch,{},0,0)[0])-scan[x*3])<=1,"brush segment groups");
        }
    }
    brush.path.push_back({0,0});
    try { at(im,e,0,0); require(false,"oversize brush"); } catch(const std::invalid_argument&) {}
    e.locals.assign(33,m);
    try { at(im,e,0,0); require(false,"oversize layer stack"); } catch(const std::invalid_argument&) {}
}

static void repairs() {
    dd::Image im{32,16,{}};
    for(int y=0;y<16;++y) for(int x=0;x<32;++x) {
        float value=x<16?.20f:.50f;
        if(x==8 && y==8) value+=.05f;
        if(x==24 && y==8) value=.01f;
        im.rgb.insert(im.rgb.end(),3,value);
    }
    dd::LocalEdit m;
    m.kind=dd::LocalKind::clone; m.radius=.25f; m.feather=.5f;
    m.source=center(8,8,32,16); m.a=center(24,8,32,16);
    dd::Edits e; e.locals={m};
    require(at(im,e,24,8)==at(im,{},8,8),"clone source");
    require(at(im,e,25,8)==at(im,{},9,8),"clone offset");
    require(at(im,e,8,8)==at(im,{},8,8),"source remains unchanged");
    e.locals[0].kind=dd::LocalKind::heal;
    dd::Image patch{1,1,{.55f,.55f,.55f}};
    require(std::abs(int(at(im,e,24,8)[0])-at(patch,{},0,0)[0])<=1,"repair keeps texture, matches surroundings");
    require(at(im,e,25,8)==at(im,{},25,8),"repair flat surround");
    e.locals[0].source=center(0,0,32,16);
    require(at(im,e,23,8)==at(im,{},23,8),"missing source skipped");
    e.locals={m}; e.geometry={1};
    require(at(im,e,7,24)==at(im,{},8,8),"rotated clone");
}

int main() {
    weights();
    render_masks();
    repairs();
}
