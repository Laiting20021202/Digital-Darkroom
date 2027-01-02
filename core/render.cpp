#include "image.hpp"
#include "camera.hpp"
#include "tone.hpp"
#include "filmprint.hpp"
#include "effects.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace dd {
namespace {

void check(const Image& im) {
    if (im.width < 1 || im.height < 1 || im.width > 120000000 / im.height ||
        im.rgb.size() != size_t(im.width) * im.height * 3)
        throw std::invalid_argument("影像尺寸或資料無效");
}

// Interpolation avoids quantizing near-black linear values to an 8-bit preview.
float code(float value) {
    static const auto table = [] {
        std::array<float, 32769> t{};
        for (size_t i = 0; i < t.size(); ++i) {
            double x = double(i) / (t.size() - 1);
            t[i] = float(65535.0 * (x <= .0031308 ? 12.92*x : 1.055*std::pow(x,1/2.4)-.055));
        }
        return t;
    }();
    if (!(value > 0)) return 0;
    if (value >= 1) return 65535;
    float u = value * (table.size()-1);
    auto index = static_cast<size_t>(u);
    return std::lerp(table[index], table[index+1], u-index);
}

std::uint16_t encode(float value) {
    return static_cast<std::uint16_t>(code(value)+.5f);
}
} // namespace

Image preview(const Image& im, int longest_edge) {
    check(im);
    if (longest_edge < 1) throw std::invalid_argument("無效的預覽大小");
    int edge = std::max(im.width, im.height);
    if (longest_edge >= edge) return im;
    const double scale = double(longest_edge) / edge;
    Image out{std::max(1, int(std::lround(im.width*scale))),
              std::max(1, int(std::lround(im.height*scale))), {}};
    out.camera=im.camera;
    out.rgb.resize(size_t(out.width)*out.height*3);
    for (int y=0; y<out.height; ++y) {
        const int y0 = int(int64_t(y)*im.height/out.height);
        const int y1 = int(int64_t(y+1)*im.height/out.height);
        for (int x=0; x<out.width; ++x) {
            int x0 = int(int64_t(x)*im.width/out.width);
            int x1 = int(int64_t(x+1)*im.width/out.width);
            auto* dst = &out.rgb[(size_t(y)*out.width+x)*3];
            for (int j=y0; j<y1; ++j) {
                auto* row = &im.rgb[(size_t(j)*im.width+x0)*3];
                for (int i=x0; i<x1; ++i, row+=3)
                    for (int k=0; k<3; ++k) dst[k] += row[k];
            }
            for (int k=0; k<3; ++k) dst[k] /= float((y1-y0)*(x1-x0));
        }
    }
    return out;
}

float auto_exposure(const Image& image) {
    check(image);
    // Meter in 1/16-stop buckets. A few specular pixels shouldn't darken the frame.
    constexpr int steps = 16, stops = 16;
    using Histogram = std::array<int, steps * stops + 1>;
    Histogram mids{}, peaks{};
    auto bin = [](float value) {
        return int(std::clamp(std::log2(std::max(value, 1.f/16384)) + 14.f, 0.f, 16.f) * steps + .5f);
    };
    const int stride = std::max(1, std::max(image.width, image.height)/360);
    int samples = 0;
    for (int y=0; y<image.height; y+=stride) {
        for (int x=0; x<image.width; x+=stride) {
            const float* p=&image.rgb[(size_t(y)*image.width+x)*3];
            float luma=.2126f*p[0]+.7152f*p[1]+.0722f*p[2];
            if (!(luma > 0) || !std::isfinite(luma)) continue;
            ++mids[bin(luma)];
            ++peaks[bin(std::max({p[0],p[1],p[2]}))];
            ++samples;
        }
    }
    if (!samples) return 0;
    auto stop = [](const Histogram& hist, int rank) {
        int i = 0;
        while (i < steps*stops && rank > hist[i]) rank -= hist[i++];
        return float(i)/steps-14;
    };
    float middle = stop(mids,(samples+1)/2);
    float bright = stop(peaks,samples-samples/200);
    float ev = std::clamp(.72f*(std::log2(.18f)-middle),-1.f,2.f);
    ev = std::min(ev,std::max(0.f,std::log2(.92f)-bright));
    return std::round(ev*100)*.01f;
}

