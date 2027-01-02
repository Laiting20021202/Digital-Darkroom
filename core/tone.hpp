#pragma once

#include "image.hpp"
#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace dd::tone {

inline float unit(float x) { return std::clamp(x,0.f,1.f); }
inline float smooth(float x) { x=unit(x); return x*x*(3-2*x); }

struct RGB {
    float r,g,b;
    float luma() const { return .2126f*r+.7152f*g+.0722f*b; }
    float high() const { return std::max({r,g,b}); }
    float low() const { return std::min({r,g,b}); }
    RGB around(float center,float scale) const {
        return {center+(r-center)*scale,center+(g-center)*scale,center+(b-center)*scale};
    }
};

// D65 linear sRGB <-> BT.2020 primaries. Express differences relative
// to green to keep the gray axis exact through a round trip.
inline RGB wide_rgb(RGB c) {
    float r=c.r-c.g,b=c.b-c.g;
    return {c.g+.62740390f*r+.04331307f*b,
            c.g+.06909729f*r+.01136232f*b,
            c.g+.01639144f*r+.89559525f*b};
}
inline RGB srgb(RGB c) {
    float r=c.r-c.g,b=c.b-c.g;
    return {c.g+1.660491f*r-.0728499f*b,
            c.g-.1245505f*r-.0083494f*b,
            c.g-.0181508f*r+1.1187297f*b};
}

// Move chroma along a single hue ray. A rational shoulder keeps distinct
// colors near the display boundary instead of clipping channels separately.
inline RGB compress(RGB c,float y,float knee) {
    if(y<=0) return {0,0,0};
    if(y>=1) return {1,1,1};
    float dist=std::max((c.high()-y)/(1-y),(y-c.low())/y);
    if(dist<=knee) return c;
    float excess=dist-knee;
    return c.around(y,(knee+excess*(1-knee)/(1-knee+excess))/dist);
}

// Only the destination knows which negative/over-white channels matter.
inline RGB destination(RGB c,Space space,float ceiling) {
    if(!std::isfinite(c.r) || !std::isfinite(c.g) || !std::isfinite(c.b))
        throw std::invalid_argument("非有限的輸出色彩");
    if(c.low()>=0 && c.high()<=ceiling) return c;
    // A float matrix round trip can land a few ULPs outside the gamut.
    // Do not engage the chroma shoulder for that numerical residue alone.
    constexpr float epsilon=5e-7f;
    if(ceiling==1 && c.low()>=-epsilon && c.high()<=1+epsilon)
        return {unit(c.r),unit(c.g),unit(c.b)};
    if(ceiling>1) {
        float k=c.high()>ceiling ? ceiling/c.high():1;
        return {std::clamp(c.r*k,0.f,ceiling),std::clamp(c.g*k,0.f,ceiling),std::clamp(c.b*k,0.f,ceiling)};
    }
    float y=space==Space::p3 ? .228975f*c.r+.691739f*c.g+.079286f*c.b :
            space==Space::adobe ? .297345f*c.r+.627364f*c.g+.075291f*c.b : c.luma();
    // Reserve more code values for very dark chroma. With a fixed narrow
    // shoulder even a positive channel can quantize to 0 in a 16-bit file.
    return compress(c,y,.995f-.08f*smooth(1-y/.004f));
}

// Four overlapping, compact adjustments in display luminance, dark to light.
// Each polynomial has a positive derivative even at full strength.
struct Parametric {
    struct Zone { float start,inv,scale; };
    std::array<Zone,4> zone{};
    int count=0;
    explicit Parametric(const Edits& e) {
        auto [a,b,c]=e.splits;
        if(!(a>=1 && a<b && b<c && c<=99)) throw std::invalid_argument("參數曲線分界無效");
        if(e.process<11) return;
        float edge[]{0,a*.01f,b*.01f,c*.01f,1};
        for(int i=0;i<4;++i) if(e.parametric[i]) {
            if(!(std::abs(e.parametric[i])<=100)) throw std::invalid_argument("參數曲線強度無效");
            float lo=i ? .5f*(edge[i-1]+edge[i]):0;
            float hi=i<3 ? .5f*(edge[i+1]+edge[i+2]):1;
            zone[count++]={lo,1/(hi-lo),.026f*e.parametric[i]*(hi-lo)};
        }
    }
    float operator()(float x) const {
        for(int i=0;i<count;++i) {
            auto [start,inv,scale]=zone[i];
            float t=unit((x-start)*inv),w=t*(1-t);
            x+=scale*w*w;
        }
        return x;
    }
};

