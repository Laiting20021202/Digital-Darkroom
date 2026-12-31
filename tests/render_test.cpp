#include "image.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

void require(bool ok) { if (!ok) throw std::runtime_error("render regression"); }

void check_tone() {
    // Pinned v1 output with all eight legacy sliders engaged, including highlights.
    dd::Image old{3,1,{.02f,.03f,.01f, .5f,.14f,.05f, .22f,.37f,1.5f}};
    dd::Edits saved{.exposure=-1, .contrast=14, .highlights=-55, .shadows=35,
                    .temperature=15, .tint=-10, .vibrance=10, .saturation=20, .modern=false};
    std::uint16_t row[12]{};
    dd::render_row(old,saved,0,row);
    const int expected[]{7458,9933,2684,39253,19103,4302,22147,30515,59147};
    for (int i=0; i<9; ++i) require(std::abs(row[i]-expected[i])<=1);

    dd::Image ramp{4,1,{.03f,.03f,.03f, 1,1,1, 2,2,2, 4,4,4}};
    dd::render_row(ramp,{.highlights=-100},0,row);
    require(row[3]<row[6] && row[6]<row[9] && row[9]<65535);
    auto dark=row[0];
    dd::render_row(ramp,{},0,row);
    require(row[0]==dark && row[3]==65535);
    dd::render_row(ramp,{.shadows=80},0,row);
    require(row[0]>dark && row[0]==row[1] && row[1]==row[2]);

    dd::Image frame{200,1,std::vector<float>(600,.045f)};
    float ev=dd::auto_exposure(frame);
    require(ev>1.4f && ev<1.5f);
    frame.rgb[0]=1;
    require(dd::auto_exposure(frame)==ev); // Ignore a lone specular reflection.
    frame.rgb[3]=1;
    require(dd::auto_exposure(frame)==0); // Protect broad highlights in any channel.
    require(dd::auto_exposure({1,1,{0,0,0}})==0);
    require(dd::auto_exposure({1,1,{1,1,1}})==-1);
    require(dd::auto_exposure({1,1,{.001f,.001f,.001f}})==2);
}

void check_curves() {
    const dd::Curve c{.05f,.7f,.7f,.25f,1};
    for (int i=0; i<4; ++i) {
        require(dd::sample_curve(c,i*.25f)==c[i]);
        for (int j=1; j<100; ++j) {
            float y=dd::sample_curve(c,i*.25f+j*.0025f);
            require(y>=std::min(c[i],c[i+1]) && y<=std::max(c[i],c[i+1]));
        }
    }
    dd::Image gray{1,1,{.18f,.18f,.18f}};
    std::uint16_t base[3], row[3];
    dd::Edits e;
    e.curves[0][2]=.65f;
    dd::render_row(gray,e,0,base);
    require(base[0]>38000 && base[0]==base[1] && base[1]==base[2]);
    for (int i=0; i<3; ++i) {
        dd::Edits channel=e;
        channel.curves[i+1][2]=.35f;
        dd::render_row(gray,channel,0,row);
        for (int j=0; j<3; ++j)
            require(i==j ? row[j]<base[j] : row[j]==base[j]);
    }
}

void check_mixer() {
    // Centers are specified in display RGB. Linear 0.21404 and 0.40198
    // correspond to sRGB 1/2 and 2/3.
    dd::Image colors{9,1,{1,0,0, 1,.21404f,0, 1,1,0, 0,1,0, 0,1,1,
                         0,0,1, .21404f,0,1, 1,0,.40198f, .18f,.18f,.18f}};
    std::uint16_t base[27], row[27];
    dd::render_row(colors,{},0,base);
    for (int i=0; i<8; ++i) {
        dd::Edits e;
        e.hsl[i].saturation=-100;
        dd::render_row(colors,e,0,row);
        for (int j=0; j<27; ++j)
            require(std::abs(row[j]-(j/3==i ? 32768 : base[j]))<=1);
    }
    dd::Edits e;
    e.hsl[0].hue=100;
    dd::render_row(colors,e,0,row);
    require(row[0]==65535 && std::abs(row[1]-32768)<=1 && row[2]==0);
    e.hsl[0]={0,0,-100};
    dd::render_row(colors,e,0,row);
    require(std::abs(row[0]-32768)<=1 && row[1]==0 && row[2]==0);
    require(row[24]==base[24] && row[25]==base[25] && row[26]==base[26]);
    // A red adjustment crosses 0° in both directions, without a visible seam.
    dd::Image reds{2,1,{1,.00001f,0, 1,0,.00001f}};
    e.hsl[0]={-70,0,15};
    dd::render_row(reds,e,0,row);
    for (int i=0; i<3; ++i) require(std::abs(row[i]-row[i+3])<20);
}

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
    try { dd::develop_span(nullptr,1,{},b); return 1; } catch (const std::invalid_argument&) {}
    check_tone();
    check_curves();
    check_mixer();
    std::cout<<"preview, legacy rendering, tone, curves and color mixer passed\n";
}
