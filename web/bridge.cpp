#include "Darkroom.h"
#include <emscripten.h>
#include <array>
#include <cmath>
#include <vector>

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
EMSCRIPTEN_KEEPALIVE int load_srgb(DDPhoto *p,const unsigned char *src,int width,int y,int rows) {
    static const auto lut=[] {
        std::array<float,256> linear{};
        for (int i=0;i<256;i++) {
            float x=i/255.f;
            linear[i]=x<=.04045f ? x/12.92f : std::pow((x+.055f)/1.055f,2.4f);
        }
        return linear;
    }();
    std::vector<float> row(width*4);
    for(int j=0;j<rows;j++) {
        for(int i=0;i<width;i++,src+=4)
            for(int c=0;c<3;c++) row[4*i+c]=lut[src[c]];
        if(!dd_load(p,row.data(),y+j,1)) return 0;
    }
    return 1;
}
}
