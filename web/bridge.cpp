#include "Darkroom.h"
#include "source.hpp"
#include <emscripten.h>
#include <array>
#include <cmath>
#include <vector>

struct DDPhoto { dd::Image image; }; // Shared with ipad/Engine/Bridge.cpp.

namespace {
float linearize(unsigned char value) {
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

// Browser decoding already gives us 8-bit sRGB. Keep these exact bytes and
// expand only the tiles used by the current export or zoomed view.
struct BitmapSource final : dd::TileSource {
    int stride;
    std::unique_ptr<unsigned char[]> bytes;
    BitmapSource(int w,int h) : stride(w*3), bytes(new unsigned char[size_t(stride)*h]) {}
    void read(int x,int y,int w,int h,float* rgb) const override {
        for(int j=0;j<h;j++) {
            const auto* row=bytes.get()+size_t(y+j)*stride+x*3;
            for(int i=0;i<w*3;i++) *rgb++=linearize(row[i]);
        }
    }
};
}

// These callbacks use the worker's current dictionary, never user-provided JS.
EM_JS(double, readNumber, (void* ctx,const char *key,double fallback), {
    return Module['settings'][UTF8ToString(key)] ?? fallback;
});
EM_JS(void, writeNumber, (void* ctx,const char *key,double value), {
    Module['patch'][UTF8ToString(key)] = value;
});
extern "C" {
EMSCRIPTEN_KEEPALIVE DDRecipe *recipe() { return dd_recipe(nullptr,readNumber); }
EMSCRIPTEN_KEEPALIVE int mask(DDPhoto *p,DDRecipe *r,int child,float *xy,int n) {
    return dd_mask(p,r,child,nullptr,readNumber,xy,n);
}
EMSCRIPTEN_KEEPALIVE int adjust(DDPhoto *p,DDRecipe *r,const char *key,double amount,double x,double y) {
    return dd_adjust(p,r,key,amount,x,y,nullptr,writeNumber);
}
EMSCRIPTEN_KEEPALIVE DDPhoto *bitmap_photo(int w,int h) {
    if (w<1 || h<1 || w>120000000/h) return nullptr;
    try {
        auto p=std::make_unique<DDPhoto>();
        p->image.width=w;
        p->image.height=h;
        p->image.tiles=std::make_shared<BitmapSource>(w,h);
        return p.release();
    } catch (...) { return nullptr; }
}
EMSCRIPTEN_KEEPALIVE int load_srgb(DDPhoto *p,const unsigned char *src,int width,int y,int rows) {
    if (!p || !src || width!=p->image.width || y<0 || rows<=0 || y>p->image.height-rows) return 0;
    if (p->image.tiles) {
        const auto& bitmap=static_cast<const BitmapSource&>(*p->image.tiles);
        auto* dst=bitmap.bytes.get()+size_t(y)*bitmap.stride;
        for(int i=0;i<width*rows;i++,src+=4)
            for(int c=0;c<3;c++) *dst++=src[c];
        return 1;
    }
    std::vector<float> row(width*4);
    for(int j=0;j<rows;j++) {
        for(int i=0;i<width;i++,src+=4)
            for(int c=0;c<3;c++) row[4*i+c]=linearize(src[c]);
        if(!dd_load(p,row.data(),y+j,1)) return 0;
    }
    return 1;
}
}