namespace {
// Shape-preserving Hermite interpolation through five equally spaced control points.
// A sign change or flat segment gets a horizontal tangent to avoid overshoot.
struct Spline {
    const Curve& y;
    Curve slope{};
    bool active;
    explicit Spline(const Curve& c): y(c), active(c!=identity_curve) {
        if (!active) return;
        slope[0]=y[1]-y[0];
        slope[4]=y[4]-y[3];
        for (int i=1; i<4; ++i) {
            float a=y[i]-y[i-1], b=y[i+1]-y[i];
            if (a*b>0) slope[i]=2*a*b/(a+b);
        }
    }
    float operator()(float x) const {
        if (!active) return x;
        if (!(x>0)) return y.front();
        if (x>=1) return y.back();
        float pos = x*4;
        int i = int(pos);
        float t=pos-i, d=y[i+1]-y[i];
        return y[i]+t*(slope[i]+t*(3*d-2*slope[i]-slope[i+1]+t*(slope[i]+slope[i+1]-2*d)));
    }
};

// Work in display-referred RGB for the color mixer. Each hue has two adjacent
// controls, including magenta to red at the 360-degree boundary.
void mix(float& r, float& g, float& b, const std::array<Hsl,8>& bands) {
    float hi = std::max({r,g,b}), lo = std::min({r,g,b}), c=hi-lo;
    if (c < 1.f/65535) return;
    float hue = hi==r ? (g-b)/c : hi==g ? (b-r)/c+2 : (r-g)/c+4;
    if (hue<0) hue+=6;
    hue*=60;
    constexpr float centers[]{0,30,60,120,180,240,270,320,360};
    int i=0;
    while (i<7 && hue>centers[i+1]) ++i;
    auto& a=bands[i];
    auto& z=bands[(i+1)%8];
    if (a==Hsl{} && z==Hsl{}) return;
    float t=(hue-centers[i])/(centers[i+1]-centers[i]);
    t=t*t*(3-2*t);
    float dh=std::lerp(a.hue,z.hue,t), ds=std::lerp(a.saturation,z.saturation,t);
    float dl=std::lerp(a.luminance,z.luminance,t);
    if (dh==0 && ds==0 && dl==0) return;
    float light=(hi+lo)*.5f;
    float saturation = c/(1-std::abs(2*light-1));
    saturation=std::min(1.f,saturation*(1+ds*.01f));
    // Fade luminance changes near gray to avoid coloring noise and neutral edges.
    float lift = dl*.005f*std::min(1.f,c*12);
    light += lift * (lift>0 ? 1-light : light);
    float chroma = saturation*(1-std::abs(2*light-1));
    float h=(hue+dh*.3f)/60;
    if(h<0) h+=6;
    if(h>=6) h-=6;
    float base=light-.5f*chroma;
    r=base+chroma*std::clamp(std::abs(h-3)-1,0.f,1.f);
    g=base+chroma*std::clamp(2-std::abs(h-2),0.f,1.f);
    b=base+chroma*std::clamp(2-std::abs(h-4),0.f,1.f);
}
} // namespace

float sample_curve(const Curve& curve, float x) {
    return Spline(curve)(std::clamp(x,0.f,1.f));
}

float sample_points(const Points& points,float x) {
    tone::PointCurve c;
    c.prepare(points);
    return c(std::clamp(x,0.f,1.f));
}

float sample_parametric(const Edits& e,float x) {
    return tone::Parametric(e)(tone::unit(x));
}

void raw_defaults(const Image& im,Edits& e) {
    const auto& camera=im.camera;
    if(e.process<11 || !camera.valid || e.raw_base) return;
    e.raw_base=true;
    e.raw_standard=true;
    e.highlight_curve=true;
    // A camera JPEG can include a creative look. Its fitted curves are opt-in.
    e.camera_match=false;
    if(!camera.as_shot && !camera.wb_applied && !e.temperature && !e.tint) {
        e.temperature=camera.fallback_wb[0];
        e.tint=camera.fallback_wb[1];
    }
}

