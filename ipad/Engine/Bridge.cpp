#include "include/Darkroom.h"
#include "image.hpp"
#include "looks.hpp"
#include "source.hpp"
#include "tone.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <stdexcept>
#include <string_view>
#include <type_traits>

#ifndef __EMSCRIPTEN__
// Apple has already demosaiced and oriented the input. The shared renderer
// links this sensor-tile path, but a decoded DDPhoto never has an Image::raw.
void dd::read_raw_block(const Image&, bool, int, int, int, int, float*, bool) {
    throw std::logic_error("Unexpected sensor tile in a decoded image");
}

#endif

struct DDPhoto { dd::Image image; };
struct DDRecipe { dd::Edits edits; std::vector<dd::Guide> guides; };

namespace {
template<class F> int checked(F f) noexcept {
    try { f(); return 1; }
    catch (...) { return 0; } // No C++ exceptions across the Swift ABI.
}

void require(bool valid) {
    if (!valid) throw std::invalid_argument("Invalid darkroom input");
}

struct Reader {
    void *context;
    DDRead read;
    template<class T> void operator()(const std::string& key, T& value, double lo, double hi) const {
        double number = read(context, key.c_str(), static_cast<double>(value));
        require(number >= lo && number <= hi);
        if constexpr (std::is_integral_v<T> || std::is_enum_v<T>)
            require(number == std::trunc(number));
        value = static_cast<T>(number);
    }
};

// Keep a single enumeration for applying Swift values and returning adjustments.
// Sparse dictionaries deliberately inherit the engine defaults.
template<class Visit> void fields(dd::Edits& e, Visit visit) {
#define FIELD(name, lo, hi) visit(#name, e.name, lo, hi)
    FIELD(process,11,11); FIELD(modern,1,1); FIELD(v3,1,1);
    FIELD(film_print,0,1); FIELD(film_stock,0,1); FIELD(film_paper,0,1);
    FIELD(film_ev,-2,2); FIELD(paper_ev,-1,1); FIELD(film_grain,0,100); FIELD(film_halo,0,100);
    FIELD(exposure,-5,5); FIELD(contrast,-100,100); FIELD(highlights,-100,100);
    FIELD(shadows,-100,100); FIELD(whites,-100,100); FIELD(blacks,-100,100);
    FIELD(temperature,-100,100); FIELD(tint,-100,100); FIELD(vibrance,-100,100);
    FIELD(saturation,-100,100); FIELD(monochrome,0,1); FIELD(blend,0,100);
    FIELD(balance,-100,100); FIELD(color_noise,0,100); FIELD(denoise,0,100);
    FIELD(sharpening,0,100); FIELD(radius,.5,3); FIELD(masking,0,100);
    FIELD(texture,-100,100); FIELD(clarity,-100,100); FIELD(dehaze,-100,100);
    FIELD(vignette,-100,100); FIELD(grain,0,100); FIELD(defringe,0,100);
    FIELD(shading,-100,100); FIELD(hdr,0,1); FIELD(headroom,1,4);
    FIELD(look,0,dd::last_look); FIELD(look_amount,0,200); FIELD(recover,0,1);
    FIELD(raw_base,0,1); FIELD(camera_match,0,1); FIELD(highlight_curve,0,1); FIELD(raw_standard,0,1);
    FIELD(sharpen_detail,0,100); FIELD(luma_detail,0,100); FIELD(luma_contrast,0,100);
    FIELD(color_detail,0,100); FIELD(color_smooth,0,100); FIELD(vig_mid,0,100);
    FIELD(vig_round,-100,100); FIELD(vig_feather,0,100); FIELD(vig_protect,0,100);
    FIELD(grain_size,0,100); FIELD(grain_rough,0,100); FIELD(glow,0,100);
    FIELD(glow_threshold,0,100); FIELD(glow_radius,0,100); FIELD(glow_warmth,-100,100);
    FIELD(glow_direction,-100,100); FIELD(ca_red,-100,100); FIELD(ca_blue,-100,100);
#undef FIELD
#define GEO(name, lo, hi) visit(#name, e.geometry.name, lo, hi)
    GEO(turns,0,3); GEO(angle,-45,45); GEO(left,0,1); GEO(top,0,1); GEO(right,0,1);
    GEO(bottom,0,1); GEO(distortion,-100,100); GEO(vertical,-100,100);
    GEO(horizontal,-100,100); GEO(aspect,-100,100); GEO(scale,50,200);
    GEO(shift_x,-100,100); GEO(shift_y,-100,100); GEO(flip_x,0,1);
    GEO(flip_y,0,1); GEO(constrain,0,1); GEO(optics,0,1);
#undef GEO
    for (size_t i=0; i<e.hsl.size(); ++i) {
        auto k = "hsl."+std::to_string(i)+".";
        visit(k+"hue",e.hsl[i].hue,-100,100);
        visit(k+"saturation",e.hsl[i].saturation,-100,100);
        visit(k+"luminance",e.hsl[i].luminance,-100,100);
    }
    for (size_t i=0; i<e.grades.size(); ++i) {
        auto k = "grades."+std::to_string(i)+".";
        visit(k+"hue",e.grades[i].hue,0,360);
        visit(k+"saturation",e.grades[i].saturation,0,100);
        visit(k+"luminance",e.grades[i].luminance,-100,100);
        visit("parametric."+std::to_string(i),e.parametric[i],-100,100);
        for (size_t j=0; j<e.curves[i].size(); ++j)
            visit("curves."+std::to_string(i)+"."+std::to_string(j),e.curves[i][j],0,1);
    }
    for (size_t i=0; i<e.splits.size(); ++i)
        visit("splits."+std::to_string(i),e.splits[i],1,99);
}

dd::Points points(const float *xy, int count, int limit) {
    require(count>=0 && count<=limit && (!count || xy));
    dd::Points result;
    result.reserve(count);
    for (int i=0; i<count; ++i,xy+=2) {
        require(xy[0]>=0 && xy[0]<=1 && xy[1]>=0 && xy[1]<=1);
        result.push_back({xy[0],xy[1]});
    }
    return result;
}

std::array<float,3> sample(const dd::Image& image, double u, double v) {
    require(u>=0 && u<=1 && v>=0 && v<=1);
    int x=std::min(image.width-1,int(u*image.width));
    int y=std::min(image.height-1,int(v*image.height));
#ifdef __EMSCRIPTEN__
    if (image.tiles) {
        std::array<float,3> color;
        image.tiles->read(x,y,1,1,color.data());
        return color;
    }
    if (image.raw) return dd::sample_linear(image,x,y,true);
#endif
    auto p=&image.rgb[3*(y*image.width+x)];
    return {p[0],p[1],p[2]};
}

void sampleWhite(const dd::Image& image,double u,double v,dd::Edits& e) {
    if(!image.raw && !image.camera.valid) {
        require(dd::white_balance(image,sample(image,u,v),e));
        return;
    }
    require(u>=0 && u<=1 && v>=0 && v<=1);
    int x=std::min(image.width-1,int(u*image.width));
    int y=std::min(image.height-1,int(v*image.height));
    int left=std::max(0,x-3),top=std::max(0,y-3);
    int w=std::min(image.width,x+4)-left,h=std::min(image.height,y+4)-top;
    // Read one native patch. Reconstructed highlights are not WB references.
    std::array<float,49*3> patch;
    if(image.raw) dd::read_raw_block(image,e.v3,left,top,w,h,patch.data(),false);
    else if(image.tiles) image.tiles->read(left,top,w,h,patch.data());
    else for(int j=0;j<h;++j)
        std::copy_n(image.rgb.data()+3*((top+j)*image.width+left),3*w,patch.data()+3*j*w);

    // Solve in camera space before aggregating. A bright or faulty pixel
    // must not dominate the chromaticity of the touched area.
    std::array<float,49> temperature,tint,light;
    int n=0;
    dd::Edits probe;
    probe.process=e.process;
    for(int i=0;i<w*h;++i) {
        auto p=patch.data()+3*i;
        float level=dd::tone::RGB{p[0],p[1],p[2]}.luma();
        if(!(level>.008f) || !dd::white_balance(image,{p[0],p[1],p[2]},probe)) continue;
        temperature[n]=probe.temperature;
        tint[n]=probe.tint;
        light[n++]=std::log2(level);
    }
    require(n*10>=9*w*h);
    auto median=[&](auto& values,float maxSpread) {
        std::sort(values.begin(),values.begin()+n);
        int trim=n/10;
        require(values[n-1-trim]-values[trim]<=maxSpread);
        return .5f*(values[(n-1)/2]+values[n/2]);
    };
    // Ignore isolated outliers but reject edges and two distinct illuminants.
    median(light,.65f);
    e.temperature=median(temperature,18);
    e.tint=median(tint,18);
}

std::array<double,2> position(const dd::Image& im,const dd::Geometry& g,bool toOutput,
                              double u,double v) {
    auto s=dd::output_size(im,g);
    if (toOutput) {
        auto p=dd::output_xy(im,g,u*im.width-.5,v*im.height-.5);
        return {(p[0]+.5)/s.width,(p[1]+.5)/s.height};
    }
    auto p=dd::source_xy(im,g,u*s.width-.5,v*s.height-.5);
    return {(p[0]+.5)/im.width,(p[1]+.5)/im.height};
}

bool validRows(int start,int count,int height) {
    return start>=0 && count>0 && start<=height-count;
}
} // namespace