// Free points use nonuniform, slope-limited cubic Hermite interpolation.
// Coefficients are prepared once per span. Repeated x positions are invalid.
struct PointCurve {
    struct Segment { float x, inv, a,b,c,d; };
    std::array<Segment,15> spans;
    int count=0;
    float end=1;
    void prepare(const Points& p) {
        if(p.empty()) return;
        if(p.size()<2 || p.size()>16 || p.front().x!=0 || p.back().x!=1)
            throw std::invalid_argument("曲線端點或數量無效");
        std::array<float,16> slopes{};
        for(size_t i=0;i<p.size();++i) {
            if(!(p[i].y>=0 && p[i].y<=1)) throw std::invalid_argument("曲線輸出值無效");
            if(i==0) continue;
            float interval=p[i].x-p[i-1].x;
            if(!(interval>=1e-6f)) throw std::invalid_argument("曲線節點順序無效");
            auto& s=spans[i-1];
            s.x=p[i-1].x; s.inv=1/interval; s.a=p[i-1].y;
            float right=(p[i].y-s.a)*s.inv;
            if(i==1) slopes[0]=right;
            else {
                float left=slopes[i-1];
                float previous=p[i-1].x-p[i-2].x;
                float a=2*interval+previous, b=interval+2*previous;
                slopes[i-1]=left*right<=0 ? 0 : (a+b)/(a/left+b/right);
            }
            slopes[i]=right;
        }
        count=int(p.size())-1; end=p.back().y;
        for(int i=0;i<count;++i) {
            auto& s=spans[i];
            float d=p[i+1].y-p[i].y, t=slopes[i+1]/s.inv;
            s.b=slopes[i]/s.inv;
            s.c=3*d-2*s.b-t;
            s.d=s.b+t-2*d;
        }
    }
    float operator()(float x) const {
        if(!count) return x;
        if(x>=1) return end;
        int i=0;
        while(i+1<count && x>=spans[i+1].x) ++i;
        const auto& s=spans[i];
        float t=(x-s.x)*s.inv;
        return unit(s.a+t*(s.b+t*(s.c+t*s.d)));
    }
};

// Original scene-linear interpretations, not measured stock responses.
// Color coefficients act on R-G and B-G differences in BT.2020. Neutral
// samples have zero differences, so a profile never tints a gray ramp.
struct FilmStock {
    float mid,contrast,toe,shoulder;
    float saturation=0,rg_from_bg=0,bg_from_rg=0,shade=0,sun=0;
    float red=0,blue=0; // monochrome sensitivities, green is the remainder
};