bool auto_light_color(const Image& im,Edits& e) {
    check(im);
    // Meter a bounded grid in the current WB, independent of the previous
    // auto result. Percentiles keep isolated specular points from dominating.
    Edits wb;
    wb.temperature=e.temperature; wb.tint=e.tint;
    wb.process=e.process;
    // RAW Auto meters a reconstructed preview even when an old edit disabled
    // recovery. Commit that choice with the sliders only if metering succeeds.
    wb.recover=(im.camera.valid && e.process>=11) || e.recover;
    // RAW Auto establishes the same base whether a stock was picked before
    // or after metering. The camera's as-shot WB and manual WB remain in force.
    wb.raw_base=e.raw_base && im.camera.valid;
    wb.raw_standard=e.raw_standard;
    wb.camera_match=e.camera_match;
    raw_defaults(im,wb);
    if(!wb.raw_base) { wb.look=e.look; wb.look_amount=e.look_amount; }
    const camera::Balance balance(im.camera,wb);
    // Measure scene light before the SDR response curve or any film look.
    const tone::Basic basic(wb,balance.active,false);
    std::vector<float> light,chroma;
    float diffuseWhite=0, coloredPeaks=0;
    auto [width,height]=output_size(im,e.geometry);
    int stride=std::max(1,std::max(width,height)/160);
    for(int y=0;y<height;y+=stride) for(int x=0;x<width;x+=stride) {
        auto [sx,sy]=source_xy(im,e.geometry,x,y);
        const auto* pixel=im.rgb.data()+3*(std::lround(sy)*im.width+std::lround(sx));
        auto p=balance.apply({pixel[0],pixel[1],pixel[2]});
        auto c=basic.apply(p.data());
        if(!std::isfinite(c.luma()) || c.high()<=0) continue;
        light.push_back(std::max(.00001f,c.luma()));
        if(c.luma()>.30f && c.luma()<1.15f)
            diffuseWhite+=tone::smooth((c.luma()-.30f)/.20f)*tone::smooth((1.15f-c.luma())/.30f)*
                          tone::smooth((.45f-(c.high()-c.low())/c.high())/.30f);
        // A light wall and a coloured reflection can share the same luma.
        // Watch the strongest channel as well, discounting tiny pin lights.
        if(wb.raw_base && c.high()>.85f)
            coloredPeaks+=tone::smooth((c.high()-.85f)/.25f)*
                          tone::smooth(((c.high()-c.low())/c.high()-.22f)/.30f);
        if(c.luma()>.015f && c.luma()<.92f)
            chroma.push_back(tone::unit((c.high()-c.low())/c.high()));
    }
    if(light.empty()) return false;
    e.recover=wb.recover;
    e.raw_base=wb.raw_base;
    e.raw_standard=wb.raw_standard;
    if(e.raw_base) e.highlight_curve=true;
    e.camera_match=wb.camera_match;
    e.temperature=wb.temperature; e.tint=wb.tint;
    std::sort(light.begin(),light.end());
    auto percentile=[](const auto& samples,float fraction) {
        return samples[std::lround((samples.size()-1)*fraction)];
    };
    auto bounded=[](float v,float limit){return std::round(std::clamp(v,-limit,limit));};
    // A bright channel or a small window should not cap the whole frame at
    // zero exposure compensation. Use luminance and reserve a highlight rolloff.
    // Average the middle 30% in stops. A small change of crop in a backlit
    // frame can otherwise move the median abruptly from subject to sky.
    const size_t trim=light.size()*35/100;
    double sum=0;
    for(size_t i=trim;i<light.size()-trim;++i) sum+=std::log2(light[i]);
    float mid=std::exp2(sum/(light.size()-2*trim));
    // Average around P90 so moving a window edge across one grid sample
    // cannot switch a low-key scene abruptly between night and daylight.
    auto band_mean=[&](size_t low,size_t high,float cap) {
        const size_t begin=light.size()*low/1000, end=light.size()-light.size()*(1000-high)/1000;
        double total=0;
        for(size_t i=begin;i<end;++i) total+=std::min(cap,light[i]);
        return float(total/(end-begin));
    };
    const bool sdr_raw=e.raw_base && !e.hdr;
    float upper=sdr_raw ? band_mean(860,940,1.f) : percentile(light,.90f);
    float white=sdr_raw ? band_mean(991,999,light.back()) : percentile(light,.995f);
    float night=tone::smooth((.12f-upper)/.09f)*tone::smooth((.04f-mid)/.03f);
    float target=e.raw_base?.125f:.20f;
    float ev=(mid>target?(e.raw_base?.15f:.34f):.82f)*std::log2(target/mid);
    // Retain the key of bright, neutral surfaces with tonal separation.
    // Small windows, colored lamps and blown skies still need protection.
    const float highKey=sdr_raw && e.raw_standard && !e.camera_match ?
        tone::smooth((mid-.18f)/.17f)*tone::smooth((diffuseWhite/light.size()-.06f)/.18f)*
        tone::smooth((upper-mid-.10f)/.20f)*tone::smooth((1.9f-white)/.50f) : 0.f;
    if(ev<0) ev*=1-highKey;
    const bool matched=sdr_raw && e.camera_match && im.camera.reference.valid;
    float adapt=matched?.24f+.76f*tone::smooth((white-.38f)/.60f):1.f;
    float allowance=.35f, guarded=0;
    if(e.raw_base) {
        if(ev>0) {
            float key=white, limit=ev;
            if(!e.hdr) {
                // Meter a band below the brightest 2%. A pin light shouldn't
                // raise the key, while a large window needs exposure headroom.
                const float band=band_mean(880,980,1.f);
                key=std::min(white,band+.40f);
                const float lift=.35f+.45f*tone::smooth((.027f-mid)/.018f);
                // Standard already lifts upper midtones. Keep broad lit
                // surfaces below its shoulder instead of metering twice.
                const float diffuse=e.raw_standard && !e.camera_match ? .19f : .30f;
                limit=std::max(lift,std::log2(diffuse/band));
            }
            ev*=.55f+.45f*tone::smooth((key-.30f)/.55f);
            // Return part of the withheld lift to shadows, not the windows.
            guarded=tone::smooth((std::min(ev,1.60f)-limit)/1.25f);
            ev=std::min(ev,limit);
        }
        // A few signs or windows can occupy the entire top half percent.
        // Give the body of the image room, fading back as the bright area grows.
        float room=std::clamp(std::log2(.90f/upper),.35f,1.60f);
        allowance=std::lerp(.35f,room,tone::smooth((.20f-mid)/.15f));
    }
    ev=std::min(ev,std::max(allowance,std::log2(1.45f/white)));
    e.exposure=std::round(100*std::clamp(ev,-1.5f,2.f-night*(e.raw_base?1.84f:1.f)))*.01f;
    if(matched) e.exposure=std::round(100*e.exposure*(ev>0?adapt:.55f))*.01f;
    float gain=std::exp2(e.exposure);
    float floor=percentile(light,.005f)*gain, dark=percentile(light,.15f)*gain;
    float high=upper*gain, bright=white*gain;
    float spread=std::log2(std::max(1.f,high/std::max(.0001f,dark)));
    float backlit=tone::smooth((high-.4f)/.35f)*tone::smooth((.12f-dark)/.10f);
    backlit=std::max(backlit,.65f*guarded);
    // Set the toe from the darkest half percent. The black slider shifts the
    // linear floor by at most .0002 per unit, so retain headroom there.
    e.blacks=bounded(-.72f*std::max(0.f,floor-.001f)/.0002f,80);
    e.contrast=bounded((5+34*tone::smooth((5-spread)/3))*(1-.65f*night),39);
    e.shadows=std::round(std::clamp((.045f-dark)*410+36*backlit,-26.f,50.f));
    float whites=std::clamp((.92f-bright)*45,-16.f,32.f);
    e.whites=std::round(whites<0 ? whites*(1-highKey) : whites);
    if(e.raw_base) {
        // The camera curve already supplies a toe and midtone contrast.
        e.blacks=std::round(e.blacks*.48f);
        e.contrast=std::round(e.contrast*.35f);
        e.shadows=std::round(e.shadows*.72f*adapt);
    }
    // Account for the contrast and white point before deciding whether to
    // lift the upper midtones or compress highlights above display white.
    wb.contrast=e.contrast; wb.whites=e.whites;
    float head=tone::Basic(wb,balance.active).tone(bright,1);
    // The new positive SDR control reaches paper white much sooner.
    if(e.raw_base) {
        float correction=std::clamp((.88f-head)*250,-40.f,e.hdr?24.f:6.f);
        if(correction<0) correction*=1-highKey;
        if(sdr_raw && e.raw_standard && !e.camera_match) {
            float risk=tone::smooth((coloredPeaks/light.size()-.002f)/.03f);
            correction=std::lerp(correction,std::min(correction,-12.f),risk);
        }
        e.highlights=std::round(correction);
    } else {
        head=std::max(head,std::min(1.f,percentile(light,.999f)*gain));
        e.highlights=std::round(std::clamp((.86f-head)*60,-60.f,24.f));
    }
    if(e.raw_base) e.vibrance=e.saturation=0;
    // In neutral RAW mode, meter luminance without guessing a preferred
    // saturation from the subject. Camera rendering keeps its previous Auto.
    if(!chroma.empty() && (matched || (!e.raw_base && !e.monochrome && e.look!=Look::mono &&
       !(is_film_mono(e.look) && e.look_amount>=100)))) {
        std::sort(chroma.begin(),chroma.end());
        float color=percentile(chroma,.5f), vivid=percentile(chroma,.90f);
        float boost=tone::smooth(vivid/.10f);
        e.vibrance=bounded((.62f-color)*45*(1-.65f*night)*boost,24);
        e.saturation=bounded((.75f-vivid)*12*boost,6);
        if(matched) {
            e.vibrance=std::round(e.vibrance*.45f);
            e.saturation=std::round(e.saturation*.45f);
        }
    }
    return true;
}