DDPhoto *dd_photo(int w,int h) {
    if (w<1 || h<1 || w>120000000/h) return nullptr;
    try {
        auto p=std::make_unique<DDPhoto>();
        p->image.width=w; p->image.height=h;
        p->image.rgb.resize(size_t(w)*h*3);
        return p.release();
    } catch (...) { return nullptr; }
}

void dd_release_photo(DDPhoto *photo) { delete photo; }

int dd_load(DDPhoto *p,const float *rgba,int start,int count) {
    if (!p || !rgba || !validRows(start,count,p->image.height)) return 0;
    auto dst=p->image.rgb.data()+3*start*p->image.width;
    for (int n=count*p->image.width;n>0;--n,rgba+=4)
        for (int k=0;k<3;++k) *dst++=std::isfinite(rgba[k]) ? std::clamp(rgba[k],-65504.f,65504.f) : 0.f;
    return 1;
}

DDRecipe *dd_recipe(void *ctx,DDRead read) {
    try {
        auto r=std::make_unique<DDRecipe>();
        r->edits.process=11;
        if (read) fields(r->edits,Reader{ctx,read});
        dd::sample_parametric(r->edits,0);
        return r.release();
    } catch (...) { return nullptr; }
}

void dd_release_recipe(DDRecipe *r) { delete r; }

