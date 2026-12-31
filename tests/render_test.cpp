#include "image.hpp"
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool ok) { if (!ok) throw std::runtime_error("render regression"); }
int main() {
    dd::Image im{3,1,{.18f,.18f,.18f, 1,0,0, 0,0,1.5f}};
    uint16_t a[9]{}, b[9]{};
    dd::render_row(im,{},0,a);
    require(std::abs(a[0]-30235)<3 && a[1]==a[0] && a[3]==65535 && a[4]==0 && a[8]==65535);
    dd::render_row(im,{.exposure=-1},0,b);
    require(b[0]<a[0] && b[8]<65535 && b[8]>b[3]);
    dd::render_row(im,{.temperature=30},0,b);
    require(b[0]>b[1] && b[1]>b[2]);
    dd::render_row(im,{.saturation=-100},0,b);
    require(b[3]==b[4] && b[4]==b[5] && b[3]>0);
    auto p=dd::preview(im,1);
    require(p.width==1 && p.height==1 && std::abs(p.rgb[0]-1.18f/3)<.0001f);
    require(im.rgb.back()==1.5f);
    try { dd::render_row(im,{},1,b); return 1; } catch (const std::invalid_argument&) {}
    try { dd::preview({3,3,{}},3); return 1; } catch (const std::invalid_argument&) {}
    std::cout<<"linear preview and sRGB checks passed\n";
}
