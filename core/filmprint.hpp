#pragma once
#include "tone.hpp"
#include <tuple>

namespace dd::tone {
// RGB approximation of the negative and paper stages. Cache continuous transfer
// functions per worker, never pixels. Neither stage depends on a scanline's width.
class PrintCurves {
    static constexpr int n=4096;
    using Table=std::array<float,n+1>;
    std::array<Table,3> layer{};
    Table paper{};
    std::tuple<int,int,float,float> key{-1,-1,0,0};
    float coupling=0;
    static float read(const Table& table,float u) {
        const float x=unit(u)*n;
        const int i=std::min(int(x),n-1);
        return std::lerp(table[i],table[i+1],x-i);
    }
    static float noise(unsigned s) {
        s^=s>>16; s*=0x7feb352du; s^=s>>15; s*=0x846ca68bu; s^=s>>16;
        return float(s>>16)*(2.f/65535.f)-1;
    }
public:
    void prepare(const Edits& e) {
        auto next=std::tuple(e.film_stock,e.film_paper,e.film_ev,e.paper_ev);
        if(!(e.film_grain>=0 && e.film_grain<=100 && e.film_halo>=0 && e.film_halo<=100))
            throw std::invalid_argument("沖印效果強度無效");
        if(next==key) return;
        if(!(std::abs(e.film_ev)<=2 && std::abs(e.paper_ev)<=1 &&
             unsigned(e.film_stock)<=1 && unsigned(e.film_paper)<=1))
            throw std::invalid_argument("沖印設定無效");
        float exposure=std::exp2(e.film_ev);
        coupling=e.film_stock?.046f:.023f;
        for(int c=0;c<3;++c) {
            float slope=(e.film_stock?.755f:.705f)+(1-c)*(e.film_stock?.032f:.011f);
            auto response=[&](float x){return x>0 ? 1/(1+std::pow(.18f/(x*exposure),slope)) : 0.f;};
            // Log-like spacing keeps extra highlight headroom beyond diffuse white.
            float gray=response(.18f),cast=(1-c)*(e.film_stock?.077f:.013f);
            for(int i=0;i<=n;i++) {
                float t=float(i)/n;
                layer[c][i]=6.75f*(response(t<1?t/(1-t):65536.f)-gray)+cast;
            }
        }
        float gamma=e.film_paper?1.82f:1.56f;
        float base=e.film_paper?.0025f:.006f,white=e.film_paper?.974f:.933f;
        float k=(white-.18f)/(.18f-base);
        for(int i=0;i<=n;i++) {
            float d=float(i)/n*9-4.5f;
            paper[i]=base+(white-base)/(1+k*std::exp2(gamma*(e.paper_ev-d)));
        }
        key=next;
    }
    RGB apply(RGB c,int x,int y,const Edits& e) const {
        auto expose=[&](int i,float v) {
            return read(layer[i],v>0 ? v/(1+v):0);
        };
        float r=expose(0,.94f*c.r+.05f*c.g+.01f*c.b);
        float g=expose(1,.03f*c.r+.94f*c.g+.03f*c.b);
        float b=expose(2,.01f*c.r+.06f*c.g+.93f*c.b);
        float avg=(r+g+b)/3,grain=0;
        if(e.film_grain) {
            unsigned s=unsigned(x)+unsigned(y)*32771u;
            grain=e.film_grain*.01f*(.088f-.052f*unit(avg*avg*.13f))*(noise(s+919)+noise(s+43321));
        }
        auto print=[&](float d){return read(paper,(d+coupling*(d-avg)+grain+4.5f)/9);};
        RGB result{print(r),print(g),print(b)};
        if(e.monochrome || e.look==Look::mono || (is_film_mono(e.look) && e.look_amount>=100))
            result=result.around(result.luma(),0);
        return result;
    }
};
} // namespace dd::tone
