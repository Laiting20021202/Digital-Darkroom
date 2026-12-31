#pragma once

#include "image.hpp"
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
    bool active;
    Matrix correction{};
    Balance(const Camera& camera,const Edits& e)
        : active(e.process>=10 && camera.valid && !camera.wb_applied && (e.temperature || e.tint)) {
        if(!active) return;
        Triplet gain{std::exp2((e.temperature+e.tint)*.01f),1,
                     std::exp2((e.tint-e.temperature)*.01f)};
        for(int i=0;i<3;++i) for(int j=0;j<3;++j)
            for(int k=0;k<3;++k) correction[i][j]+=camera.to_rgb[i][k]*gain[k]*camera.from_rgb[k][j];
        auto gray=multiply(correction,{1,1,1});
        float y=.2126f*gray[0]+.7152f*gray[1]+.0722f*gray[2];
        if(y>.05f) for(auto& row:correction) for(auto& v:row) v/=y;
    }
    Triplet apply(Triplet p) const { return active ? multiply(correction,p):p; }
};
} // namespace dd::camera
