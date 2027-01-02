#include "Engine/include/Darkroom.h"
#include "image.hpp"
#include "looks.hpp"
#include <cmath>
#include <iostream>
#include <map>
#include <stdexcept>

struct DDPhoto { dd::Image image; }; // Same decoded input as the web codec.

namespace {
void check(bool pass, const char *what) {
    if (!pass) throw std::runtime_error(what);
}
using Fields=std::map<std::string,double>;
double read(void *ctx,const char *key,double fallback) {
    auto& fields=*static_cast<Fields*>(ctx);
    auto it=fields.find(key);
    return it!=fields.end() ? it->second : fallback;
}
void write(void *ctx,const char *key,double value) {
    (*static_cast<Fields*>(ctx))[key]=value;
}
using Recipe=std::unique_ptr<DDRecipe,decltype(&dd_release_recipe)>;
Recipe recipe(Fields values) {
    return Recipe(dd_recipe(&values,read),dd_release_recipe);
}
void checkBands() {
    std::unique_ptr<DDPhoto,decltype(&dd_release_photo)> photo(dd_photo(2,1),dd_release_photo);
    const float src[]={.025f,.25f,.8f,1, .2f,.2f,.2f,1};
    check(dd_load(photo.get(),src,0,1),"load HSL swatches");
    dd::Edits e;
    e.process=11;
    auto r=recipe({});
    auto sample=[&](int i) {
        std::array<float,8> weights{};
        check(dd_band_weights(photo.get(),r.get(),.25+.5*i,.5,weights.data()),"sample HSL weights");
        const auto *rgb=src+4*i;
        check(weights==dd::hue_weights({}, {rgb[0],rgb[1],rgb[2]},e),"HSL differs from desktop");
        return weights;
    };
    auto blue=sample(0);
    check(blue[4]>0 && blue[5]>0 && blue[4]+blue[5]==1,"aqua-blue transition");
    check(sample(1)==std::array<float,8>{},"neutral selects no band");
    r=recipe({{"temperature",35},{"tint",-15},{"look",4}});
    e.temperature=35; e.tint=-15; e.look=dd::Look::portra400;
    check(sample(0)!=blue,"HSL should reflect white balance and profile");
    check(!dd_band_weights(photo.get(),r.get(),.5,.5,nullptr),"reject missing weights");
}

void checkRawWhite() {
    using RGB=std::array<float,3>;
    constexpr int w=15,h=9;
    DDPhoto photo{{w,h,std::vector<float>(w*h*3)}};
    auto& im=photo.image;
    im.camera.valid=true;
    for(int k=0;k<3;++k) im.camera.to_rgb[k][k]=im.camera.from_rgb[k][k]=1;
    const RGB warm{.28f,.22f,.20f},cool{.16f,.24f,.30f},spot{.29f,.24f,.20f};
    auto fill=[&](RGB a,RGB b) {
        for(int i=0;i<w*h;++i)
            std::copy_n((i%w<w/2?a:b).data(),3,im.rgb.data()+3*i);
    };
    auto r=recipe({{"look",4},{"film_print",1},{"raw_base",1},{"temperature",20},{"tint",15}});
    Fields patch;
    auto pick=[&](double x=.5,double y=.5) {
        patch.clear();
        return dd_adjust(&photo,r.get(),"sample",100,x,y,&patch,write);
    };
    auto matches=[&](RGB color) {
        dd::Edits e;
        e.process=11;
        return dd::white_balance(im,color,e) && patch==Fields{{"temperature",e.temperature},{"tint",e.tint}};
    };
    fill(warm,warm);
    std::copy_n(spot.data(),3,im.rgb.data()+3*(w*h/2));
    check(pick() && matches(warm),"RAW WB follows a single noisy pixel or changes film settings");
    float sample[3];
    check(dd_sample(&photo,.5,.5,sample) && std::equal(spot.begin(),spot.end(),sample),"mask swatch was averaged");
    im.camera.valid=false;
    check(pick() && matches(spot),"ordinary image lost single-pixel WB");
    im.camera.valid=true;
    fill(warm,cool);
    check(!pick() && patch.empty(),"mixed illuminants accepted");
    r=recipe({{"flip_x",1}});
    check(pick(0,0) && matches(cool) && pick(1,1) && matches(warm),"flipped RAW corner WB");
    for(float level:{.004f,1.f}) {
        RGB gray{level,level,level};
        fill(gray,gray);
        check(!pick() && patch.empty(),"dark or saturated RAW WB accepted");
    }
    fill(warm,warm);
    im.camera.white[0]=.282f;
    check(!pick() && patch.empty(),"camera-channel clipping missed");
}
void checkRender(const DDPhoto *photo, const DDRecipe *settings, const dd::Image& image, const dd::Edits& e) {
    auto s=dd::output_size(image,e.geometry);
    int w=0,h=0;
    check(dd_size(photo,settings,&w,&h) && w==s.width && h==s.height,"geometry");
    std::vector<uint8_t> preview(w*h*4);
    check(dd_preview(photo,settings,0,h,preview.data()),"preview");
    check(!dd_preview(photo,settings,1,h,preview.data()),"reject excessive rows");
    const int left=w/3, top=h/3, rw=w-left, rh=h-top;
    std::vector<uint8_t> region(rw*rh*4);
    check(dd_preview_region(photo,settings,left,top,rw,rh,region.data()),"zoom region");
    check(!dd_preview_region(photo,settings,left+1,top,rw,rh,region.data()),"reject excessive columns");
    for (int j=0;j<rh;++j)
        check(std::equal(region.data()+4*rw*j,region.data()+4*rw*(j+1),
                         preview.data()+4*(w*(top+j)+left)),"zoom differs from full frame");
    std::vector<uint16_t> srgb(3*w);
    std::vector<float> linear(3*w),rgba(4*w);
    std::vector<uint8_t> encoded(3*w);
    for (int y=0;y<h;++y) {
        dd::render_row(image,e,y,srgb.data());
        dd::render_float_row(image,e,y,linear.data(),false);
        check(dd_rows(photo,settings,y,1,0,rgba.data()),"linear rows");
        check(dd_encode(rgba.data(),w,0,1,8,encoded.data()),"sRGB transfer");
        for (int x=0;x<w;++x) {
            check(preview[4*(w*y+x)+3]==255 && rgba[4*x+3]==1,"opacity");
            for (int c=0;c<3;++c) {
                int expected=(srgb[3*x+c]+128)/257;
                check(preview[4*(w*y+x)+c]==expected,"8-bit preview differs from desktop");
                check(rgba[4*x+c]==linear[3*x+c],"linear export differs from desktop");
                check(std::abs(encoded[3*x+c]-expected)<=1,"preview/export mismatch");
            }
        }
    }
}
} // namespace

