#pragma once

#include "image.hpp"
#include "tone.hpp"
#include <cmath>

namespace dd::camera {
using Triplet=std::array<float,3>;
inline Triplet multiply(const Matrix& m,const Triplet& c) {
    Triplet result{};
    for(int i=0;i<3;++i) result[i]=m[i][0]*c[0]+m[i][1]*c[1]+m[i][2]*c[2];
    return result;
}

inline bool invert(const Matrix& m,Matrix& inverse) {
    for(int i=0;i<3;++i) for(int j=0;j<3;++j) {
        int a=(i+1)%3,b=(i+2)%3,c=(j+1)%3,d=(j+2)%3;
        inverse[j][i]=m[a][c]*m[b][d]-m[a][d]*m[b][c];
    }
    float det=0;
    for(int i=0;i<3;++i) det+=m[0][i]*inverse[i][0];
    if(!std::isfinite(det) || std::abs(det)<1e-6f) return false;
    for(auto& row:inverse) for(float& v:row) v/=det;
    return true;
}

// Samples already contain the as-shot gains. Conjugating the additional
// diagonal gains by the camera matrix lets previews and RAW tiles share WB.
struct Balance {
    bool active, adjust_wb, protect;
    Matrix correction{}, sensor{};
    float toe=0;
    Balance(const Camera& camera,const Edits& e)
        : active(e.process>=10 && camera.valid && !camera.wb_applied),
          adjust_wb(active && (e.temperature || e.tint)), protect(e.recover) {
        if(active && e.process>=11 && e.raw_base) {
            // RMS gain of the white-balanced camera matrix is a proxy for
            // shadow noise amplification, not an estimate of the camera ISO.
            float power=0;
            for(int i=0;i<3;++i) for(int j=0;j<3;++j) {
                float a=camera.to_rgb[i][j]*camera.white[j];
                power+=a*a;
                sensor[i][j]=camera.from_rgb[i][j]/camera.white[i];
            }
            toe=std::min(.024f,.004f*std::sqrt(power/3));
        }
        active=adjust_wb || toe>0;
        if(!adjust_wb) return;
        Triplet gain{std::exp2((e.temperature+e.tint)*.01f),1,
                     std::exp2((e.tint-e.temperature)*.01f)};
        for(int i=0;i<3;++i) for(int j=0;j<3;++j)
            for(int k=0;k<3;++k) correction[i][j]+=camera.to_rgb[i][k]*gain[k]*camera.from_rgb[k][j];
        auto gray=multiply(correction,{1,1,1});
        float y=.2126f*gray[0]+.7152f*gray[1]+.0722f*gray[2];
        if(y>.05f) for(auto& row:correction) for(auto& v:row) v/=y;
    }
    Triplet apply(Triplet p) const {
        auto rgb=adjust_wb ? multiply(correction,p):p;
        if(!toe) return rgb;
        tone::RGB c{rgb[0],rgb[1],rgb[2]};
        float y=c.luma(), range=c.high()-c.low(), fade=0;
        if(y<toe) {
            fade=.6f*tone::smooth(1-(std::max(y,0.f)+range)/toe);
        } else if(protect && y>.5f && range<.60f*c.high()) {
            // Sensor saturation precedes user white balance and exposure.
            // Fade residual casts on pale lights, not saturated light sources.
            auto raw=multiply(sensor,p);
            float peak=std::max({raw[0],raw[1],raw[2]});
            fade=.85f*tone::smooth((peak-.70f)/.30f)*tone::smooth((.60f-range/c.high())/.30f)
                *tone::smooth((y-.5f)/.25f);
        }
        if(!fade) return rgb;
        c=c.around(y,1-fade);
        return {c.r,c.g,c.b};
    }
};
} // namespace dd::camera
