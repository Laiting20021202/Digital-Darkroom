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

static void grouped_masks() {
    dd::LocalEdit brush;
    brush.kind=dd::LocalKind::brush;
    brush.radius=.12f; brush.flow=.5f; brush.feather=0;
    brush.path={{.2f,.5f},{.8f,.5f}};
    brush.parts.push_back(brush);
    auto weight=[&](dd::Point p){return dd::mask_weight(brush,p,100,100);};
    require(weight({.5f,.5f})==.75f,"flow accumulates only across independent strokes");
    auto eraser=brush.parts.back();
    eraser.flow=1; eraser.subtract=true; eraser.path={{.5f,.5f}};
    brush.parts.push_back(eraser);
    require(!weight({.5f,.5f}) && weight({.35f,.5f})==.75f,"subtract a stroke");
    brush.invert=true;
    require(weight({.5f,.5f})==1 && weight({.35f,.5f})==.25f,"invert composed result");
    brush.parts.resize(dd::LocalEdit::part_limit+1);
    try { weight({0,0}); require(false,"too many components"); } catch(const std::invalid_argument&) {}

    dd::LocalEdit ellipse; ellipse.kind=dd::LocalKind::radial;
    ellipse.a={.5f,.5f}; ellipse.b={.8f,.6f}; ellipse.feather=0; ellipse.angle=90;
    require(dd::mask_weight(ellipse,{.5f,.7f},100,100)==1 &&
            dd::mask_weight(ellipse,{.7f,.5f},100,100)==0,"radial rotation");
    dd::Image im{36,24,std::vector<float>(36*24*3,.18f)};
    for(int y=0;y<24;++y) for(int x=18;x<36;++x) im.rgb[(y*36+x)*3]=.66f;
    dd::LocalEdit range;
    range.kind=dd::LocalKind::color; range.sample={.18f,.18f,.18f}; range.range=.06f; range.exposure=1;
    dd::Edits e; e.locals={range,range};
    require(at(im,e,6,8)==at(im,{.exposure=2},6,8) && at(im,e,25,8)==at(im,{},25,8),"color selection");
    range.kind=dd::LocalKind::luminance; e.locals={range,range};
    require(at(im,e,6,8)==at(im,{.exposure=2},6,8) && at(im,e,25,8)==at(im,{},25,8),"luminance selection does not feed back");
    dd::LocalEdit patch;
    patch.kind=dd::LocalKind::clone; patch.radius=.1f;
    patch.source=center(5,4,36,24); patch.a=center(24,4,36,24);
    patch.path={patch.a,center(24,19,36,24)};
    e.locals={patch};
    require(at(im,e,24,14)==at(im,{},5,14),"clone covers arbitrary path");
    e.geometry.turns=1; e.geometry.horizontal=31; e.geometry.vertical=-27;
    e.geometry.angle=4; e.geometry.left=.13; e.geometry.top=.17;
    range.texture=34; range.clarity=-20; range.hue=42; range.highlights=18;
    range.whites=-45;range.noise=30; range.moire=22; range.fringe=10; range.sharpness=35;
    e.locals.push_back(range);
    auto size=dd::output_size(im,e.geometry);
    std::vector<std::uint16_t> pixels(size.width*3);
    for(int y=0;y<size.height;++y) {
        dd::render_row(im,e,y,pixels.data());
        for(int x=0;x<size.width;++x) {
            auto sample=at(im,e,x,y);
            require(std::equal(sample.begin(),sample.end(),pixels.begin()+x*3),"local edits span continuity");
        }
    }
}

int main() {
    grouped_masks();
    weights();
    render_masks();
    repairs();
}