int dd_curve(DDRecipe *r,int c,const float *xy,int count) {
    if (!r || c<0 || c>=int(r->edits.points.size())) return 0;
    return checked([&]{
        auto curve=points(xy,count,16);
        dd::sample_points(curve,0);
        r->edits.points[c]=std::move(curve);
    });
}

int dd_guide(DDRecipe *r,double x,double y,double bx,double by) {
    if (!r || r->guides.size()>=4) return 0;
    return checked([&]{
        for (double v : {x,y,bx,by}) require(v>=0 && v<=1);
        r->guides.push_back({{float(x),float(y)},{float(bx),float(by)}});
    });
}

int dd_mask(const DDPhoto *p,DDRecipe *r,int child,void *ctx,DDRead read,const float *xy,int count) {
    if (!p || !r || !read) return 0;
    return checked([&]{
        auto& layers=r->edits.locals;
        Reader get{ctx,read};
        dd::LocalEdit m;
        get("kind",m.kind,0,6);
        get("x",m.a.x,0,1); get("y",m.a.y,0,1);
        get("bx",m.b.x,0,1); get("by",m.b.y,0,1);
        get("sx",m.source.x,0,1); get("sy",m.source.y,0,1);
        get("radius",m.radius,.0001,1); get("feather",m.feather,0,1);
        get("flow",m.flow,0,1); get("angle",m.angle,-180,180); get("range",m.range,.0001,1);
        if (m.kind==dd::LocalKind::color || m.kind==dd::LocalKind::luminance) {
            // New masks persist the preview swatch. Older records only have
            // the location, so sample the source for their missing channels.
            m.sample=sample(p->image,m.a.x,m.a.y);
            for (int i=0;i<3;++i) get("sample."+std::to_string(i),m.sample[i],-65504,65504);
        }
        m.path=points(xy,count,512);
        if (child) {
            auto patch=[](const dd::MaskPart& v) {
                return v.kind==dd::LocalKind::clone || v.kind==dd::LocalKind::heal;
            };
            require(!layers.empty() && !patch(layers.back()) && !patch(m));
            require(layers.back().parts.size()<dd::LocalEdit::part_limit);
            get("subtract",m.subtract,0,1);
            layers.back().parts.emplace_back(std::move(m));
            return;
        }
        require(layers.size()<32);
#define MASK(name,lo,hi) get(#name,m.name,lo,hi)
        MASK(opacity,0,1); MASK(exposure,-5,5); MASK(contrast,-100,100);
        MASK(saturation,-100,100); MASK(temperature,-100,100); MASK(highlights,-100,100);
        MASK(shadows,-100,100); MASK(whites,-100,100); MASK(blacks,-100,100);
        MASK(tint,-100,100); MASK(hue,-180,180); MASK(texture,-100,100);
        MASK(clarity,-100,100); MASK(dehaze,-100,100); MASK(sharpness,-100,100);
        MASK(noise,0,100); MASK(moire,0,100); MASK(fringe,0,100);
        MASK(color_amount,0,100); MASK(invert,0,1); MASK(enabled,0,1);
#undef MASK
        for (int i=0;i<3;i++) get("color."+std::to_string(i),m.color[i],0,1);
        layers.emplace_back(std::move(m));
    });
}