struct Film {
    static constexpr FilmStock stocks[]{
        // mid, contrast, toe, shoulder, saturation, RG<-BG, BG<-RG, shade, sun
        { .070f,-.040f, .12f,.22f, -.12f,-.050f,-.060f, .010f, .100f}, // Portra 160
        { .038f, .055f, .14f,.29f, -.04f,-.075f,-.040f,-.055f, .125f}, // Portra 400
        { .008f, .105f, .22f,.36f, -.15f,-.045f, .035f,-.120f, .160f}, // Portra 800
        { .085f,-.080f, .16f,.24f, -.18f, .120f,-.105f,-.085f, .015f}, // Pro 400H
        { .055f, .075f, .04f,.29f,  .12f,-.115f, .025f, .075f, .180f}, // Gold 200
        { .022f, .150f, .03f,.36f,  .20f, .025f, .100f,-.040f, .105f}, // Ultramax 400
        {-.025f, .090f, .09f,.26f,  .09f, .160f,-.060f,-.095f, .030f}, // Superia 400
        { .040f, .015f, .05f,.22f, -.02f, .105f,-.120f, .005f, .085f}, // C200
        {-.012f, .190f,-.02f,.37f,  .25f,-.090f, .075f, .005f, .045f}, // Ektar 100
        {-.048f, .240f,-.06f,.39f,  .34f, .095f,-.120f,-.055f, .015f}, // Velvia 50
        {-.010f, .125f,-.02f,.28f,  .11f, .030f,-.025f,-.050f,-.015f}, // Provia 100F
        { .045f,-.015f, .03f,.19f, -.04f, .030f, .080f,-.020f, .065f}, // Astia 100F
        {-.025f, .105f, .16f,.36f, -.09f,-.155f, .105f,-.260f,-.040f}, // 800T
        { .018f,-.090f, .18f,.25f, -.16f,-.130f, .060f,-.145f, .175f}, // Vision3 250D
        {-.045f,-.035f, .25f,.31f, -.21f,-.100f, .155f,-.230f, .090f}, // Vision3 500T
        {-.030f, .205f,-.03f,.33f,  .15f,-.135f, .165f, .030f, .140f}, // Kodachrome 64
        {-.020f, .215f,-.04f,.35f, 0,0,0,0,0,.390f, .035f}, // Tri-X 400
        { .035f, .070f, .12f,.27f, 0,0,0,0,0,.295f, .135f}, // HP5 Plus
        { .010f, .150f, .00f,.32f, 0,0,0,0,0,.205f, .060f}, // ACROS 100
        {-.035f,-.035f, .29f,.33f, 0,0,0,0,0,.330f, .205f}  // Delta 3200
    };
    static constexpr int first=int(Look::portra160);
    static_assert(first+std::size(stocks)==last_look+1);
    const FilmStock* stock=nullptr;
    float strength=0;
    explicit Film(const Edits& e) {
        if(e.process<11 || int(e.look)<first || int(e.look)>last_look || !(e.look_amount>0)) return;
        stock=&stocks[int(e.look)-first];
        strength=std::min(2.f,e.look_amount*.01f);
    }
    RGB apply(RGB c) const {
        const auto& s=*stock;
        const auto w=wide_rgb(c);
        float rg=w.r-w.g,bg=w.b-w.g;
        if(s.red) {
            float gray=w.g+s.red*rg+s.blue*bg;
            c=c.around(gray,1-std::min(1.f,strength));
        } else {
            float y=c.luma(),range=w.high()-w.low();
            // Fade dye crossover near black, highlights, warm skin and the
            // gamut boundary. Warmth is relative to chroma, not an RGB bias.
            float inv=1/(range+.0001f);
            float skin=smooth(5*rg*inv)*smooth(-5*bg*inv);
            float weight=strength*(1-.76f*skin)*smooth(y/.012f)/(1+y*y);
            weight*=.3f+.7f*smooth(w.low()/std::max(.001f,.6f*y));
            float warm=range*(s.shade+(s.sun-s.shade)*smooth(y/.36f));
            float r=weight*(s.saturation*rg+s.rg_from_bg*bg+warm);
            float b=weight*(s.saturation*bg+s.bg_from_rg*rg-warm);
            float g=-.2627002f*r-.0593017f*b;
            auto delta=srgb({g+r,g,g+b});
            c={c.r+delta.r,c.g+delta.g,c.b+delta.b};
        }
        // Positive slopes through the toe, pivot and shoulder, including
        // over-white scene values. No clamping to the SDR display interval.
        float y=c.luma();
        if(!(y>0)) return c;
        float scale=1+strength*(s.mid+s.contrast*(y-.18f)/(y+.18f)+s.toe*.026f/(y+.026f));
        // Taper toe lift at the noise floor to avoid amplifying near-black casts.
        if(y<.012f && scale>1) scale=1+(scale-1)*smooth(y/.012f);
        float d=y*scale-.46f;
        if(d>0) scale-=strength*s.shoulder*(d/y)*(d/(d+.35f));
        return {c.r*scale,c.g*scale,c.b*scale};
    }
};

inline float hue(RGB c,float range);

