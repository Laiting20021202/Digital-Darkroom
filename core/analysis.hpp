#pragma once

#include "effects.hpp"
#include <cmath>
#include <vector>

namespace dd::analysis {
inline bool usable(const Image& im) {
    return im.width>=8 && im.height>=8 && im.rgb.size()==3*size_t(im.width)*im.height;
}

// Detect long nearly horizontal or vertical edges with a bounded Hough vote.
// Endpoints are kept in upright source coordinates, just like manual guides.
inline std::vector<Guide> lines(const Image& small) {
    const auto im=preview(small,320);
    auto luma=[&](int x,int y) {
        auto p=&im.rgb[3*(y*im.width+x)];
        return std::sqrt(std::max(0.f,.2126f*p[0]+.7152f*p[1]+.0722f*p[2]));
    };
    struct Edge {int x,y; float weight;};
    std::array<std::vector<Edge>,2> edges;
    for(int y=1;y<im.height-1;++y) for(int x=1;x<im.width-1;++x) {
        float gx=std::abs(luma(x+1,y)-luma(x-1,y)),gy=std::abs(luma(x,y+1)-luma(x,y-1));
        if(std::max(gx,gy)<.04f || std::min(gx,gy)>.7f*std::max(gx,gy)) continue;
        if(gx>gy) edges[1].push_back({y,x,std::min(.35f,gx)});
        else edges[0].push_back({x,y,std::min(.35f,gy)});
    }
    std::vector<Guide> result;
    for(int vertical=0;vertical<2;++vertical) {
        int w=vertical?im.height:im.width,h=vertical?im.width:im.height;
        struct Line {float weight=0,offset=0,slope=0; int start=999,end=0;};
        std::vector<Line> candidates;
        for(int step=-40;step<=40;++step) {
            float slope=.0125f*step;
            std::vector<Line> bins(h+w+3);
            for(auto [x,y,weight]:edges[vertical]) {
                auto& b=bins[std::lround(y-slope*(x-w*.5f))+w/2+1];
                b.weight+=weight;
                b.start=std::min(b.start,x);
                b.end=std::max(b.end,x);
            }
            for(int i=0;i<int(bins.size());++i) {
                auto b=bins[i];
                if(b.end-b.start<w*.28f || b.weight<w*.025f) continue;
                b.offset=float(i-w/2-1); b.slope=slope;
                candidates.push_back(b);
            }
        }
        std::sort(candidates.begin(),candidates.end(),[](auto a,auto b){return a.weight>b.weight;});
        for(size_t i=0;i<candidates.size();++i) {
            auto b=candidates[i];
            if(i && std::abs(b.offset-candidates[0].offset)<.18f*h) continue;
            auto point=[&](int x) {
                float u=(x+.5f)/w,v=std::clamp((b.offset+b.slope*(x-w*.5f)+.5f)/h,0.f,1.f);
                return vertical ? Point{v,u}:Point{u,v};
            };
            result.push_back({point(b.start),point(b.end)});
            if(i) break;
        }
    }
    return result;
}

// Bounded coordinate search minimizes projected line slopes. Keeping the
// projection in one function also accounts for crop, roll and lens distortion.
inline bool solve(const Image& im,Geometry& g,Upright mode,const std::vector<Guide>& manual) {
    if(im.width<2 || im.height<2) return false;
    bool guided=mode==Upright::guided;
    if(guided && (manual.size()<2 || manual.size()>4)) return false;
    if(!guided && !usable(im)) return false;
    const auto lines=guided ? manual:analysis::lines(im);
    Geometry result=g;
    result.angle=result.horizontal=result.vertical=0;
    struct Axis {Guide line; bool vertical;};
    std::vector<Axis> axes;
    int vertical=0,horizontal=0;
    auto project=[&](const Geometry& geo,Point p){
        return output_xy(im,geo,p.x*im.width-.5,p.y*im.height-.5);
    };
    for(auto line:lines) {
        for(auto p:{line.a,line.b}) if(!(p.x>=0 && p.y>=0 && p.x<=1 && p.y<=1)) return false;
        auto a=project(result,line.a),b=project(result,line.b);
        double dx=b[0]-a[0],dy=b[1]-a[1];
        if(std::hypot(dx,dy)<.035*std::min(im.width,im.height)) return false;
        bool v=std::abs(dx)<std::abs(dy);
        if(mode==Upright::vertical && !v) continue;
        if(mode==Upright::level && v) continue;
        if(guided) for(auto& prev:axes) {
            auto distance=[](Point x,Point y){return std::hypot(x.x-y.x,x.y-y.y);};
            if((distance(line.a,prev.line.a)+distance(line.b,prev.line.b)<.02f) ||
               (distance(line.b,prev.line.a)+distance(line.a,prev.line.b)<.02f)) return false;
        }
        axes.push_back({line,v});
        v ? ++vertical:++horizontal;
    }
    if(axes.empty() || (mode==Upright::full && (!vertical || !horizontal))) return false;
    auto score=[&](const Geometry& geo){
        double total=0;
        for(const auto& axis:axes) {
            auto a=project(geo,axis.line.a),b=project(geo,axis.line.b);
            double dx=b[0]-a[0],dy=b[1]-a[1];
            double residual=(axis.vertical?dx:dy)/std::max(.0001,std::hypot(dx,dy));
            total+=residual*residual;
        }
        return total;
    };
    double best=score(result);
    for(float step=1;step>.0005f;step*=.5f) {
        for(int repeat=0;repeat<4;++repeat) {
            auto optimize=[&](float Geometry::*field,float limit) {
                for(int sign:{-1,1}) {
                    Geometry trial=result;
                    trial.*field=std::clamp(result.*field+step*limit*sign,-limit,limit);
                    double error=score(trial);
                    if(error+1e-12<best) {best=error; result=trial;}
                }
            };
            optimize(&Geometry::angle,45);
            if(mode!=Upright::level && vertical>=2) optimize(&Geometry::vertical,100);
            if(mode!=Upright::level && horizontal>=2) optimize(&Geometry::horizontal,100);
        }
    }
    if(best/axes.size()>.01) return false;
    g=result;
    return true;
}

// Estimate lateral chromatic aberration on high-contrast edges away from
// the optical center. Search for the source-channel scale matching green.
inline bool aberration(const Image& im,Edits& e) {
    if(!usable(im)) return false;
    int w=im.width,h=im.height;
    auto pixel=[&](int x,int y,int k){return im.rgb[3*(y*w+x)+k];};
    std::vector<std::array<int,2>> edges;
    int step=std::max(1,std::max(w,h)/300);
    for(int y=1;y<h-1;y+=step) for(int x=1;x<w-1;x+=step) {
        if(std::abs(2*x-w)<.4f*w && std::abs(2*y-h)<.4f*h) continue;
        auto dx=pixel(x+1,y,1)-pixel(x-1,y,1),dy=pixel(x,y+1,1)-pixel(x,y-1,1);
        if(std::abs(dx)+std::abs(dy)>.055f) edges.push_back({x,y});
    }
    if(edges.size()<12) return false;
    auto estimate=[&](int k) {
        auto error=[&](int shift) {
            double total=0;
            for(size_t i=0;i<edges.size();i+=1+edges.size()/4096) {
                auto [x,y]=edges[i];
                float u=std::clamp(x+(x-.5f*(w-1))*shift*.0001f,0.f,float(w-1));
                float v=std::clamp(y+(y-.5f*(h-1))*shift*.0001f,0.f,float(h-1));
                int a=int(u),b=int(v),r=std::min(w-1,a+1),d=std::min(h-1,b+1);
                float c=std::lerp(std::lerp(pixel(a,b,k),pixel(r,b,k),u-a),
                                  std::lerp(pixel(a,d,k),pixel(r,d,k),u-a),v-b);
                total+=std::min(.12f,std::abs(c-pixel(x,y,1)));
            }
            return total;
        };
        double initial=error(0),best=initial;
        int offset=0;
        for(int shift=-100;shift<=100;shift+=2) {
            double value=error(shift);
            if(value<best) {best=value; offset=shift;}
        }
        return best<.92*initial ? float(offset):0.f;
    };
    float red=estimate(0),blue=estimate(2);
    if(!red && !blue) return false;
    e.ca_red=red; e.ca_blue=blue; e.geometry.optics=true;
    return true;
}
} // namespace dd::analysis
