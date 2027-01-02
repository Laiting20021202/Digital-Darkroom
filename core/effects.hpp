#pragma once

#include "detail.hpp"
#include <optional>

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
    bool raw_base, raw_standard;
    const float* direct;
    int w,h,fine,wide;
    float center_x,center_y,inverse_radius2;
    mutable std::optional<PixelCache<512>> glow_cells;

    static float fringe(RGB p) {
        return std::min(p[0],p[2])>p[1] ? std::min(p[0],p[2])-p[1] :
               std::min(0.f,std::max(p[0],p[2])-p[1]);
    }
public:
    Filter(const Edits& settings,int width,int height,bool raw=true,const float* linear=nullptr,bool hdr_output=false)
        : e(settings), raw_base(raw && e.raw_base),
          raw_standard(raw_base && e.process>=11 && e.raw_standard && !e.camera_match && !e.hdr && !hdr_output),
          direct(linear), w(width), h(height),
          fine(std::clamp((std::max(w,h)+800)/1600,1,5)),
          wide(std::clamp((std::max(w,h)+100)/200,4,32)),
          center_x(.5f*(w-1)),center_y(.5f*(h-1)),
          inverse_radius2(1/std::max(1.f,center_x*center_x+center_y*center_y)) {
        if(e.glow) glow_cells.emplace();
        for(float v:{e.texture,e.clarity,e.dehaze,e.vignette,e.shading,e.ca_red,e.ca_blue,e.vig_round,e.glow_direction,e.glow_warmth})
            if(!(std::abs(v)<=100)) throw std::invalid_argument("效果參數無效");
        for(float v:{e.defringe,e.grain,e.glow,e.glow_threshold,e.glow_radius,e.vig_mid,e.vig_feather,e.vig_protect,e.grain_size,e.grain_rough})
            if(!(v>=0 && v<=100)) throw std::invalid_argument("效果強度無效");
    }

    bool manual() const {
        return (e.film_print && e.film_halo) || e.texture || e.clarity || e.dehaze || e.glow ||
               (e.geometry.optics && (e.defringe || e.shading || e.ca_red || e.ca_blue));
    }
    bool active() const { return raw_base || manual(); }

    // Cache only when no other stage needs the unmodified neighborhood.
    void cache_raw_detail(detail::Filter& filter) {
        if(raw_base && !filter.active() && !manual() && e.locals.empty()) {
            filter.raw_radius=wide/2;
            filter.raw_standard=raw_standard;
            raw_base=false;
        }
    }

    template<class Pixel>
    RGB apply(int x,int y,RGB c,Pixel pixel) const {
        auto at=[&](int i,int j) {
            return pixel(std::clamp(x+i,0,w-1),std::clamp(y+j,0,h-1));
        };
        float gain=1;
        if(raw_base) {
            float center=luma(c);
            gain=detail::raw_gain(center,wide/2,raw_standard,[&](int i,int j) {
                if(!direct) return center-luma(at(i,j));
                auto p=direct+3*(std::clamp(y+j,0,h-1)*w+std::clamp(x+i,0,w-1));
                return center-luma({p[0],p[1],p[2]});
            });
        }
        if(e.film_print && e.film_halo && x>=2*fine && y>=2*fine && x+2*fine<w && y+2*fine<h) {
            auto bright=[](RGB p){return std::clamp((luma(p)-.57f)*2.326f,0.f,1.f);};
            auto ring=[&](int s) {
                return bright(pixel(x-s,y))+bright(pixel(x+s,y))+bright(pixel(x,y-s))+bright(pixel(x,y+s));
            };
            float spill=e.film_halo*.00037f*std::max(0.f,(2*ring(fine)+ring(2*fine))/12-bright(c));
            c[0]+=spill; c[1]+=.22f*spill;
        }
        if(e.geometry.optics && (e.ca_red || e.ca_blue)) {
            auto shift=[&](int channel,float amount) {
                if(!amount) return;
                float u=std::clamp(x+(x-center_x)*amount*.0001f,0.f,float(w-1));
                float v=std::clamp(y+(y-center_y)*amount*.0001f,0.f,float(h-1));
                int i=int(u),j=int(v);
                auto sample=[&](int sx,int sy) {return at(i-x+sx,j-y+sy)[channel];};
                c[channel]=std::lerp(std::lerp(sample(0,0),sample(1,0),u-i),
                                     std::lerp(sample(0,1),sample(1,1),u-i),v-j);
            };
            shift(0,e.ca_red); shift(2,e.ca_blue);
        }
        const float level=luma(c), light=std::max(0.f,level);
        if(e.geometry.optics && e.defringe) {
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

        if(e.texture || e.clarity) {
            // A compact biweight rejects a strong edge from both sides. Use the
            // darker level to keep the threshold symmetric across a silhouette.
            auto response=[&](int radius) {
                float sum=0;
                for(int j=-1;j<=1;++j) for(int i=-1;i<=1;++i) {
                    if(!i && !j) continue;
                    float other=luma(at(i*radius,j*radius));
                    float d=level-other;
                    float range=.05f+.3f*std::clamp(other,0.f,light);
                    float weight=std::max(0.f,1-d*d/(range*range));
                    sum+=d*weight*weight;
                }
                return sum*.125f;
            };
            if(e.texture) gain+=.013f*e.texture*response(fine)/(.034f+light);
            if(e.clarity) {
                float coarse=.5f*(response(wide/2)+response(wide));
                gain+=.014f*e.clarity*coarse/(.09f+light);
            }
        }
        if(e.dehaze>0) {
            // Only the neutral component at this pixel can be atmospheric veil.
            // A neighborhood minimum projects dark outlines into nearby sky.
            float veil=.007f*e.dehaze*std::clamp(std::min({c[0],c[1],c[2]}),0.f,.60f);
            for(auto& v:c) v=(v-veil)/(1-veil/.85f);
        }
        if(gain<1) gain=1/(2-gain); // Preserve the sign of near-black tones.
        if(e.dehaze<0) for(auto& v:c) v+=(-.003f*e.dehaze)*(.85f-v);
        if(e.geometry.optics && e.shading) {
            float dx=x-center_x,dy=y-center_y;
            float r2=(dx*dx+dy*dy)*inverse_radius2;
            gain*=std::exp2(.02f*e.shading*r2);
        }
        for(auto& v:c) v*=gain;
        if(e.glow) {
            float radius=std::max(1.f,wide*(.05f+.0095f*e.glow_radius));
            float sx=radius*(1+std::max(0.f,e.glow_direction)*.015f);
            float sy=radius*(1-std::min(0.f,e.glow_direction)*.015f);
            float threshold=e.glow_threshold*.01f;
            RGB halo{};
            float total=0;
            // Average every source pixel into a cell before spreading light.
            // A sparse point grid alone loses isolated lights between taps.
            int dx=std::max(1,int(std::ceil(sx/3))),dy=std::max(1,int(std::ceil(sy/3)));
            int cols=(w+dx-1)/dx,rows=(h+dy-1)/dy;
            auto cell=[&](int col,int row) {
                RGB average{};
                int right=std::min(w,(col+1)*dx),bottom=std::min(h,(row+1)*dy);
                for(int j=row*dy;j<bottom;++j) for(int i=col*dx;i<right;++i) {
                    auto p=pixel(i,j);
                    float bright=smooth((luma(p)-threshold+.05f)/.20f);
                    for(int k=0;k<3;++k) average[k]+=bright*std::max(0.f,p[k]);
                }
                for(auto& c:average) c/=(right-col*dx)*(bottom-row*dy);
                return average;
            };
            for(int j=std::max(0,y/dy-4);j<std::min(rows,y/dy+5);++j) {
                float wy=std::max(0.f,sy+1-std::abs((j+.5f)*dy-y-.5f));
                if(!wy) continue;
                for(int i=std::max(0,x/dx-4);i<std::min(cols,x/dx+5);++i) {
                    float weight=wy*std::max(0.f,sx+1-std::abs((i+.5f)*dx-x-.5f));
                    if(!weight) continue;
                    auto p=glow_cells->get(i,j,cols,cell);
                    for(int k=0;k<3;++k) halo[k]+=weight*p[k];
                    total+=weight;
                }
            }
            for(int k=0;k<3;++k)
                c[k]+=halo[k]*(.009f*e.glow/total)*(1+(1-k)*.006f*e.glow_warmth);
        }
        return c;
    }
};