bool white_balance(const std::array<float,3>& rgb,Edits& e) {
    for(float v:rgb) if(!(v>.001f && v<.999f)) return false;
    // Solve the two log-channel ratios. The common exposure normalization cancels.
    float rg=std::log2(rgb[1]/rgb[0]), bg=std::log2(rgb[1]/rgb[2]);
    float temp=(rg-bg)/.012f, tint=(rg+bg)/.012f;
    if(std::abs(temp)>100 || std::abs(tint)>100) return false;
    e.temperature=temp; e.tint=tint;
    return true;
}

bool white_balance(const Image& image,const std::array<float,3>& rgb,Edits& e) {
    const auto& cam=image.camera;
    if(e.process<10 || !cam.valid || cam.wb_applied) return white_balance(rgb,e);
    auto sample=camera::multiply(cam.from_rgb,rgb);
    auto target=camera::multiply(cam.from_rgb,{1,1,1});
    for(int i=0;i<3;++i) {
        if(!(sample[i]>.001f && sample[i]<.98f*cam.white[i] && target[i]>0)) return false;
        sample[i]/=target[i];
    }
    float rg=std::log2(sample[1]/sample[0]),bg=std::log2(sample[1]/sample[2]);
    float temp=(rg-bg)*50,tint=(rg+bg)*50;
    if(!(std::abs(temp)<=100 && std::abs(tint)<=100)) return false;
    e.temperature=temp; e.tint=tint;
    return true;
}

bool auto_white_balance(const Image& small,Edits& e) {
    check(small);
    // A weighted median in log chromaticity resists colored objects and
    // specular highlights without biasing the estimate toward bright pixels.
    std::array<double,201> temp{},tint{};
    double total=0;
    int step=std::max(1,std::max(small.width,small.height)/192);
    Edits sample;
    sample.process=e.process;
    for(int y=0;y<small.height;y+=step) for(int x=0;x<small.width;x+=step) {
        auto p=small.rgb.data()+3*(y*small.width+x);
        auto [lo,hi]=std::minmax_element(p,p+3);
        if(!(*lo>.02f && *hi<.94f && *lo>.45f * *hi)) continue;
        if(!white_balance(small,{p[0],p[1],p[2]},sample)) continue;
        float ratio=*lo / *hi;
        double weight=ratio*ratio*ratio*ratio;
        temp[100+std::lround(sample.temperature)]+=weight;
        tint[100+std::lround(sample.tint)]+=weight;
        total+=weight;
    }
    if(total<2) return false;
    auto median=[&](const auto& hist) {
        double sum=0;
        for(int i=0;i<=200;++i) if((sum+=hist[i])>=total*.5) return float(i-100);
        return 0.f;
    };
    e.temperature=median(temp); e.tint=median(tint);
    return true;
}

namespace {
tone::RGB display(tone::RGB c) {
    return {code(c.r)/65535.f,code(c.g)/65535.f,code(c.b)/65535.f};
}

// Use a reversible shoulder for display-referred tools. The maximum channel
// drives a common scale, preserving linear channel ratios. Midtones below 0.6
// are identical to SDR. Only the final preview is quantized.
struct Hdr {
    static constexpr float knee=.60f;
    float ceiling,coefficient;

    explicit Hdr(float stops) {
        if(!(stops>=1 && stops<=4)) throw std::invalid_argument("HDR 亮部範圍須為 1 至 4 EV");
        ceiling=std::exp2(stops);
        coefficient=1/(1-knee)-1/(ceiling-knee);
    }