int dd_size(const DDPhoto *p,const DDRecipe *r,int *w,int *h) {
    if (!p || !r || !w || !h) return 0;
    return checked([&]{
        auto s=dd::output_size(p->image,r->edits.geometry);
        *w=s.width; *h=s.height;
    });
}

int dd_native_size(int sourceWidth,int sourceHeight,const DDRecipe *r,int *w,int *h) {
    DDPhoto original;
    original.image.width=sourceWidth;
    original.image.height=sourceHeight;
    return dd_size(&original,r,w,h);
}

int dd_position(const DDPhoto *p,const DDRecipe *r,int toOutput,double x,double y,double *u,double *v) {
    if (!p || !r || !u || !v) return 0;
    return checked([&]{
        auto xy=position(p->image,r->edits.geometry,toOutput,x,y);
        *u=xy[0]; *v=xy[1];
    });
}

int dd_sample(const DDPhoto *p,double x,double y,float *rgb) {
    if (!p || !rgb) return 0;
    return checked([&]{
        auto color=sample(p->image,x,y);
        std::copy(color.begin(),color.end(),rgb);
    });
}

int dd_band(const DDPhoto *p,const DDRecipe *r,double x,double y) {
    if (!p || !r) return -1;
    try {
        auto uv=position(p->image,r->edits.geometry,false,x,y);
        return dd::hue_band(sample(p->image,uv[0],uv[1]),r->edits);
    } catch (...) { return -1; }
}

int dd_band_weights(const DDPhoto *p,const DDRecipe *r,double x,double y,float *weights) {
    if (!p || !r || !weights) return 0;
    return checked([&]{
        auto uv=position(p->image,r->edits.geometry,false,x,y);
        auto bands=dd::hue_weights(p->image,sample(p->image,uv[0],uv[1]),r->edits);
        std::copy(bands.begin(),bands.end(),weights);
    });
}

