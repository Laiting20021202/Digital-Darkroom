#pragma once

#include "source.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace dd::detail {
using RGB=std::array<float,3>;

template<class Difference>
inline float raw_gain(float center,int radius,bool standard,Difference difference) {
    float gain=1;
    auto ramp=[](float x){ x=std::clamp(x,0.f,1.f);return x*x*(3-2*x);};
    // One-pixel detail and broader relief share a luminance gain.
    if(center>.001f && center<1.f) {
        float noise=.0018f+.021f*center, range=.018f+.43f*center;
        float boost=ramp((center-.006f)*20);
        auto band=[&](int r,float strength,float damping) {
            float a=difference(-r,0),b=difference(r,0);
            float u=difference(0,-r),v=difference(0,r);
            float energy=a*a+b*b+u*u+v*v;
            float weight=std::max(0.f,1-energy/(range*range));
            return (a+b+u+v)*weight*weight*(strength*ramp(energy/(6*noise*noise)-.5f)-damping);
        };
        float change;
        if(!standard || !boost) {
            change=.25f*(band(1,.55f*boost,.15f)+(boost ? band(radius,.21f*boost,0):0));
        } else {
            float fine=.25f*(difference(-1,0)+difference(1,0)+difference(0,-1)+difference(0,1));
            change=-.15f*fine*(1-ramp(std::abs(fine)/noise-1));
            // Require structure on both sides. Subtract the central residual
            // so an isolated noisy pixel cannot count as broad relief.
            auto ridge=[&](float a,float b) {
                if(a*b<=0) return 0.f;
                float d=std::min(std::abs(a),std::abs(b));
                float signal=std::max(0.f,d-std::abs(fine));
                float peak=std::max(std::abs(a),std::abs(b));
                float weight=ramp((d/noise-2.f)*.5f)*(1-ramp(2*peak/range-1));
                return std::copysign(std::min(signal,.25f*range)*weight,a);
            };
            float dx=ridge(difference(-radius,0),difference(radius,0));
            float dy=ridge(difference(0,-radius),difference(0,radius));
            float bound=std::max(std::abs(dx),std::abs(dy));
            change+=boost*.32f*std::clamp(dx+dy,-bound,bound);
            // Steepen a soft transition along its strongest gradient only
            // inside the edge. A flat flank or a hard step gets no overshoot.
            float a=difference(-2,0), b=difference(2,0);
            float u=difference(0,-2), v=difference(0,2);
            if(std::abs(u-v)>std::abs(a-b)) { a=u; b=v; }
            if(a*b<0) {
                if(a<b) std::swap(a,b);
                float edge=ramp(((a-b)/noise-4.f)/6.f);
                change+=boost*edge*std::clamp(.34f*(a+b),-.55f*a,-.55f*b);
            }
        }
        gain+=change*ramp((1-center)*3)/(.012f+center);
    }
    return gain;
}

struct Filter {
    int raw_radius=0;
    bool raw_standard=false;
    float color, noise, sharp, radius, mask;
    float texture, range, contrast, chroma_range, smoothness;

    explicit Filter(const Edits& e)
        : color(e.color_noise*.01f), noise(e.denoise*.01f), sharp(e.sharpening*.015f),
          radius(e.radius), mask(e.masking*.01f), texture((e.sharpen_detail-25)*.01f),
          range(std::exp2((50-e.luma_detail)*.04f)), contrast(e.luma_contrast*.01f),
          chroma_range(std::exp2((50-e.color_detail)*.04f)),smoothness(e.color_smooth*.01f) {
        for(float v:{e.sharpen_detail,e.luma_detail,e.luma_contrast,e.color_detail,e.color_smooth})
            if(!(v>=0 && v<=100)) throw std::invalid_argument("細節強度無效");
        if(!(color>=0 && color<=1 && noise>=0 && noise<=1 && sharp>=0 && sharp<=1.5f &&
             radius>=.5f && radius<=3 && mask>=0 && mask<=1))
            throw std::invalid_argument("細節參數無效");
    }
    bool active() const { return raw_radius || color>0 || noise>0 || sharp>0; }
    bool operator==(const Filter&) const = default;