struct Basic {
    Film film;
    const CameraReference* reference=nullptr;
    RGB gain;
    float contrast, shadows, highlights, whites, blacks, saturation, vibrance, knee;
    bool shaping, chroma, wide, raw_base, highlight_curve, standard;
    explicit Basic(const Edits& e,bool balanced=false,bool raw=true,const CameraReference* camera=nullptr): film(e) {
        wide=e.process>=11;
        raw_base=wide && raw && e.raw_base;
        highlight_curve=raw_base && e.highlight_curve;
        standard=raw_base && e.raw_standard && !e.camera_match && !e.hdr;
        if(raw_base && e.camera_match && camera && camera->valid) reference=camera;
        gain={std::exp2(e.temperature*.006f+e.tint*.002f),std::exp2(-e.tint*.004f),
              std::exp2(-e.temperature*.006f+e.tint*.002f)};
        if(balanced) gain={1,1,1};
        float k=std::exp2(e.exposure)/gain.luma();
        gain={gain.r*k,gain.g*k,gain.b*k};
        contrast=e.contrast*.0085f;
        shadows=std::exp2(e.shadows*.015f)-1;
        whites=e.whites*.006f; blacks=e.blacks*.0002f;
        highlights=e.highlights*.01f;
        knee=1-.82f*std::sqrt(std::abs(highlights));
        bool mono=e.monochrome || (e.process>=10 && e.look==Look::mono);
        saturation=mono?0:e.saturation*.01f;
        vibrance=mono?0:e.vibrance*.01f;
        if(e.process>=10 && e.look==Look::color) {
            // A restrained S curve and preferential boost to muted colors.
            float strength=e.look_amount*.01f;
            contrast+=.10f*strength*(1-std::abs(contrast));
            if(!mono) vibrance+=.18f*strength*(1-std::abs(vibrance));
        }
        shaping=raw_base || contrast || shadows || whites || blacks || highlights;
        chroma=saturation || vibrance;
    }

    float tone(float x,float ceiling,float peak_ratio=1) const {
        if(blacks) {
            const float mask=.055f/(x+.055f);
            x=std::max(0.f,x+blacks*mask*mask);
        }
        if(shadows && x<(raw_base?.32f:.20f)) {
            float t=1-(raw_base?3.125f:5.f)*x;
            x*=1+shadows*t*t;
        }
        if(contrast) x*=1+contrast*(x-.18f)/(x+.18f);
        if(whites && x>.28f) {
            float t=x-.28f;
            x+=whites*t*t/(x+.1f);
        }
        if(ceiling>1 || raw_base) {
            if(ceiling==1 && highlight_curve && highlights && x>.08f) {
                // A unit slope at the pivot and a positive slope all the
                // way past scene white keep bright levels distinguishable.
                float d=x-.08f;
                if(highlights<0) {
                    float k=-highlights*(10-180*highlights);
                    x=.08f+2*d/(1+std::sqrt(1+k*d));
                } else x+=1.6f*highlights*d*d/(d+.18f);
            } else if(highlights && x>.18f) {
                float d=x-.18f;
                x+=.8f*highlights*d*(d/(d+(raw_base?.30f:.82f)));
            }
            if(ceiling>1) return x;
            // Camera rendering in linear light. A soft toe, rising midtone
            // contrast and asymptotic white with positive slope for x >= 0.
            // Float scene export retains the headroom above display white.
            return x*(.35f+36*x)/(1+x*(3.4f+36*x*peak_ratio));
        }
        // Both directions work on the same luminance range. The shoulder
        // below also separates over-white levels when lowering highlights.
        if(highlights && x>.18f && x<1) {
            float t=(x-.18f)/.82f;
            float w=t*(1-t);
            x+=2.2f*highlights*w*w;
        }
        if(x>knee && highlights<0) {
            float t=x-knee;
            x=knee+t*(1-knee)/(1-knee+t);
        }
        return x;
    }

