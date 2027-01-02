#pragma once
#include "../core/source.hpp"
#include <array>
#include <cmath>

inline float linearize(unsigned char value) {
    static const auto lut=[] {
        std::array<float,256> linear{};
        for (int i=0;i<256;i++) {
            float x=i/255.f;
            linear[i]=x<=.04045f ? x/12.92f : std::pow((x+.055f)/1.055f,2.4f);
        }
        return linear;
    }();
    return lut[value];
}

// Display P3 shares the sRGB transfer curve. Keep negative and over-white
// channels until the renderer knows the destination gamut.
inline std::array<float,3> wideLinear(const unsigned char *p,dd::Space space) {
    if (space==dd::Space::adobe) {
        static const auto gamma=[] {
            std::array<float,256> values{};
            for(int i=0;i<256;i++) values[i]=std::pow(i/255.f,563.f/256.f);
            return values;
        }();
        const float g=gamma[p[1]];
        return {g+(gamma[p[0]]-g)/.715125607f,g,g+(gamma[p[2]]-g)/.958838052f};
    }
    const float g=linearize(p[1]),r=linearize(p[0])-g,b=linearize(p[2])-g;
    // Invert the actual float used by dd_encode. Rounding the reciprocal
    // independently makes P3 yellow cross zero and trigger gamut compression.
    constexpr float blue=1.f/.910519929f;
    return {g+1.22494018f*r,g-.04205695f*r,g-.01963755f*r+blue*b};
}

// Keep encoded RGB bytes and expand only the tiles needed for rendering.
struct BitmapSource final : dd::TileSource {
    int stride;
    dd::Space space;
    std::unique_ptr<unsigned char[]> bytes;
    BitmapSource(int w,int h,dd::Space gamut=dd::Space::srgb)
        : stride(w*3), space(gamut), bytes(new unsigned char[size_t(stride)*h]) {}
    void read(int x,int y,int w,int h,float* rgb) const override {
        for(int j=0;j<h;j++) {
            const auto* row=bytes.get()+size_t(y+j)*stride+x*3;
            if (space==dd::Space::srgb) {
                for(int i=0;i<w*3;i++) *rgb++=linearize(row[i]);
            } else {
                for(int i=0;i<w;i++)
                    for(float v:wideLinear(row+3*i,space)) *rgb++=v;
            }
        }
    }
};