    // Edge-aware luminance and chroma estimates use different gates. Keep both
    // signed values and headroom until the later tone and gamut mapping stage.
    RGB apply(const float* data,int w,int h,int x,int y) const {
        auto at=[&](int dx,int dy) {
            return data+3*(std::clamp(y+dy,0,h-1)*w+std::clamp(x+dx,0,w-1));
        };
        auto luma=[](const float* p) { return .2126f*p[0]+.7152f*p[1]+.0722f*p[2]; };
        const float* c=at(0,0);
        const float center=luma(c);
        if(raw_radius) {
            float gain=raw_gain(center,raw_radius,raw_standard,[&](int i,int j){return center-luma(at(i,j));});
            if(gain<1) gain=1/(2-gain);
            return {c[0]*gain,c[1]*gain,c[2]*gain};
        }
        const float variance=.00012f+.002f*std::clamp(center,0.f,1.f);
        float smooth=0, sw=1, cw=1, blur=0, fine=0, structure=0;
        RGB chroma{};
        int r0=std::max(1,int(radius)), r1=std::min(3,r0+1);
        float fraction=std::max(0.f,radius-r0);
        for(int j=-1;j<=1;++j) for(int i=-1;i<=1;++i) {
            if(!i && !j) continue;
            const float* p=at(i,j);
            float d=luma(p)-center;
            if(color>0 || noise>0) {
                float s=(variance*range)/(variance*range+d*d);
                structure+=d*d;
                sw+=s; smooth+=s*d;
                if(color>0) {
                    float cr=p[0]-c[0]-d, cb=p[2]-c[2]-d;
                    float gate=6*variance*chroma_range;
                    float spatial=range==1 ? s : variance/(variance+d*d);
                    float weight=spatial*gate/(gate+cr*cr+cb*cb);
                    cw+=weight;
                    for(int k=0;k<3;++k) chroma[k]+=weight*(p[k]-c[k]-d);
                }
            }
            if(sharp>0) {
                fine+=d;
                float lo=r0==1 ? d:luma(at(i*r0,j*r0))-center;
                float hi=fraction>0 ? luma(at(i*r1,j*r1))-center:lo;
                blur+=lo+(hi-lo)*fraction;
            }
        }
        if(color && smoothness) {
            // Two sparse outer rings stay inside the existing three-pixel
            // tile halo. Suppress chroma bleed at both luma and color edges.
            for(int distance:{2,3}) for(int j=-1;j<=1;++j) for(int i=-1;i<=1;++i) {
                if(!i && !j) continue;
                auto* p=at(i*distance,j*distance);
                float d=luma(p)-center,cr=p[0]-c[0]-d,cb=p[2]-c[2]-d;
                float gate=8*variance*chroma_range;
                float weight=(4.f/distance)*smoothness*variance/(variance+d*d)*gate/(gate+cr*cr+cb*cb);
                for(int k=0;k<3;++k) chroma[k]+=weight*(p[k]-c[k]-d);
                cw+=weight;
            }
        }
        float cleaned=noise*smooth/sw;
        if(contrast) cleaned*=1-contrast*structure/(structure+12*variance);
        float edge=cleaned-blur*.125f;
        if(texture) {
            float high=cleaned-fine*.125f;
            edge+=texture*high*(high*high/(high*high+.12f*variance));
        }
        float edge2=edge*edge;
        float sharpen=sharp*std::min(1.f,radius)*edge*
            (edge2/(edge2+.01f*mask*mask+1.e-10f));
        RGB result{};
        for(int k=0;k<3;++k) result[k]=c[k]+cleaned+sharpen+color*chroma[k]/cw;
        return result;
    }
};

// Keep two neighboring bands up to 10,752 px across within the same 24 MiB
// budget. A weak owner prevents old photos from being kept alive by a worker.
class SourceTiles {
    static constexpr int edge=96, capacity=224;
    struct Tile {
        int index=-1;
        std::vector<float> rgb;
    };
    std::array<Tile,capacity> slots;
    std::vector<int> index;
    int next=0,cols=0,bound_width=0,bound_height=0;
    std::weak_ptr<const void> owner;
    bool modern=false, recover=false;
    Filter filter{Edits{}};

    int load(const Image& im,int id,int x,int y) {
        int slot=next;
        auto& t=slots[slot];
        if(t.index>=0) index[t.index]=-1;
        t.index=-1;
        int w=std::min(edge,im.width-x), h=std::min(edge,im.height-y);
        t.rgb.resize(edge*edge*3);
        auto read=[&](int left,int top,int width,int height,float* dst) {
            if(im.tiles) im.tiles->read(left,top,width,height,dst);
            else read_raw_block(im,modern,left,top,width,height,dst,recover);
        };
        if(filter.active()) {
            // Always include the same source neighborhood on both sides of a tile.
            const int pad=std::max(3,filter.raw_radius);
            const int left=std::max(0,x-pad),top=std::max(0,y-pad);
            const int sw=std::min(im.width,x+w+pad)-left,sh=std::min(im.height,y+h+pad)-top;
            std::vector<float> base(sw*sh*3);
            read(left,top,sw,sh,base.data());
            for(int j=0;j<h;++j) for(int i=0;i<w;++i) {
                auto p=filter.apply(base.data(),sw,sh,x-left+i,y-top+j);
                std::copy_n(p.data(),3,t.rgb.data()+3*(j*w+i));
            }
        } else read(x,y,w,h,t.rgb.data());
        t.index=id;
        index[id]=slot;
        next=(next+1)%capacity;
        return slot;
    }
public:
    void bind(const Image& im,bool v3,const Filter& f,bool rebuild) {
        std::shared_ptr<const void> source=im.raw;
        if(im.tiles) source=im.tiles;
        if(owner.lock()==source && modern==v3 && recover==rebuild && filter==f &&
           bound_width==im.width && bound_height==im.height) return;
        cols=(im.width+edge-1)/edge;
        index.assign(cols*((im.height+edge-1)/edge),-1);
        for(auto& t:slots) t.index=-1;
        next=0;
        bound_width=im.width;
        bound_height=im.height;
        owner=source;
        modern=v3; recover=rebuild;
        filter=f;
    }

    RGB pixel(const Image& im,int x,int y) {
        int tx=x/edge,ty=y/edge;
        int id=ty*cols+tx;
        int slot=index[id];
        if(slot<0) slot=load(im,id,tx*edge,ty*edge);
        int w=std::min(edge,im.width-tx*edge);
        const float* p=slots[slot].rgb.data()+3*((y%edge)*w+x%edge);
        return {p[0],p[1],p[2]};
    }
};
} // namespace dd::detail