int main() {
    checkBands();
    checkRawWhite();
    constexpr int w=48,h=36;
    check(!dd_photo(0,h) && !dd_photo(12001,10000),"reject invalid dimensions");
    std::unique_ptr<DDPhoto,decltype(&dd_release_photo)> photo(dd_photo(w,h),dd_release_photo);
    auto *p=photo.get();
    dd::Image image{w,h,std::vector<float>(w*h*3)};
    std::vector<float> src(w*h*4);
    for (int j=0;j<w*h;++j) {
        src[4*j]=float(j%w)/(w-1);
        src[4*j+1]=float(j/w)/(h-1);
        src[4*j+2]=float(j%7)/6;
        src[4*j+3]=1;
        std::copy_n(&src[4*j],3,&image.rgb[3*j]);
    }
    check(dd_load(p,src.data(),0,10) && dd_load(p,src.data()+40*w,10,h-10),"decode strips");
    check(!dd_load(p,src.data(),-1,1) && !dd_load(p,src.data(),0,h+1),"input bounds");
    // The swatch picked on a downsized preview may differ from the original
    // pixel at the same location. Full-size export must retain that swatch.
    float sampled[3];
    check(dd_sample(p,.75,.5,sampled) && !dd_sample(p,-1,0,sampled),"source sampling");
    for (int kind : {5,6}) {
        Fields range{{"kind",kind},{"x",0},{"y",0},{"exposure",1},{"range",.1},
                     {"sample.0",sampled[0]},{"sample.1",sampled[1]},{"sample.2",sampled[2]}};
        auto selected=recipe({});
        check(dd_mask(p,selected.get(),0,&range,read,nullptr,0),"restore sampled mask");
        dd::Edits reference;
        reference.process=11;
        auto& mask=reference.locals.emplace_back();
        mask.kind=dd::LocalKind(kind); mask.exposure=1; mask.range=.1f;
        mask.sample={sampled[0],sampled[1],sampled[2]};
        checkRender(p,selected.get(),image,reference);
    }
    check(!recipe({{"look",23}}) && !recipe({{"film_ev",2.1}}) &&
          !recipe({{"exposure",NAN}}) && !recipe({{"splits.1",90}}),"reject invalid settings");
    dd::Edits e;
    e.process=11;
    for (int look=0;look<=dd::last_look;look++) {
        auto r=recipe({{"look",look}});
        e.look=dd::Look(look);
        checkRender(p,r.get(),image,e);
    }
    Fields values{{"look",4},{"exposure",.5},{"film_print",1},{"film_stock",1},{"film_paper",0},
                  {"film_ev",.75},{"paper_ev",-.25},{"film_grain",70},{"film_halo",50},
                  {"left",.125},{"turns",1},{"angle",3},{"flip_x",1},{"texture",15},
                  {"parametric.0",-25},{"hsl.4.hue",40},{"grades.2.hue",28},{"grades.2.saturation",14}};
    auto r=recipe(values);
    e.look=dd::Look::portra400; e.exposure=.5f; e.film_print=true; e.film_stock=1; e.film_paper=0;
    e.film_ev=.75f; e.paper_ev=-.25f; e.film_grain=70; e.film_halo=50;
    e.geometry.left=.125; e.geometry.turns=1; e.geometry.angle=3; e.geometry.flip_x=true;
    dd::Image original;
    original.width=9503; original.height=6335;
    auto native=dd::output_size(original,e.geometry);
    int nw=0,nh=0;
    check(dd_native_size(original.width,original.height,r.get(),&nw,&nh) &&
          nw==native.width && nh==native.height,"native rotated crop differs from desktop");
    check(!dd_native_size(0,10,r.get(),&nw,&nh) && !dd_native_size(12001,10000,r.get(),&nw,&nh),
          "reject invalid native dimensions");
    e.texture=15; e.parametric[0]=-25; e.hsl[4].hue=40; e.grades[2]={28,14,0};
    float xy[]={0,0,.25f,.4f,1,1};
    check(!dd_curve(r.get(),1,xy,2) && dd_curve(r.get(),1,xy,3),"free curve");
    e.points[1]={{0,0},{.25f,.4f},{1,1}};
    Fields brush{{"kind",2},{"x",.3},{"y",.3},{"exposure",1},{"radius",.16}};
    float path[]={.3f,.3f,.7f,.7f};
    check(!dd_mask(p,r.get(),1,&brush,read,path,2) && dd_mask(p,r.get(),0,&brush,read,path,2),"brush");
    Fields subtract{{"kind",1},{"x",.5},{"y",.5},{"bx",.7},{"by",.7},{"subtract",1}};
    check(dd_mask(p,r.get(),1,&subtract,read,nullptr,0),"subtract");
    auto& m=e.locals.emplace_back();
    m.kind=dd::LocalKind::brush; m.a={.3f,.3f}; m.radius=.16f; m.exposure=1;
    m.path={m.a,{.7f,.7f}};
    auto& part=m.parts.emplace_back();
    part.kind=dd::LocalKind::radial; part.a={.5f,.5f}; part.b={.7f,.7f}; part.subtract=true;
    checkRender(p,r.get(),image,e);
    double x=0,y=0,u=0,v=0;
    check(dd_position(p,r.get(),0,.65,.45,&x,&y) && dd_position(p,r.get(),1,x,y,&u,&v) &&
          std::abs(u-.65)<1e-8 && std::abs(v-.45)<1e-8,"coordinate round trip");
    Fields changes;
    check(dd_adjust(p,r.get(),"style1",80,0,0,&changes,write),"style");
    auto expected=dd::styled(e,1,80);
    check(changes.at("hsl.3.hue")==expected.hsl[3].hue && changes.at("contrast")==expected.contrast &&
          !changes.count("film_print") && !changes.count("exposure"),"style changed unrelated fields");
    auto neutral=recipe({});
    check(dd_adjust(p,neutral.get(),"auto",100,0,0,&changes,write),"automatic");
    dd::Edits target;
    target.process=11;
    check(dd::auto_light_color(image,target) && changes.at("exposure")==target.exposure,"auto target");
    check(dd_guide(neutral.get(),.1,.1,.1,.9) && dd_guide(neutral.get(),.9,.1,.9,.9) &&
          dd_adjust(p,neutral.get(),"guided",100,0,0,&changes,write),"guides");
    float red[]={1,0,0,1},rgb[3];
    check(dd_encode(red,1,1,1,32,rgb) && std::abs(rgb[0]-.822462)<1e-5 &&
          std::abs(rgb[1]-.033194)<1e-5 && std::abs(rgb[2]-.017083)<1e-5,"Display P3 red");
    uint16_t adobe[3];
    check(dd_encode(red,1,2,1,16,adobe) &&
          std::abs(adobe[0]-65535*std::pow(.715125607,256./563.))<1 &&
          adobe[1]==0 && adobe[2]==0,"Adobe RGB red");
    // The blue component falls just outside the target gamut after the
    // inverse matrix. Numerical noise must not turn pure yellow into pastel.
    for(int space : {1,2}) {
        float yellow[]={1,1,1.f-1.00000024f/(space==1?.910519929f:.958838052f),1};
        check(dd_encode(yellow,1,space,1,32,rgb) && rgb[0]==1 && rgb[1]==1 && rgb[2]==0,
              "matrix roundoff must not engage gamut compression");
        yellow[2]-=.03f;
        check(dd_encode(yellow,1,space,1,32,rgb) && rgb[0]<1 && rgb[2]>0,
              "real out-of-gamut yellow still needs compression");
    }
    float hdr[]={4,4,4,1};
    check(dd_encode(hdr,1,2,4,32,rgb) && rgb[0]==4 && rgb[1]==4 && rgb[2]==4,"floating HDR");
    check(!dd_encode(hdr,1,3,1,8,rgb) && !dd_encode(hdr,1,0,1,12,rgb),"reject unknown encoding");
    std::cout<<"iPad native bridge matches the shared renderer\n";
}