    tone::RGB limit(tone::RGB c) const {
        if(!std::isfinite(c.r) || !std::isfinite(c.g) || !std::isfinite(c.b))
            throw std::invalid_argument("非有限的 HDR 像素");
        float m=c.high();
        // Normalize first so the brightest sample reaches the exact ceiling
        // even when the reciprocal of m cannot be represented exactly.
        if(m>ceiling) return {tone::unit(c.r/m)*ceiling,tone::unit(c.g/m)*ceiling,
                              tone::unit(c.b/m)*ceiling};
        return {std::max(c.r,0.f),std::max(c.g,0.f),std::max(c.b,0.f)};
    }

    tone::RGB map(tone::RGB c,bool inverse=false) const {
        float peak=c.high();
        if(peak<=knee) return c;
        float d=peak-knee;
        float f=(knee+d/(1+(inverse ? -coefficient:coefficient)*d))/peak;
        return {c.r*f,c.g*f,c.b*f};
    }

    static float decode(float x) {
        return x<=.04045f ? x/12.92f : std::pow((x+.055f)/1.055f,2.4f);
    }

    // Reuse the same coordinate-based grain as the SDR path. Add only its
    // displacement so a zero grain sample never rounds the underlying signal.
    static void grain(tone::RGB& c,int x,int y,const Edits& e) {
        auto quantize=[](float v){return std::uint16_t(tone::unit(v)*65535+.5f);};
        std::array<std::uint16_t,3> original{quantize(c.r),quantize(c.g),quantize(c.b)};
        auto adjusted=original;
        effects::grain(adjusted.data(),1,x,y,e);
        c.r=tone::unit(c.r+(adjusted[0]-original[0])/65535.f);
        c.g=tone::unit(c.g+(adjusted[1]-original[1])/65535.f);
        c.b=tone::unit(c.b+(adjusted[2]-original[2])/65535.f);
    }

    void emit(tone::RGB c,int i,float* linear,std::uint16_t* out) const {
        if(linear) {
            linear[3*i]=c.r; linear[3*i+1]=c.g; linear[3*i+2]=c.b;
        } else {
            c=map(c);
            out[3*i]=encode(c.r); out[3*i+1]=encode(c.g); out[3*i+2]=encode(c.b);
        }
    }
};

template<bool extended=false,bool wide=false>
void develop_v3(const float* src,int width,const Edits& e,std::uint16_t* out,
                float* scene=nullptr,int ox=0,int oy=0,bool balanced=false,bool hdr_output=false,
                const CameraReference* camera=nullptr) {
    const bool mono=e.monochrome || (e.process>=10 && e.look==Look::mono);
    const Hdr hdr(extended ? e.headroom:2.f);
    const tone::Basic basic(e,balanced,camera!=nullptr,camera);
    thread_local tone::PrintCurves print;
    if(wide && e.film_print) print.prepare(e);
    auto develop=[&](const float* p,int x) {
        auto c=basic.apply(p,extended ? hdr.ceiling:1.f);
        if constexpr(wide) if(e.film_print) {
            c=print.apply(c,ox+x,oy,e);
            // The paper shoulder leaves little response to added exposure.
            // Use the remaining display headroom on the same RGB ray.
            if constexpr(!extended) if(basic.highlight_curve && basic.highlights>0 && c.luma()>.30f) {
                float amount=.48f*basic.highlights*tone::smooth((c.luma()-.30f)/.42f);
                float gain=1+amount*(1-c.high())/c.high();
                c={c.r*gain,c.g*gain,c.b*gain};
            }
        }
        return c;
    };
    const bool mixer=e.hsl!=std::array<Hsl,8>{};
    const bool grading=std::any_of(e.grades.begin(),e.grades.end(),[](const Grade& g) {
        return g.saturation!=0 || g.luminance!=0;
    });
    const tone::Parametric parametric(e);
    bool curves=parametric.count>0;
    std::array<tone::PointCurve,5> free;
    for(size_t i=0;i<free.size();++i) {
        free[i].prepare(e.points[i]);
        curves |= free[i].count>0 || (i<4 && e.curves[i]!=identity_curve);
    }
    auto emit_wide=[&](tone::RGB c,int i) {
        if(scene) {
            scene[3*i]=c.r; scene[3*i+1]=c.g; scene[3*i+2]=c.b;
        } else {
            c=tone::destination(c,Space::srgb,1);
            out[3*i]=encode(c.r); out[3*i+1]=encode(c.g); out[3*i+2]=encode(c.b);
        }
    };
    if(!mixer && !grading && !curves && !mono && !((extended || wide) && e.grain)) {
        for(int x=0;x<width;++x,src+=3) {
            if constexpr(wide) {
                auto c=develop(src,x);
                if constexpr(extended) {
                    if(!hdr_output) c=tone::srgb(hdr.map(hdr.limit(tone::wide_rgb(c))));
                }
                emit_wide(c,x);
            } else if constexpr(extended) hdr.emit(hdr.limit(basic.apply(src,hdr.ceiling)),x,scene,out);
            else {
                auto c=basic.apply(src);
                out[3*x]=encode(c.r); out[3*x+1]=encode(c.g); out[3*x+2]=encode(c.b);
            }
        }
        return;
    }
    const tone::Mixer mix(e.hsl);
    // Preserve the original hue for monochrome mixer luminance. Fade out
    // residual RGB curve/grading tints before the fully monochrome endpoint.
    const float silver=wide && is_film_mono(e.look) ? tone::smooth((e.look_amount-75)/25) : 0;
    auto colorSource=basic;
    colorSource.film.stock=nullptr;
    const tone::Grading grade(e);
    const Spline fixed[]{Spline(e.curves[0]),Spline(e.curves[1]),Spline(e.curves[2]),Spline(e.curves[3])};
    const auto curve=[&](int i,float v) { return free[i].count ? free[i](v) : fixed[i](v); };
    const auto quantize=[](float x) { return std::uint16_t(tone::unit(x)*65535+.5f); };
    for(int x=0;x<width;++x,src+=3) {
        auto linear=develop(src,x);
        if constexpr(wide) linear=tone::wide_rgb(linear);
        if constexpr(extended) linear=hdr.map(hdr.limit(linear));
        auto c=display(linear);
        if(mixer || mono) {
            float gray=mono ? code(wide ? tone::srgb(linear).luma():linear.luma())/65535.f : 0;
            auto adjusted=mix.apply(c,mono,gray);
            if(mixer && silver>0) {
                auto source=tone::wide_rgb(colorSource.apply(src,extended ? hdr.ceiling:1.f));
                if constexpr(extended) source=hdr.map(hdr.limit(source));
                float value=mix.apply(display(source),true,c.luma()).r;
                adjusted=adjusted.around(value,1-silver);
            }
            c=adjusted;
        }
        if(curves) {
            if(free[4].count || parametric.count) {
                float y=c.luma(), mapped=free[4](parametric(y)), delta=mapped-y;
                c=tone::compress({c.r+delta,c.g+delta,c.b+delta},mapped,1.f);
            }
            c={curve(1,curve(0,c.r)),curve(2,curve(0,c.g)),curve(3,curve(0,c.b))};
        }
        if(grading) c=grade.apply(c);
        if constexpr(wide) {
            if(silver>0 && (curves || grading)) c=c.around(c.luma(),1-silver);
            if(e.grain) Hdr::grain(c,ox+x,oy,e);
            tone::RGB mapped{Hdr::decode(c.r),Hdr::decode(c.g),Hdr::decode(c.b)};
            if(hdr_output) mapped=hdr.limit(hdr.map(mapped,true));
            emit_wide(tone::srgb(mapped),x);
        } else if constexpr(extended) {
            if(e.grain) Hdr::grain(c,ox+x,oy,e);
            auto scene_color=hdr.map({Hdr::decode(c.r),Hdr::decode(c.g),Hdr::decode(c.b)},true);
            hdr.emit(hdr.limit(scene_color),x,scene,out);
        } else {
            out[3*x]=quantize(c.r); out[3*x+1]=quantize(c.g); out[3*x+2]=quantize(c.b);
        }
    }
}
} // namespace