    RGB apply(const float* src,float ceiling=1) const {
        RGB c{src[0]*gain.r,src[1]*gain.g,src[2]*gain.b};
        if(film.stock && !raw_base) c=film.apply(c);
        if(!shaping && !chroma) return c;
        float y=c.luma();
        // A camera matrix can give a near-black pixel negative luminance
        // despite a real signal in one channel. Keep its positive component.
        if(c.low()<0) {
            RGB positive{std::max(c.r,0.f),std::max(c.g,0.f),std::max(c.b,0.f)};
            float floor=positive.luma()*.15f;
            if(y<floor) {
                float delta=floor-y;
                c={c.r+delta,c.g+delta,c.b+delta};
                y=floor;
            }
        }
        if(shaping) {
            // Luminance alone can drive coloured lamps almost white at the
            // display boundary. Ease the peak on the same hue ray instead.
            float peak_ratio=1, pale=0;
            if(raw_base && ceiling==1 && y>0) {
                pale=smooth((.70f-(c.high()-c.low())/c.high())/.60f);
                peak_ratio+=.85f*(1-pale)*std::clamp(c.high()/y-1,0.f,5.f);
            }
            float adjusted=tone(y,ceiling,peak_ratio);
            // A display rendering, after calibration and before film. Increase
            // midtone separation without moving black or driving lamps to white.
            if(standard && ceiling==1) {
                float t=adjusted;
                float lift=(.40f*smooth((t-.065f)/.36f)-.075f)*(1-smooth((t-.53f)/.45f));
                adjusted+=t*(1-t)*lift;
            }
            if(y<=1e-10f) return {adjusted,adjusted,adjusted};
            float f=adjusted/y;
            c={c.r*f,c.g*f,c.b*f};
            y=adjusted;
            if(pale && y>.52f) c=c.around(y,1-.85f*pale*smooth((y-.52f)/.48f));
            if(reference && ceiling==1) {
                std::array<float,3> v{c.r,c.g,c.b},q{};
                for(int k=0;k<3;++k) q[k]=reference->map(std::sqrt(unit(v[k])),k);
                RGB mapped{q[0],q[1],q[2]};
                float range=mapped.high()-mapped.low();
                if(range>.07f) {
                    float h=hue(mapped,range)/60;
                    int i=std::min(5,int(h));
                    float strength=smooth((range-.07f)/.28f);
                    for(int k=0;k<3;++k) {
                        float diff=std::lerp(reference->colors[i][k],reference->colors[(i+1)%6][k],h-i);
                        q[k]+=diff*strength*unit(8*q[k]*(1-q[k]));
                    }
                }
                for(int k=0;k<3;++k) if(v[k]>0 && v[k]<1) v[k]=q[k]*q[k];
                c={v[0],v[1],v[2]};
                y=c.luma();
            }
        }
        const bool color_base=standard && ceiling==1;
        if(chroma || color_base) {
            float amount=saturation;
            if(vibrance || color_base) {
                float range=c.high()-c.low();
                float relative=unit(range/std::max(.001f,c.high()));
                // Protect warm skin hues and taper the boost on vivid colors.
                float warm=smooth((c.r-c.g)/(.001f+range)*4)*smooth((c.g-c.b)/(.001f+range)*4);
                float weight=(1-.84f*relative)*(1-.60f*warm);
                amount=(1+amount)*(1+vibrance*weight)-1;
                if(color_base) {
                    // Keep near-neutral noise, skin and already vivid channels
                    // out of the boost. Share the manual gamut shoulder below.
                    float color=smooth((relative-.10f)/.26f)*(1-smooth((relative-.69f)/.30f));
                    float light=smooth(y/.065f)*(1-smooth((y-.43f)/.45f));
                    amount=(1+amount)*(1+.13f*color*light*(1-.45f*warm))-1;
                }
            }
            if(amount>0 && y>0 && y<ceiling) {
                if(wide) amount*=.65f+.35f*smooth(y/.015f);
                float used=unit(std::max((c.high()-y)/(ceiling-y),(y-c.low())/y));
                if(wide) {
                    RGB limit=wide_rgb(c);
                    float roomy=unit(std::max((limit.high()-y)/(ceiling-y),(y-limit.low())/y));
                    // Keep deep shadow noise from acquiring saturated color.
                    used=std::lerp(used,roomy,smooth(y/.008f));
                }
                // Preserve full slider strength in the interior. A rational
                // shoulder joins the linear part with matching slope and
                // maps the gamut boundary to itself without a hard stop.
                const float k=.60f/(1+amount);
                if(used>k) {
                    float excess=used-k;
                    float mapped=.60f+(1+amount)*excess/(1+amount*excess/.40f);
                    amount=std::max(0.f,mapped/used-1);
                }
            }
            c=c.around(y,1+amount);
        }
        if(raw_base && film.stock) return film.apply(c);
        if(!wide && ceiling==1 && (c.high()>1 || c.low()<0)) return compress(c,y,.995f);
        return c;
    }
};

inline float hue(RGB c,float range) {
    float hi=c.high();
    float h=hi==c.r ? (c.g-c.b)/range : hi==c.g ? (c.b-c.r)/range+2 : (c.r-c.g)/range+4;
    return 60*(h<0 ? h+6 : h);
}

inline RGB wheel(float h) {
    h/=60;
    if(h<0) h+=6;
    if(h>=6) h-=6;
    return {unit(std::abs(h-3)-1),unit(2-std::abs(h-2)),unit(2-std::abs(h-4))};
}

