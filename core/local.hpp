#pragma once

#include "detail.hpp"

namespace dd::local {
using detail::RGB;

inline float smooth(float v) {
    v=std::clamp(v,0.f,1.f);
    return v*v*(3-2*v);
}

inline float distance2(Point p,Point a,Point b) {
    float dx=b.x-a.x, dy=b.y-a.y;
    float len=dx*dx+dy*dy;
    float t=len ? std::clamp(((p.x-a.x)*dx+(p.y-a.y)*dy)/len,0.f,1.f) : 0;
    float x=(p.x-a.x)-t*dx, y=(p.y-a.y)-t*dy;
    return x*x+y*y;
}

// All distances are in upright source pixels, including on portrait crops.
// Brush segments use the nearest distance, so a crossing never deposits twice.
class Mask {
    const LocalEdit& edit;
    float width,height,radius;
    Point a,d;
    struct Box {
        float left,top,right,bottom;
        bool contains(Point p) const {
            return p.x>=left && p.x<=right && p.y>=top && p.y<=bottom;
        }
    };
    static constexpr size_t group=16;
    std::array<Box,32> boxes;
    Box coverage;
    bool indexed=false;
    Point px(Point v) const { return {v.x*width,v.y*height}; }

    float brush(Point p) const {
        if(indexed && !coverage.contains(p)) return 0;
        const auto& path=edit.path;
        float r2=radius*radius;
        if(path.size()<2) {
            Point center=path.empty()?a:px(path.front());
            return edge(distance2(p,center,center)/r2);
        }
        float best=r2, solid=r2*(1-edit.feather)*(1-edit.feather);
        for(size_t i=0;i+1<path.size();i+=group) {
            if(indexed && !boxes[i/group].contains(p)) continue;
            auto prev=px(path[i]);
            for(size_t j=i+1;j<=std::min(i+group,path.size()-1);++j) {
                auto next=px(path[j]);
                best=std::min(best,distance2(p,prev,next));
                if(best<=solid && best<r2) return 1;
                prev=next;
            }
        }
        return edge(best/r2);
    }

    float edge(float squared) const {
        if(squared>=1) return 0;
        if(edit.feather<=0) return 1;
        return smooth((1-std::sqrt(squared))/edit.feather);
    }

public:
    Mask(const LocalEdit& e,int w,int h): edit(e),width(w),height(h),
        radius(e.radius*std::min(w,h)),a(px(e.a)),d{(e.b.x-e.a.x)*w,(e.b.y-e.a.y)*h} {
        if(w<=0 || h<=0 || e.path.size()>512 || !(e.opacity>=0 && e.opacity<=1) ||
           !(e.feather>=0 && e.feather<=1)) throw std::invalid_argument("遮色片範圍無效");
    }

    // Cull long strokes in groups without storing a full-resolution mask.
    void index_stroke() {
        const auto& path=edit.path;
        if(edit.kind!=LocalKind::brush || path.size()<3) return;
        for(size_t i=0;i+1<path.size();i+=group) {
            Point p=px(path[i]);
            auto& b=boxes[i/group];
            b={p.x,p.y,p.x,p.y};
            for(size_t j=i+1;j<=std::min(i+group,path.size()-1);++j) {
                p=px(path[j]);
                b.left=std::min(b.left,p.x); b.right=std::max(b.right,p.x);
                b.top=std::min(b.top,p.y); b.bottom=std::max(b.bottom,p.y);
            }
            b.left-=radius; b.right+=radius;
            b.top-=radius; b.bottom+=radius;
            if(!i) coverage=b;
            else {
                coverage.left=std::min(coverage.left,b.left);
                coverage.top=std::min(coverage.top,b.top);
                coverage.right=std::max(coverage.right,b.right);
                coverage.bottom=std::max(coverage.bottom,b.bottom);
            }
        }
        indexed=true;
    }