void tone::wide_span(const float* src,int count,const Edits& e,int x,int y,bool balanced,
                     bool hdr_output,float* linear,std::uint16_t* out,const CameraReference* camera) {
    if(e.hdr || hdr_output) develop_v3<true,true>(src,count,e,out,linear,x,y,balanced,hdr_output,camera);
    else develop_v3<false,true>(src,count,e,out,linear,x,y,balanced,false,camera);
}

void tone::balanced_span(const float* src,int count,const Edits& e,std::uint16_t* out) {
    develop_v3(src,count,e,out,nullptr,0,0,true);
}

void tone::hdr_span(const float* src,int count,const Edits& e,int x,int y,
                    float* linear,std::uint16_t* out,bool balanced) {
    develop_v3<true>(src,count,e,out,linear,x,y,balanced);
}

std::array<float,8> hue_weights(const Image& image,const std::array<float,3>& rgb,const Edits& e) {
    std::array<float,8> weights{};
    const Hdr hdr(e.hdr ? e.headroom:2.f);
    const camera::Balance balance(image.camera,e);
    auto sample=balance.apply(rgb);
    tone::Basic basic(e,balance.active,image.camera.valid,&image.camera.reference);
    if(is_film_mono(e.look) && e.look_amount>=100) basic.film.stock=nullptr;
    auto linear=basic.apply(sample.data(),e.hdr ? hdr.ceiling:1.f);
    if(e.process>=11) linear=tone::wide_rgb(linear);
    auto c=display(e.hdr ? hdr.map(hdr.limit(linear)):linear);
    float delta=c.high()-c.low();
    if(!(delta>.01f)) return weights;
    float angle=tone::hue(c,delta);
    int i=tone::band(angle);
    float t=(angle-tone::centers[i])/(tone::centers[i+1]-tone::centers[i]);
    weights[(i+1)%8]=tone::smooth(t);
    weights[i]=1-weights[(i+1)%8];
    return weights;
}

int hue_band(const std::array<float,3>& rgb,const Edits& e) {
    auto weights=hue_weights({},rgb,e);
    auto it=std::max_element(weights.begin(),weights.end());
    return *it>0 ? int(it-weights.begin()):-1;
}

