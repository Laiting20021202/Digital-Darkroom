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

struct Basic {
    RGB gain;
    float contrast, shadows, highlights, whites, blacks, saturation, vibrance, knee;
    bool shaping, chroma;
    explicit Basic(const Edits& e,bool balanced=false) {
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
        shaping=contrast || shadows || whites || blacks || highlights;
        chroma=saturation || vibrance;
    }

    float tone(float x,float ceiling) const {
        if(blacks) {
            const float mask=.055f/(x+.055f);
            x=std::max(0.f,x+blacks*mask*mask);
        }
        if(shadows && x<.20f) {
            float t=1-5*x;
            x*=1+shadows*t*t;
        }
        if(contrast) x*=1+contrast*(x-.18f)/(x+.18f);
        if(whites && x>.28f) {
            float t=x-.28f;
            x+=whites*t*t/(x+.1f);
        }
        if(ceiling>1) {
            // Reserve the SDR shoulder for display. In scene light the upper
            // slope remains positive, even with Highlights at its minimum.
            if(highlights && x>.18f) {
                float d=x-.18f;
                x+=.8f*highlights*d*(d/(d+.82f));
            }
            return x;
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
            float adjusted=tone(y,ceiling);
            if(y<=1e-10f) return {adjusted,adjusted,adjusted};
            float f=adjusted/y;
            c={c.r*f,c.g*f,c.b*f};
            y=adjusted;
        }
        if(chroma) {
            float amount=saturation;
            if(vibrance) {
                float range=c.high()-c.low();
                float relative=unit(range/std::max(.001f,c.high()));
                // Protect warm skin hues and taper the boost on vivid colors.
                float warm=smooth((c.r-c.g)/(.001f+range)*4)*smooth((c.g-c.b)/(.001f+range)*4);
                float weight=(1-.84f*relative)*(1-.60f*warm);
                amount=(1+amount)*(1+vibrance*weight)-1;
            }
            if(amount>0 && y>0 && y<ceiling) {
                float used=unit(std::max((c.high()-y)/(ceiling-y),(y-c.low())/y));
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
        if(ceiling==1 && (c.high()>1 || c.low()<0)) return compress(c,y,.995f);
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
void balanced_span(const float* src,int count,const Edits& e,std::uint16_t* out);
void hdr_span(const float* src,int count,const Edits& e,int x,int y,
              float* linear,std::uint16_t* display,bool balanced=false);

} // namespace dd::tone
