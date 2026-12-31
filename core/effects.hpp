#pragma once

#include "detail.hpp"

namespace dd::effects {
using detail::RGB;

// Direct-mapped within one render span. Neighboring kernels and fractional
// coordinates often request the same filtered source pixel multiple times.
// Never retain a cached value across calls, since Image.rgb may be mutable.
template<int N>
class PixelCache {
    struct Entry { int key=-1; RGB value; };
    std::array<Entry,N> entries;
public:
    template<class Read>
    RGB get(int x,int y,int width,Read read) {
        auto& e=entries[(x*17u+y*47u)%N];
        int key=y*width+x;
        if(e.key!=key) { e.value=read(x,y); e.key=key; }
        return e.value;
    }
};

inline float luma(RGB p) {
    return .2126f*p[0]+.7152f*p[1]+.0722f*p[2];
}

inline float smooth(float t) {
    t=std::clamp(t,0.f,1.f);
    return t*t*(3-2*t);
}

// Source effects are sampled through the same accessor as clone/heal, including
// outside a crop. Every neighbor comes directly from the underlying detail stage.
class Filter {
    const Edits& e;
    int w,h,fine,wide;
    float center_x,center_y,inverse_radius2;

    static float fringe(RGB p) {
        return std::min(p[0],p[2])>p[1] ? std::min(p[0],p[2])-p[1] :
               std::min(0.f,std::max(p[0],p[2])-p[1]);
    }
public:
    Filter(const Edits& settings,int width,int height)
        : e(settings), w(width), h(height),
          fine(std::clamp((std::max(w,h)+800)/1600,1,5)),
          wide(std::clamp((std::max(w,h)+100)/200,4,32)),
          center_x(.5f*(w-1)),center_y(.5f*(h-1)),
          inverse_radius2(1/std::max(1.f,center_x*center_x+center_y*center_y)) {
        for(float v:{e.texture,e.clarity,e.dehaze,e.vignette,e.shading})
            if(!(std::abs(v)<=100)) throw std::invalid_argument("效果參數無效");
        for(float v:{e.defringe,e.grain})
            if(!(v>=0 && v<=100)) throw std::invalid_argument("效果強度無效");
    }

    bool active() const { return e.texture || e.clarity || e.dehaze || e.defringe || e.shading; }

    template<class Pixel>
    RGB apply(int x,int y,RGB c,Pixel pixel) const {
        auto at=[&](int i,int j) {
            return pixel(std::clamp(x+i,0,w-1),std::clamp(y+j,0,h-1));
        };
        const float level=luma(c), light=std::max(0.f,level);
        if(e.defringe) {
            // Restrict correction to narrow green or purple excursions across
            // a luminance edge. A solid colored region touching an edge stays intact.
            float f=fringe(c);
            if(std::abs(f)>.006f) {
                auto across=[&](RGB a,RGB b) {
                    float sign=f>0 ? 1.f : -1.f;
                    float flank=std::max({0.f,sign*fringe(a),sign*fringe(b)});
                    return smooth((std::abs(luma(a)-luma(b))-.02f)/(.1f+.3f*light))*
                           smooth(1-(flank+.006f)/std::abs(f));
                };
                float strength=.01f*e.defringe*std::max(across(at(-1,0),at(1,0)),
                                                        across(at(0,-1),at(0,1)));
                for(auto& v:c) v+=strength*(level-v);
            }
        }

        float gain=1;
        if(e.texture || e.clarity || e.dehaze>0) {
            float floor=std::max(0.f,std::min({c[0],c[1],c[2]}));
            float dark=floor;
            // Sparse symmetric support keeps cost bounded as source size grows.
            // Suppress high-contrast transitions to limit visible light/dark halos.
            auto response=[&](int radius) {
                float sum=0,range=.06f+.6f*light;
                for(int j=-1;j<=1;++j) for(int i=-1;i<=1;++i) {
                    if(!i && !j) continue;
                    RGB p=at(i*radius,j*radius);
                    float d=level-luma(p);
                    sum+=d*(range*range)/(range*range+d*d);
                    if(e.dehaze>0 && radius!=fine) dark=std::min({dark,p[0],p[1],p[2]});
                }
                return sum*.125f;
            };
            if(e.texture) gain+=.013f*e.texture*response(fine)/(.034f+light);
            if(e.clarity || e.dehaze>0) {
                float coarse=.5f*(response(wide/2)+response(wide));
                gain+=.014f*e.clarity*coarse/(.09f+light);
            }
            // Invert a neutral atmospheric veil. Keep a transmission floor
            // and account for both local and central dark-channel estimates.
            if(e.dehaze>0) {
                float veil=.007f*e.dehaze*std::min(.60f,.5f*(floor+std::max(0.f,dark)));
                for(auto& v:c) v=(v-veil)/(1-veil/.85f);
            }
        }
        if(gain<1) gain=1/(2-gain); // Preserve the sign of near-black tones.
        if(e.dehaze<0) for(auto& v:c) v+=(-.003f*e.dehaze)*(.85f-v);
        if(e.shading) {
            float dx=x-center_x,dy=y-center_y;
            float r2=(dx*dx+dy*dy)*inverse_radius2;
            gain*=std::exp2(.02f*e.shading*r2);
        }
        for(auto& v:c) v*=gain;
        return c;
    }
};

// Creative vignette follows the final crop, unlike radial lens shading.
inline void vignette(float* line,int count,int x,int y,Size crop,float amount) {
    float dy=(2.f*y+1-crop.height)/crop.height;
    for(int i=0;i<count;++i) {
        float dx=(2.f*(x+i)+1-crop.width)/crop.width;
        float gain=std::exp2(.022f*amount*smooth((dx*dx+dy*dy-.12f)/1.75f));
        for(int k=0;k<3;++k) line[i*3+k]*=gain;
    }
}

// Reproducible triangular grain in encoded display space. No row-order state.
inline void grain(std::uint16_t* out,int count,int x,int y,float amount) {
    for(int i=0;i<count;++i) {
        std::uint32_t n=std::uint32_t(x+i)*0x9e3779b9u+std::uint32_t(y)*0x85ebca6bu+0xb5297a4du;
        n^=n>>16; n*=0x7feb352du; n^=n>>15; n*=0x846ca68bu; n^=n>>16;
        auto* p=out+3*i;
        float l=(p[0]+2*p[1]+p[2])/(4*65535.f);
        float noise=float(int(n&65535)-int(n>>16));
        int delta=int(std::round(.0032f*amount*l*(1-l)*noise));
        for(int k=0;k<3;++k) p[k]=std::uint16_t(std::clamp(p[k]+delta,0,65535));
    }
}
} // namespace dd::effects