void develop_span(const float* src, int width, const Edits& e, std::uint16_t* out) {
    if (width<1 || !src || !out) throw std::invalid_argument("無效的顯影區域");
    if(e.process>=11) return tone::wide_span(src,width,e,0,0,false,false,nullptr,out);
    if(e.hdr) return tone::hdr_span(src,width,e,0,0,nullptr,out);
    if(e.v3 && e.modern) return develop_v3(src,width,e,out);
    const float gain = std::exp2(e.exposure);
    const float red = gain * std::exp2(e.temperature*.006f + e.tint*.002f);
    const float blue = gain * std::exp2(-e.temperature*.006f + e.tint*.002f);
    const float green = gain * std::exp2(-e.tint*.004f);
    const float high = std::exp2(e.highlights*.012f)-1.f;
    const float low = std::exp2(e.shadows*.016f)-1.f;
    const bool tone = low!=0 || e.contrast!=0 || high>0;
    const float saturation = 1.f + e.saturation*.01f;
    const bool mixer=e.hsl != std::array<Hsl,8>{};
    const Spline master(e.curves[0]), rc(e.curves[1]), gc(e.curves[2]), bc(e.curves[3]);
    const bool curves=master.active||rc.active||gc.active||bc.active;
    for (int x=0; x<width; ++x, src+=3, out+=3) {
        float r=src[0]*red, g=src[1]*green, b=src[2]*blue;
        float luma = .2126f*r + .7152f*g + .0722f*b;
        float l = std::max(luma, 0.f);
        float scale=1;
        if (!e.modern) {
            // Keep the v1 operation order, including original floating-point rounding.
            scale = (1 + low * (.095f/(l+.095f))) *
                    (1 + high * (l/(l+.32f))) *
                    (1 + e.contrast*.008f * ((l-.18f)/(l+.18f)));
        } else if (tone) {
            float shadow=.14f/(l+.14f);
            scale=(1+low*shadow*shadow)*(1+e.contrast*.008f*((l-.18f)/(l+.18f)));
            if (high>0) scale *= 1+high*std::max(0.f,(l-.18f)/(l+.18f));
        }
        float sat = saturation;
        if (e.vibrance!=0) {
            float maxc = std::max({r,g,b});
            float chroma = std::clamp((maxc-std::min({r,g,b})) / std::max(maxc,.001f),0.f,1.f);
            sat *= 1+e.vibrance*.01f*(1-chroma);
        }
        r=(luma+(r-luma)*sat)*scale;
        g=(luma+(g-luma)*sat)*scale;
        b=(luma+(b-luma)*sat)*scale;
        if(e.modern && e.highlights<0) {
            // Compress over-range values smoothly before display clipping. The same
            // multiplier on all channels preserves the ratios of saturated colors.
            float peak=std::max({r,g,b});
            constexpr float knee=.35f;
            if (peak>knee) {
                float excess=peak-knee;
                float mapped=knee+excess/(1-e.highlights*.01f*excess/(1-knee));
                float ratio=mapped/peak;
                r*=ratio; g*=ratio; b*=ratio;
            }
        }
        out[0]=encode(r); out[1]=encode(g); out[2]=encode(b);
        if (!mixer && !curves) continue;
        r=out[0]/65535.f; g=out[1]/65535.f; b=out[2]/65535.f;
        if (mixer) mix(r,g,b,e.hsl);
        auto quantize=[](float v) { return std::uint16_t(std::clamp(v,0.f,1.f)*65535+.5f); };
        out[0]=quantize(rc(master(r)));
        out[1]=quantize(gc(master(g)));
        out[2]=quantize(bc(master(b)));
    }
}

