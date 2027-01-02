#pragma once
#include "image.hpp"
#include <algorithm>
#include <cmath>

namespace dd {
inline constexpr std::array<const char*,6> look_names{
    "清透日光","暖調底片","青橙暮色","薄霧森林","柔光人像","銀鹽黑白"};

// A look is a set of relative edits, never a replacement recipe. Each preview
// starts from the last committed edit, including custom curves and local work.
inline Edits styled(const Edits& base,int index,float amount) {
    auto e=base;
    if(base.process<11 || !std::isfinite(amount) || amount<=0 || index<0 || index>=int(look_names.size())) return e;
    float t=std::min(1.f,amount*.01f);
    auto add=[&](float& field,float delta){field=std::clamp(field+delta*t,-100.f,100.f);};
    auto tone=[&](float contrast,float lights,float darks,float white,float black,float color) {
        add(e.contrast,contrast); add(e.highlights,lights); add(e.shadows,darks);
        add(e.whites,white); add(e.blacks,black); add(e.vibrance,color);
    };
    auto mix=[&](int i,float h,float s,float l) {
        auto& band=e.hsl[i];
        add(band.hue,h); add(band.saturation,s); add(band.luminance,l);
    };
    // Combine tints as vectors so an existing grade does not jump at the
    // 0/360 seam or change hue at the first non-zero step.
    auto tint=[&](int i,float h,float strength) {
        if(e.monochrome || e.look==Look::mono) return;
        constexpr float rad=.01745329252f;
        auto& g=e.grades[i];
        auto x=g.saturation*std::cos(rad*g.hue)+strength*t*std::cos(rad*h);
        auto y=g.saturation*std::sin(rad*g.hue)+strength*t*std::sin(rad*h);
        g.saturation=std::min(100.f,std::hypot(x,y));
        if(g.saturation>.0001f) g.hue=std::fmod(360.f+std::atan2(y,x)/rad,360.f);
    };
    switch(index) {
    case 0:
        tone(10,-19,21,7,-8,24);
        mix(3,-6,-5,7); mix(5,-8,6,-6); add(e.parametric[2],9);
        break;
    case 1:
        tone(-7,-24,9,-6,26,-8); add(e.saturation,-8);
        tint(0,205,8); tint(1,32,9); tint(2,46,22);
        mix(1,-5,8,7); mix(3,-28,-26,-6); mix(5,-18,-17,2);
        break;
    case 2:
        tone(19,-25,10,-7,-16,7); add(e.saturation,-9);
        tint(0,192,28); tint(1,200,7); tint(2,31,25);
        mix(1,-7,14,9); mix(3,22,-33,-14); mix(5,-36,12,-12);
        break;
    case 3:
        tone(-13,-26,29,-9,25,-15);
        tint(0,176,18); tint(1,170,6); tint(2,65,7);
        mix(2,28,-16,8); mix(3,42,-26,-17); mix(5,-14,-18,12);
        break;
    case 4:
        tone(-11,-31,19,2,10,-5);
        tint(1,350,5); tint(2,30,12);
        mix(0,7,-11,9); mix(1,-3,-12,18); mix(2,-5,-15,4);
        add(e.parametric[1],11); add(e.parametric[2],7);
        break;
    case 5:
        tone(24,-28,8,7,-20,0);
        e.vibrance=std::lerp(base.vibrance,0.f,t);
        e.saturation=std::lerp(base.saturation,-100.f,t);
        for(auto& g:e.grades) g.saturation*=1-t;
        mix(1,0,0,11); mix(5,0,0,-14);
        if(t>=1) e.monochrome=true;
        break;
    }
    return e;
}
} // namespace dd