constexpr float centers[]{0,30,60,120,180,240,270,320,360};
inline int band(float h) {
    int i=0;
    while(i<7 && h>centers[i+1]) ++i;
    return i;
}

struct Mixer {
    std::array<Hsl,8> bands;
    explicit Mixer(const std::array<Hsl,8>& in) : bands(in) {
        // Hue interpolation mixes linear and smoothstep, slope <= 1.15.
        // Bound inward shifts so even opposing adjustments stay ordered.
        for(auto& b:bands) b.hue*=.3f;
        for(int i=0;i<8;++i) {
            float& a=bands[i].hue;
            float& b=bands[(i+1)%8].hue;
            float inward=std::max(0.f,a)-std::min(0.f,b);
            float limit=(centers[i+1]-centers[i])*.78f;
            if(inward>limit) {
                if(a>0) a*=limit/inward;
                if(b<0) b*=limit/inward;
            }
        }
    }
    RGB apply(RGB c,bool mono,float gray) const {
        const float hi=c.high(),lo=c.low(),delta=hi-lo;
        if(delta<1e-5f) return mono?RGB{gray,gray,gray}:c;
        const float h=hue(c,delta);
        int i=band(h);
        const auto &a=bands[i], &b=bands[(i+1)%8];
        if(a==Hsl{} && b==Hsl{}) return mono?RGB{gray,gray,gray}:c;
        const float u=(h-centers[i])/(centers[i+1]-centers[i]);
        const float t=smooth(u);
        const float lift=std::lerp(a.luminance,b.luminance,t)*.005f*smooth(delta*12);
        if(mono) {
            gray+=lift*(lift>0 ? 1-gray:gray);
            return {gray,gray,gray};
        }
        float l=(hi+lo)*.5f;
        float s=unit(delta/std::max(1e-6f,1-std::abs(2*l-1)));
        const float ds=std::lerp(a.saturation,b.saturation,t)*.01f;
        s*=ds>0 ? (1+2*ds)/(1+2*ds*s) : 1+ds;
        l+=lift*(lift>0 ? 1-l:l);
        float range=s*(1-std::abs(2*l-1));
        float base=l-range*.5f;
        auto v=wheel(h+std::lerp(a.hue,b.hue,std::lerp(u,t,.30f)));
        return {base+range*v.r,base+range*v.g,base+range*v.b};
    }
};

// Compose signed color offsets with zero weighted luma. Overlap controls the
// transition width, balance moves both boundaries without shifting the endpoints.
struct Grading {
    struct Tint { RGB c; float light; };
    std::array<Tint,4> colors;
    float offset, width;
    explicit Grading(const Edits& e) {
        offset=.21f*e.balance*.01f;
        width=.055f+.0022f*e.blend;
        for(int i=0;i<4;++i) {
            const auto& g=e.grades[i];
            auto h=wheel(g.hue);
            float y=h.luma(),s=g.saturation*.004f;
            colors[i]={{(h.r-y)*s,(h.g-y)*s,(h.b-y)*s},g.luminance*.0035f};
        }
    }
    RGB apply(RGB c) const {
        float y=unit(c.luma());
        float x=y+offset*(4*y*(1-y));
        float dark=smooth(.5f+(.33f-x)/(2*width));
        float bright=smooth(.5f+(x-.67f)/(2*width));
        float weights[4]{dark,1-dark-bright,bright,1};
        const RGB original=c;
        float falloff=4*y*(1-y), delta=0;
        for(int i=0;i<4;++i) {
            float w=weights[i]*falloff;
            const auto& t=colors[i];
            c.r+=w*t.c.r; c.g+=w*t.c.g; c.b+=w*t.c.b;
            delta+=w*t.light;
        }
        c.r+=delta; c.g+=delta; c.b+=delta;
        if(c.r==original.r && c.g==original.g && c.b==original.b) return original;
        return compress(c,unit(y+delta),.95f);
    }
};

// Both full-float export and the display rendition consume the same edited row.
void wide_span(const float* src,int count,const Edits& e,int x,int y,bool balanced,
               bool hdr_output,float* linear,std::uint16_t* out,const CameraReference* camera=nullptr);
void balanced_span(const float* src,int count,const Edits& e,std::uint16_t* out);
void hdr_span(const float* src,int count,const Edits& e,int x,int y,
              float* linear,std::uint16_t* display,bool balanced=false);

} // namespace dd::tone