// Creative vignette follows the final crop, unlike radial lens shading.
inline void vignette(float* line,int count,int x,int y,Size crop,const Edits& e) {
    float amount=e.vignette;
    float mid=.12f+.012f*(e.vig_mid-50);
    float feather=std::max(.01f,1.75f*e.vig_feather*.02f);
    float dy=(2.f*y+1-crop.height)/crop.height;
    for(int i=0;i<count;++i) {
        float dx=(2.f*(x+i)+1-crop.width)/crop.width;
        float distance=dx*dx+dy*dy;
        if(e.vig_round<0) distance=std::lerp(distance,2*std::max(dx*dx,dy*dy),-.01f*e.vig_round);
        if(e.vig_round>0) {
            float ratio=float(crop.width)/crop.height;
            distance=std::lerp(distance,dx*dx*ratio+dy*dy/ratio,.01f*e.vig_round);
        }
        float mask=smooth((distance-mid)/feather);
        if(amount<0 && e.vig_protect) {
            float y0=luma({line[3*i],line[3*i+1],line[3*i+2]});
            mask*=1-.01f*e.vig_protect*smooth((y0-.3f)/.7f);
        }
        float gain=std::exp2(.022f*amount*mask);
        for(int k=0;k<3;++k) line[i*3+k]*=gain;
    }
}

// Reproducible triangular grain in encoded display space. No row-order state.
inline void grain(std::uint16_t* out,int count,int x,int y,const Edits& e) {
    auto noise_at=[](int x,int y) {
        std::uint32_t n=std::uint32_t(x)*0x9e3779b9u+std::uint32_t(y)*0x85ebca6bu+0xb5297a4du;
        n^=n>>16; n*=0x7feb352du; n^=n>>15; n*=0x846ca68bu; n^=n>>16;
        return float(int(n&65535)-int(n>>16));
    };
    for(int i=0;i<count;++i) {
        auto* p=out+3*i;
        float l=(p[0]+2*p[1]+p[2])/(4*65535.f);
        float noise=noise_at(x+i,y);
        if(e.grain_size!=25 || e.grain_rough!=50) {
            float pitch=.5f+e.grain_size*.02f;
            float u=(x+i)/pitch,v=y/pitch;
            int a=int(u),b=int(v);
            auto coarse=std::lerp(std::lerp(noise_at(a,b),noise_at(a+1,b),u-a),
                                  std::lerp(noise_at(a,b+1),noise_at(a+1,b+1),u-a),v-b);
            noise=std::lerp(coarse,noise,e.grain_rough*.006f)*(.6f+.008f*e.grain_rough);
        }
        int delta=int(std::round(.0032f*e.grain*l*(1-l)*noise));
        for(int k=0;k<3;++k) p[k]=std::uint16_t(std::clamp(p[k]+delta,0,65535));
    }
}
} // namespace dd::effects