    float weight(Point uv) const {
        if(!edit.enabled || edit.opacity==0) return 0;
        Point p=px(uv);
        float x=p.x-a.x,y=p.y-a.y;
        float value=0;
        switch(edit.kind) {
            case LocalKind::linear: {
                float length=d.x*d.x+d.y*d.y;
                if(length<=0) return 0;
                float t=(x*d.x+y*d.y)/length;
                value=edit.feather>0 ? smooth(.5f+(.5f-t)/edit.feather) : float(t<.5f);
                break;
            }
            case LocalKind::radial:
                if(d.x==0 || d.y==0) return 0;
                x/=d.x; y/=d.y;
                value=edge(x*x+y*y);
                break;
            case LocalKind::brush:
                if(!(radius>0)) return 0;
                value=brush(p);
                break;
            case LocalKind::clone:
            case LocalKind::heal:
                if(!(radius>0)) return 0;
                return edit.opacity*edge((x*x+y*y)/(radius*radius));
        }
        return edit.opacity*(edit.invert ? 1-value:value);
    }
};

struct Adjustment {
    float red,green,blue,sat,contrast;
    explicit Adjustment(const LocalEdit& e) {
        float r=std::exp2(e.temperature*.006f), b=1/r;
        green=std::exp2(e.exposure)/(.2126f*r+.7152f+.0722f*b);
        red=r*green; blue=b*green;
        sat=e.saturation*.01f;
        contrast=e.contrast*.0085f;
    }
    void blend(float* base,RGB target,float amount) const {
        target[0]*=red; target[1]*=green; target[2]*=blue;
        float y=.2126f*target[0]+.7152f*target[1]+.0722f*target[2];
        float l=std::max(0.f,y);
        float scale=1+contrast*(l-.18f)/(l+.18f);
        for(int k=0;k<3;++k) {
            float v=(target[k]+sat*(target[k]-y))*scale;
            base[k]+=amount*(v-base[k]);
        }
    }
};

// Sample from unmodified source coordinates, never from earlier pixels in a
// partially rendered row. This also makes overlapping repairs deterministic.
template<class Pixel>
RGB bilinear(double u,double v,int w,int h,Pixel pixel) {
    int x=int(u), y=int(v);
    float fx=float(u-x),fy=float(v-y);
    auto a=pixel(x,y);
    if(fx==0 && fy==0) return a;
    int x1=std::min(x+1,w-1), y1=std::min(y+1,h-1);
    auto b=pixel(x1,y),c=pixel(x,y1),d=pixel(x1,y1);
    for(int k=0;k<3;++k) {
        float top=a[k]+fx*(b[k]-a[k]);
        float bottom=c[k]+fx*(d[k]-c[k]);
        a[k]=top+fy*(bottom-top);
    }
    return a;
}

// Match the mean color of paired rings just outside the repair. Only sample
// pairs inside both frames count, to avoid pulling edge streaks into the patch.
template<class Pixel>
RGB ring_offset(const LocalEdit& e,int w,int h,Pixel pixel) {
    constexpr Point ring[]={{1,0},{.8660254f,.5f},{.5f,.8660254f},{0,1},{-.5f,.8660254f},
        {-.8660254f,.5f},{-1,0},{-.8660254f,-.5f},{-.5f,-.8660254f},{0,-1},
        {.5f,-.8660254f},{.8660254f,-.5f}};
    RGB result{};
    int n=0;
    float radius=std::max(1.f,e.radius*std::min(w,h)*1.10f);
    for(auto d:ring) {
        auto sample=[&](Point center, RGB& c) {
            float u=center.x*w-.5f+radius*d.x, v=center.y*h-.5f+radius*d.y;
            if(!(u>=0 && u<=w-1 && v>=0 && v<=h-1)) return false;
            c=bilinear(u,v,w,h,pixel);
            return true;
        };
        RGB src,dst;
        if(!sample(e.source,src) || !sample(e.a,dst)) continue;
        for(int k=0;k<3;++k) result[k]+=dst[k]-src[k];
        ++n;
    }
    if(n) for(float& v:result) v/=n;
    return result;
}

template<class Map,class Pixel>
void apply(const Image& image,const std::vector<LocalEdit>& layers,float* line,int count,
           Map source,Pixel pixel) {
    if(layers.size()>32) throw std::invalid_argument("局部調整最多 32 層");
    int w=image.width,h=image.height;
    // For stacks, evaluate lens/geometry coordinates only once per output pixel.
    thread_local std::vector<std::array<double,2>> coords;
    if(layers.size()>1) {
        coords.resize(count);
        for(int i=0;i<count;++i) coords[i]=source(i);
    }
    for(const auto& e:layers) {
        if(!e.enabled || !e.opacity) continue;
        bool patch=e.kind==LocalKind::clone || e.kind==LocalKind::heal;
        if(!patch && !e.exposure && !e.contrast && !e.saturation && !e.temperature) continue;
        Mask mask(e,w,h);
        mask.index_stroke();
        Adjustment adjustment(e);
        RGB correction{};
        bool need_ring=e.kind==LocalKind::heal;
        double dx=double(e.source.x-e.a.x)*w, dy=double(e.source.y-e.a.y)*h;
        for(int i=0;i<count;++i) {
            auto [u,v]=layers.size()>1 ? coords[i] : source(i);
            float weight=mask.weight({float((u+.5)/w),float((v+.5)/h)});
            if(weight<=0) continue;
            float* p=line+i*3;
            RGB value{p[0],p[1],p[2]};
            if(patch) {
                // Extend the outer half-pixel to the image edge, but skip
                // missing source areas rather than dragging a streak across them.
                double sx=u+dx, sy=v+dy;
                if(!(sx>=-.5 && sx<w-.5 && sy>=-.5 && sy<h-.5)) continue;
                value=bilinear(std::clamp(sx,0.,double(w-1)),std::clamp(sy,0.,double(h-1)),w,h,pixel);
                if(need_ring) { correction=ring_offset(e,w,h,pixel); need_ring=false; }
                for(int k=0;k<3;++k) value[k]+=correction[k];
            }
            adjustment.blend(p,value,weight);
        }
    }
}
} // namespace dd::local