Edits natural_target(const Image& small,const Edits& base) {
    // Meter the visible crop after WB, local adjustments, curves, grading and
    // the SDR display shoulder. The input is a preview, never a full RAW.
    check(small);
    int edge=128;
    size_t parts=0;
    for(const auto& layer:base.locals) if(layer.enabled) parts+=1+layer.parts.size();
    while(edge>16 && parts*edge*edge>262144) edge/=2;
    auto meter=preview(small,edge);
    const bool raw=small.camera.valid && base.raw_base && base.process>=11 && !base.hdr;
    const bool standard=raw && base.raw_standard && !base.camera_match;
    Edits probe=base;
    if(raw) {
        // Read the calibrated rendition before film or our own adjustments.
        // This keeps a second tap from opening shadows and closing highlights again.
        probe.look=Look::neutral;
        probe.film_print=false;
        probe.exposure=probe.contrast=probe.shadows=probe.highlights=0;
        probe.whites=probe.blacks=probe.vibrance=probe.texture=probe.clarity=0;
        if(standard) probe.dehaze=0;
    }
    auto [width,height]=output_size(meter,base.geometry);
    using Histogram=std::array<unsigned,256>;
    Histogram light{},peak{},color{};
    std::vector<std::uint16_t> row(3*width);
    unsigned visible=0,warm=0,bright=0;
    for(int y=0;y<height;++y) {
        render_row(meter,probe,y,row.data());
        for(int x=0;x<width;++x) {
            const auto* p=row.data()+3*x;
            tone::RGB c{p[0]/65535.f,p[1]/65535.f,p[2]/65535.f};
            float level=c.luma(),hi=c.high(),lo=c.low();
            ++light[std::lround(level*255)];
            ++peak[std::lround(hi*255)];
            bright+=hi>.92f;
            if(level<.10f || level>.95f) continue;
            ++visible;
            ++color[std::lround((hi-lo)/hi*255)];
            // Conservative warm midtones gate, not a face detector.
            warm+=c.r>c.g && c.g>c.b && c.r-c.b>.06f && c.r-c.b<.48f;
        }
    }
    auto quantile=[](const Histogram& bins,unsigned total,float q) {
        unsigned rank=std::max(1u,unsigned(std::ceil(total*q)));
        for(size_t i=0;i<bins.size();++i) {
            if(bins[i]>=rank) return i/255.f;
            rank-=bins[i];
        }
        return 0.f;
    };
    unsigned n=width*height;
    float dark=quantile(light,n,.15f),mid=quantile(light,n,.50f);
    float upper=quantile(light,n,.85f),white=quantile(peak,n,.995f);
    if(white<=.004f || dark>=.999f) return base;
    const float night=tone::smooth((.24f-mid)/.17f)*tone::smooth((.48f-upper)/.28f);
    const float shadows=tone::smooth((.39f-dark)/.31f);
    const float backlit=shadows*tone::smooth((upper-.50f)/.32f);
    const float headroom=tone::smooth((.97f-white)/.22f);
    const float flat=tone::smooth((.72f-(upper-dark))/.48f);
    const float vivid=quantile(color,visible,.9f);
    const float intense=tone::smooth((vivid-.6f)/.25f);
    const float daylight=1-night;
    // Opening deep colored shadows can drive a weak channel to zero. Keep a
    // modest lift in low-key scenes, but preserve the full backlight correction.
    const float shadowDetail=tone::smooth((dark-.06f)/.10f);
    Edits result=base;
    if(raw) {
        // Aim for bounded absolute settings. Keep stronger or opposite manual
        // choices, in particular the window protection chosen by RAW Auto.
        auto raise=[](float& value,float goal) {
            if(value>=0) value=std::max(value,std::round(goal));
        };
        const float floor=quantile(light,n,.02f);
        const float span=quantile(light,n,.98f)-floor;
        // A nearly uniform patch has no reliable contrast to recover.
        const float signal=standard ? tone::smooth((span-.025f)/.10f) : 1.f;
        if(!signal) return base;
        const float body=tone::smooth((upper-.18f)/.36f)*signal;
        const float strength=body*(1-.55f*intense);
        const float room=tone::smooth((.94f-upper)/.26f);
        if(!base.exposure) result.exposure=.01f*std::round(12*room*daylight*shadows*signal);
        // Veiling light lifts the floor and compresses both color and tone.
        // Taper off for bright paper and warm subjects. Keep manual dehaze.
        float veil=0;
        if(standard && visible) {
            veil=body*tone::smooth((floor-.22f)/.34f)*tone::smooth((.87f-floor)/.16f)*
                 tone::smooth((.60f-span)/.32f)*tone::smooth((.68f-vivid)/.32f)*(1-.8f*warm/visible);
            if(!base.dehaze) result.dehaze=std::round(36*veil);
        }
        raise(result.contrast,(7+10*flat)*strength+12*veil);
        raise(result.shadows,(4*shadows+5*backlit)*body);
        raise(result.whites,10*headroom*body);
        if(result.blacks<=0)
            result.blacks=std::min(result.blacks,-std::round(8*strength*tone::smooth(floor/.16f)));
        raise(result.texture,12*body);
        raise(result.clarity,(10+10*flat)*body);
        if(visible && !base.monochrome && base.look!=Look::mono &&
           !(is_film_mono(base.look) && base.look_amount>=100))
            raise(result.vibrance,14*strength*tone::smooth(vivid/.08f)*(1-.65f*warm/visible));
        return result;
    }
    // Add small, bounded deltas. A pronounced manual choice reduces the
    // automatic contribution instead of being reset to a scene preset.
    auto adjust=[](float& value,float delta) {
        value=std::clamp(value+std::round(delta*(1-std::abs(value)*.01f)),-100.f,100.f);
    };
    float ev=std::clamp((.46f-mid)*.85f,-.12f,.25f);
    if(ev>0) ev*=headroom*(.20f+.80f*daylight)*(1-intense);
    result.exposure=std::clamp(base.exposure+std::round(ev*100)*.01f,-5.f,5.f);
    adjust(result.contrast,12*flat*daylight*(.25f+.75f*headroom)*(1-.75f*intense));
    const float lift=.25f+.75f*std::max(shadowDetail,backlit);
    adjust(result.shadows,shadows*(4+24*daylight*lift)+13*backlit);
    float protection=(1-headroom)*(.4f+.6f*tone::smooth(12.f*bright/n));
    adjust(result.highlights,-18*protection);
    if(base.modern && base.v3) adjust(result.whites,-5*protection);
    if(visible && !base.monochrome && base.look!=Look::mono &&
       !(base.process>=11 && is_film_mono(base.look) && base.look_amount>=100)) {
        float boost=tone::smooth(vivid/.08f)*tone::smooth((.88f-vivid)/.52f);
        // Leave scenes with a large near-black region alone: a global boost
        // there would amplify dark chroma noise along with muted colors.
        adjust(result.vibrance,16*boost*(1-.75f*warm/visible)*daylight*shadowDetail);
    }
    return result;
}

Edits natural_amount(const Edits& base,const Edits& target,float percent) {
    if(!std::isfinite(percent)) throw std::invalid_argument("自然增強強度無效");
    Edits result=base;
    float t=std::clamp(percent,0.f,100.f)*.01f;
    for(auto field:{&Edits::exposure,&Edits::contrast,&Edits::highlights,
                    &Edits::shadows,&Edits::whites,&Edits::blacks,&Edits::vibrance,
                    &Edits::texture,&Edits::clarity,&Edits::dehaze})
        result.*field=std::lerp(base.*field,target.*field,t);
    return result;
}
} // namespace dd