int dd_adjust(const DDPhoto *p,const DDRecipe *r,const char *action,double amount,double x,double y,
              void *ctx,DDWrite write) {
    if (!p || !r || !action || !write || !std::isfinite(amount)) return 0;
    return checked([&]{
        const auto& im=p->image;
        auto e=r->edits;
        std::vector<double> previous;
        fields(e,[&](const auto&,auto v,double,double){ previous.push_back(static_cast<double>(v)); });
        std::string_view a=action;
        if (a=="auto") require(dd::auto_light_color(im,e));
        else if (a=="rawDefaults") dd::raw_defaults(im,e);
        else if (a=="wb") require(dd::auto_white_balance(im,e));
        else if (a=="sample") {
            auto uv=position(im,e.geometry,false,x,y);
            sampleWhite(im,uv[0],uv[1],e);
        }
        else if (a=="natural") e=dd::natural_amount(e,dd::natural_target(im,e),float(amount));
        else if (a.size()==6 && a.starts_with("style") && a[5]>='0' && a[5]<='5')
            e=dd::styled(e,a[5]-'0',float(amount));
        else if (a=="aberration") require(dd::analyze_aberration(im,e));
        else if (a=="rotateLeft" || a=="rotateRight")
            e.geometry=dd::rotate(e.geometry,a=="rotateLeft"?-1:1);
        else {
            dd::Upright mode=dd::Upright::automatic;
            if (a=="level") mode=dd::Upright::level;
            else if (a=="vertical") mode=dd::Upright::vertical;
            else if (a=="full") mode=dd::Upright::full;
            else if (a=="guided") mode=dd::Upright::guided;
            else require(a=="upright");
            require(dd::upright(im,e.geometry,mode,r->guides));
        }
        size_t i=0;
        fields(e,[&](const std::string& key,auto v,double,double) {
            double value=static_cast<double>(v);
            if (value!=previous[i++]) write(ctx,key.c_str(),value);
        });
    });
}

int dd_preview_region(const DDPhoto *p,const DDRecipe *r,int x,int y,int w,int h,uint8_t *rgba) {
    if (!p || !r || !rgba) return 0;
    return checked([&]{
        auto s=dd::output_size(p->image,r->edits.geometry);
        require(validRows(x,w,s.width) && validRows(y,h,s.height));
        std::vector<uint16_t> row(3*w);
        for (int j=y;j<y+h;j++) {
            dd::render_span(p->image,r->edits,x,j,w,row.data());
            for (int i=0;i<3*w;i+=3) {
                for (int c=0;c<3;c++) *rgba++=uint8_t((row[i+c]+128)/257);
                *rgba++=255;
            }
        }
    });
}

int dd_preview(const DDPhoto *p,const DDRecipe *r,int start,int count,uint8_t *rgba) {
    int w=0,h=0;
    return dd_size(p,r,&w,&h) && dd_preview_region(p,r,0,start,w,count,rgba);
}

int dd_rows(const DDPhoto *p,const DDRecipe *r,int start,int count,int hdr,float *rgba) {
    if (!p || !r || !rgba) return 0;
    return checked([&]{
        auto s=dd::output_size(p->image,r->edits.geometry);
        require(validRows(start,count,s.height));
        std::vector<float> row(3*s.width);
        for (int y=start;y<start+count;y++) {
            dd::render_float_row(p->image,r->edits,y,row.data(),hdr);
            for (int i=0;i<3*s.width;i+=3) {
                std::copy_n(row.data()+i,3,rgba); rgba[3]=1; rgba+=4;
            }
        }
    });
}

int dd_encode(const float *rgba,int pixels,int space,float ceiling,int bits,void *out) {
    if (!rgba || !out || pixels<=0 || space<0 || space>2 || !(ceiling>=1 && ceiling<=16) ||
        !(bits==8 || bits==16 || bits==32)) return 0;
    return checked([&]{
        // D65 matrices derived from the primaries in core/codecs.cpp.
        // Using channel differences preserves exact neutral values.
        auto *dst=static_cast<uint8_t*>(out);
        auto emit=[&](auto value) {
            std::memcpy(dst,&value,sizeof(value));
            dst+=sizeof(value);
        };
        for (int i=0;i<pixels;i++,rgba+=4) {
            float r=rgba[0]-rgba[1], b=rgba[2]-rgba[1], g=rgba[1];
            dd::tone::RGB c{rgba[0],g,rgba[2]};
            if (space==1) c={g+.822461969f*r,g+.033194199f*r,g+.017082631f*r+.910519929f*b};
            if (space==2) c={g+.715125607f*r,g,g+.958838052f*b};
            c=dd::tone::destination(c,dd::Space(space),bits==32?ceiling:1.f);
            for (float v : {c.r,c.g,c.b}) {
                if (bits==32) {
                    emit(v);
                } else {
                    v=dd::tone::unit(v);
                    double y=space==2 ? std::pow(v,256./563.) :
                        (v<=.0031308f ? 12.92*v : 1.055*std::pow(v,1./2.4)-.055);
                    if (bits==16) emit(uint16_t(y*65535+.5));
                    else emit(uint8_t(y*255+.5));
                }
            }
        }
    });
}
