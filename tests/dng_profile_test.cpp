#include "dng_profile.hpp"

#include <cmath>
#include <iostream>
#include <memory>
#include <stdexcept>

using dd::Matrix;
using dd::camera::Triplet;

static void require(bool ok) {
    if(!ok) throw std::runtime_error("unexpected DNG forward transform");
}

// Independent reference: Bradford D50 adaptation of linear sRGB primaries
// mixed by known matrices. Deliberately different from inverse(ColorMatrix).
constexpr Matrix warm{{{2.471301f,-1.710251f,-.434096f},
                       {-1.071737f,2.180038f,-.007685f},
                       {.063719f,-.149780f,1.348280f}}};
constexpr Matrix day{{{1.620227f,-.768569f,-.249266f},
                      {-.969266f,1.876011f,.041556f},
                      {.041733f,-.153019f,.792919f}}};
constexpr Matrix fmA{{{.4074317f,.4269648f,.1298035f},
                      {.1620429f,.8169389f,.0210182f},
                      {-.0513657f,.0756683f,.8005974f}}};
constexpr Matrix fmD{{{.4746155f,.3661522f,.1234323f},
                      {.206112f,.7711642f,.0227238f},
                      {-.0120583f,.0215300f,.8154283f}}};
constexpr Matrix rgbA{{{1.04f,-.02f,-.02f},{-.09f,1.15f,-.06f},{-.08f,-.05f,1.13f}}};
constexpr Matrix rgbD{{{1.16f,-.11f,-.05f},{-.07f,1.12f,-.05f},{-.03f,-.12f,1.15f}}};

int main() try {
    auto input=std::make_unique<libraw_colordata_t>();
    auto& c=*input;
    auto assign=[](libraw_dng_color_t& p,int tag,const Matrix& cm,const Matrix& fm) {
        p.illuminant=tag;
        for(int i=0;i<3;++i) for(int j=0;j<3;++j) {
            p.colormatrix[i][j]=cm[i][j];
            p.forwardmatrix[i][j]=fm[i][j];
        }
    };
    auto check=[&](Triplet neutral,int count,float t=0.f) {
        float g[3],result[3][3]={{1,0,0},{0,1,0},{0,0,1}};
        for(int i=0;i<3;++i) {
            c.dng_levels.asshotneutral[i]=neutral[i];
            g[i]=neutral[1]/neutral[i];
        }
        require(dd::camera::dng_forward(c,g,result)==count);
        for(int i=0;i<3;++i) {
            require(std::abs(result[i][0]+result[i][1]+result[i][2]-1)<1e-6f);
            for(int j=0;j<3;++j) {
                if(!count) require(result[i][j]==float(i==j));
                else require(std::abs(result[i][j]-std::lerp(rgbA[i][j],rgbD[i][j],t))<.0006f);
            }
        }
    };
    const Triplet d65{.5f,1,.75f},a{.85f,1,.4f},middle{.5661774f,1,.6438013f};
    constexpr float t=.651351f; // 4500 K, reciprocal temperature between A and D65
    assign(c.dng_color[0],21,day,fmD);
    check(d65,1,1);
    assign(c.dng_color[1],17,warm,fmA);
    check(a,2); check(d65,2,1); check(middle,2,t);
    std::swap(c.dng_color[0],c.dng_color[1]);
    check(middle,2,t);
    c.dng_levels.analogbalance[0]=1.125f;
    c.dng_levels.analogbalance[1]=1.f;
    c.dng_levels.analogbalance[2]=.95f;
    check({middle[0]*1.125f,1,middle[2]*.95f},2,t);
    c.dng_color[1].calibration[0][1]=.02f;
    check(d65,0);
    c.dng_color[1].calibration[0][1]=0;
    c.dng_color[1].forwardmatrix[0][0]=.2f;
    check(d65,0);
    assign(c.dng_color[1],21,day,{});
    check(d65,0);
    assign(c.dng_color[1],21,day,fmD);
    c.as_shot_wb_applied=1;
    check(d65,0);
    std::cout<<"DNG forward profiles OK\n";
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
