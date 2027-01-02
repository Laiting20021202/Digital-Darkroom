#pragma once

#include "camera.hpp"

namespace dd::camera {

// Estimate global response only. The reference never supplies spatial detail.
inline void fit_reference(Camera& camera,const std::vector<Triplet>& scene,
                          const std::vector<Triplet>& reference) {
    camera.reference={};
    if(scene.size()<512 || scene.size()!=reference.size()) return;
    Edits e;
    e.process=11;
    e.raw_base=true;
    e.temperature=camera.fallback_wb[0]; e.tint=camera.fallback_wb[1];
    const Balance balance(camera,e);
    const tone::Basic basic(e,balance.active);
    // Work in approximately perceptual units. Correspondence gates bad
    // previews, then quantiles tolerate small crops and lens corrections.
    std::array<std::vector<float>,3> from,to;
    double sx=0,sy=0,xx=0,yy=0,xy=0,source_color=0,target_color=0;
    for(size_t i=0;i<scene.size();++i) {
        auto p=balance.apply(scene[i]);
        auto c=basic.apply(p.data());
        Triplet a{c.r,c.g,c.b},b=reference[i];
        for(int k=0;k<3;++k) {
            if(!std::isfinite(a[k]) || !std::isfinite(b[k])) return;
            a[k]=std::sqrt(tone::unit(a[k]));
            float v=tone::unit(b[k]);
            b[k]=v<=.04045f ? std::sqrt(v/12.92f):std::pow((v+.055f)/1.055f,1.2f);
            from[k].push_back(a[k]); to[k].push_back(b[k]);
        }
        auto light=[](Triplet v){return .2126f*v[0]+.7152f*v[1]+.0722f*v[2];};
        auto chroma=[](Triplet v){return std::abs(v[0]-v[1])+std::abs(v[2]-v[1]);};
        float x=light(a),y=light(b);
        sx+=x; sy+=y; xx+=x*x; yy+=y*y; xy+=x*y;
        source_color+=chroma(a); target_color+=chroma(b);
    }
    const double n=scene.size();
    xx-=sx*sx/n; yy-=sy*sy/n; xy-=sx*sy/n;
    if(xx<.001*n || yy<.001*n || xy<.72*std::sqrt(xx*yy) ||
       std::abs(sx-sy)>.18*n || target_color<.25*source_color ||
       target_color>2.5*source_color+.025*n) return;
    for(int k=0;k<3;++k) {
        auto a=from[k], b=to[k];
        std::sort(a.begin(),a.end()); std::sort(b.begin(),b.end());
        auto& curve=camera.reference.curves[k];
        for(int j=1;j<16;++j) {
            const float x=j/16.f;
            double delta=0, weight=1;
            for(size_t i=1;i<100;++i) {
                size_t q=i*(a.size()-1)/100;
                float w=std::max(0.f,1-std::abs(a[q]-x)*8);
                delta+=w*std::clamp(b[q]-a[q],-.105f,.105f);
                weight+=w;
            }
            // Bound the slope and pin both endpoints to retain tonal separation.
            curve[j]=std::clamp(x+float(.90*delta/weight),
                std::max(curve[j-1]+.025f,1-(16-j)*.10f),
                std::min(curve[j-1]+.10f,1-(16-j)*.025f));
        }
        curve[16]=1;
    }
    // Different dyes can share a tone but need opposite colour corrections.
    // Use only paired, chromatic samples and shrink sparse bins towards zero.
    std::array<float,6> weights{};
    for(size_t i=0;i<scene.size();++i) {
        Triplet v{};
        for(int k=0;k<3;++k) v[k]=camera.reference.map(from[k][i],k);
        tone::RGB mapped{v[0],v[1],v[2]};
        float range=mapped.high()-mapped.low();
        if(range<.10f) continue;
        float h=tone::hue(mapped,range)/60;
        int j=std::min(5,int(h));
        float strength=tone::smooth((range-.10f)/.25f);
        for(int side:{0,1}) {
            int bin=(j+side)%6;
            float w=strength*(side?h-j:1-(h-j));
            weights[bin]+=w;
            for(int k=0;k<3;++k)
                camera.reference.colors[bin][k]+=w*std::clamp(to[k][i]-v[k],-.12f,.12f);
        }
    }
    for(int j=0;j<6;++j) for(auto& v:camera.reference.colors[j])
        v*=.83f/(weights[j]+24);
    camera.reference.valid=true;
}

} // namespace dd::camera
