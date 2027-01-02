#pragma once

#include "camera.hpp"
#include <libraw/libraw.h>

namespace dd::camera {
namespace dng {
// DNG 1.7.1, ch. 6. LibRaw copies the arrays but not necessarily parsedfields.
template<size_t N> inline Matrix matrix(const float m[][N]) {
    Matrix a{};
    for(int i=0;i<3;++i) std::copy_n(m[i],3,a[i].begin());
    return a;
}
inline bool usable(const Matrix& m) {
    Matrix inverse;
    if(!invert(m,inverse)) return false;
    for(int i=0;i<3;++i) for(int j=0;j<3;++j)
        if(!(std::abs(m[i][j])<16 && std::abs(inverse[i][j])<64)) return false;
    return true;
}
inline bool forward(const Matrix& m) {
    if(!usable(m)) return false;
    auto white=multiply(m,{1,1,1});
    return std::abs(white[0]-.9642f)<.003f && std::abs(white[1]-1)<.003f &&
           std::abs(white[2]-.8249f)<.003f;
}
inline Matrix mix(const Matrix& a,const Matrix& b,float t) {
    Matrix m;
    for(int i=0;i<3;++i) for(int j=0;j<3;++j) m[i][j]=std::lerp(a[i][j],b[i][j],t);
    return m;
}
inline float temperature(unsigned illuminant) {
    switch(illuminant) {
        case 17: return 2856; // CIE A
        case 20: return 5503; // D55
        case 21: return 6504; // D65
        case 22: return 7504; // D75
        case 23: return 5003; // D50
        default: return 0;
    }
}
inline float interpolate(const libraw_colordata_t& c,const Triplet& neutral) {
    auto& p=c.dng_color;
    float a=temperature(p[0].illuminant),b=temperature(p[1].illuminant);
    if(!a || !b || a==b) return -1;
    auto first=matrix(p[0].colormatrix),second=matrix(p[1].colormatrix);
    if(!usable(first) || !usable(second)) return -1;
    auto& ab=c.dng_levels.analogbalance;
    Triplet ref=neutral;
    if(ab[0] || ab[1] || ab[2]) for(int i=0;i<3;++i) {
        if(!(ab[i]>0 && std::isfinite(ab[i]))) return -1;
        ref[i]/=ab[i];
    }
    // Solve weight(CCT(inverse(CM(t)) * neutral)) = t by bisection.
    float low=0,high=1;
    for(int k=0;k<18;++k) {
        float t=(low+high)*.5f;
        Matrix inverse;
        if(!invert(mix(first,second,t),inverse)) return -1;
        auto xyz=multiply(inverse,ref);
        if(!(xyz[0]>0 && xyz[1]>0 && xyz[2]>0)) return -1;
        float sum=xyz[0]+xyz[1]+xyz[2],x=xyz[0]/sum,y=xyz[1]/sum;
        // McCamy (1992) CCT approximation for daylight / tungsten. Do not
        // extrapolate through the polynomial's pole with extreme illuminants.
        if(!(x>.25f && x<.55f && y>.25f && y<.47f)) return -1;
        float n=(x-.3320f)/(y-.1858f);
        float kelvin=((-449*n+3525)*n-6823.3f)*n+5520.33f;
        if(!(kelvin>1500 && kelvin<15000)) return -1;
        float next=std::clamp((1/kelvin-1/a)/(1/b-1/a),0.f,1.f);
        if(std::abs(next-t)<.00002f) return next;
        if(next>t) low=t; else high=t;
    }
    return -1;
}
} // namespace dng

// Input samples are already scaled by AsShotNeutral (green-normalized).
// D * inverse(AnalogBalance) is that same WB up to a common exposure factor
// for identity CameraCalibration. Never multiply the white balance twice.
// LibRaw doesn't expose both calibration signatures. Decline non-identity CC
// rather than assume it belongs to this profile. Keep the validated LibRaw
// matrix on any unsupported or malformed tag combination.
inline int dng_forward(const libraw_colordata_t& c,const float* gains,float out[3][3]) {
    using namespace dng;
    if(c.as_shot_wb_applied) return 0;
    auto& p=c.dng_color;
    auto fm=matrix(p[0].forwardmatrix);
    if(!forward(fm) || !usable(matrix(p[0].colormatrix))) return 0;
    auto& n=c.dng_levels.asshotneutral;
    for(int i=0;i<3;++i)
        if(!(n[i]>0 && std::isfinite(n[i]) && std::abs(n[i]*gains[i]/n[1]-1)<.002f)) return 0;
    auto other=matrix(p[1].forwardmatrix);
    bool dual=other!=Matrix{} || matrix(p[1].colormatrix)!=Matrix{};
    for(int k=0;k<1+int(dual);++k) {
        auto& cc=p[k].calibration;
        bool empty=true,identity=true;
        for(int i=0;i<3;++i) for(int j=0;j<3;++j) {
            empty &= cc[i][j]==0;
            identity &= cc[i][j]==float(i==j);
        }
        if(!empty && !identity) return 0;
    }
    if(dual) {
        if(!forward(other)) return 0;
        float t=interpolate(c,{n[0],n[1],n[2]});
        if(t<0) return 0;
        fm=mix(fm,other,t);
    }
    // ICC sRGB specification, Bradford-adapted D50 colorants. Retain
    // out-of-gamut and above-white values until rendering or export.
    constexpr Matrix srgb_d50{{{.436030343f,.385101860f,.143067807f},
                               {.222438466f,.716942746f,.060618777f},
                               {.013897440f,.097076381f,.713926258f}}};
    Matrix xyz_to_rgb,transform{};
    if(!invert(srgb_d50,xyz_to_rgb)) return 0;
    for(int i=0;i<3;++i) {
        for(int j=0;j<3;++j) for(int k=0;k<3;++k)
            transform[i][j]+=xyz_to_rgb[i][k]*fm[k][j];
        // Remove small rounding errors in D50 tag sums, keeping greys grey.
        auto& row=transform[i];
        float sum=row[0]+row[1]+row[2];
        if(!(sum>.98f && sum<1.02f)) return 0;
        for(auto& v:row) v/=sum;
    }
    if(!usable(transform)) return 0;
    for(int i=0;i<3;++i) std::copy_n(transform[i].begin(),3,out[i]);
    return dual?2:1;
}
} // namespace dd::camera
