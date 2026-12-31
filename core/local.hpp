#pragma once

#include "effects.hpp"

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
class Shape {
    const MaskPart& edit;
    float width,height,radius,cosine,sine;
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
    Shape(const MaskPart& e,int w,int h): edit(e),width(w),height(h),
        radius(e.radius*std::min(w,h)),cosine(std::cos(e.angle*.01745329252f)),sine(std::sin(e.angle*.01745329252f)),
        a(px(e.a)),d{(e.b.x-e.a.x)*w,(e.b.y-e.a.y)*h} {
        if(w<=0 || h<=0 || e.path.size()>512 || !(e.flow>=0 && e.flow<=1) ||
           !(e.range>0 && e.range<=1) || !std::isfinite(e.angle) ||
           !(e.feather>=0 && e.feather<=1)) throw std::invalid_argument("遮色片範圍無效");
    }

    // Cull long strokes in groups without storing a full-resolution mask.
    void index_stroke() {
        const auto& path=edit.path;
        if(path.size()<3) return;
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

    float weight(Point uv,RGB sample) const {
        Point p=px(uv);
        float x=p.x-a.x,y=p.y-a.y;
        float value=0;
        switch(edit.kind) {
            case LocalKind::linear: {
                float length=d.x*d.x+d.y*d.y;
                if(length<=0) return 0;
                float t=((x*cosine+y*sine)*d.x+(y*cosine-x*sine)*d.y)/length;
                value=edit.feather>0 ? smooth(.5f+(.5f-t)/edit.feather) : float(t<.5f);
                break;
            }
            case LocalKind::radial: {
                if(d.x==0 || d.y==0) return 0;
                float u=(x*cosine+y*sine)/d.x, v=(y*cosine-x*sine)/d.y;
                value=edge(u*u+v*v);
                break;
            }
            case LocalKind::color:
            case LocalKind::luminance: {
                auto level=[](RGB c){return std::sqrt(std::clamp(effects::luma(c),0.f,1.f));};
                float diff=0;
                if(edit.kind==LocalKind::luminance) {
                    float delta=level(sample)-level(edit.sample);
                    diff=delta*delta;
                } else {
                    // Compare chromaticity, so changing brightness alone does not move the range.
                    auto norm=[](RGB c){return 1.f/std::max(.02f,c[0]+c[1]+c[2]);};
                    float a=norm(sample),b=norm(edit.sample);
                    for(int i=0;i<3;++i) {
                        float delta=sample[i]*a-edit.sample[i]*b;
                        diff+=delta*delta*.5f;
                    }
                }
                value=edge(diff/(edit.range*edit.range));
                break;
            }
            case LocalKind::brush:
                if(!(radius>0)) return 0;
                value=brush(p);
                break;
            case LocalKind::clone:
            case LocalKind::heal:
                if(!(radius>0)) return 0;
                value=!edit.path.empty() && edit.path.front()==edit.a ?
                    brush(p) : edge((x*x+y*y)/(radius*radius));
                break;
        }
        return edit.flow*value;
    }
};

inline bool range_tool(LocalKind k) { return k==LocalKind::color || k==LocalKind::luminance; }
inline bool is_patch(LocalKind k) { return k==LocalKind::clone || k==LocalKind::heal; }

class Mask {
    const LocalEdit& layer;
    Shape root;
    std::vector<Shape> shapes;
public:
    bool needs_sample;
    Mask(const LocalEdit& e,int w,int h):layer(e),root(e,w,h),needs_sample(range_tool(e.kind)) {
        if(e.parts.size()>LocalEdit::part_limit || !(e.opacity>=0 && e.opacity<=1))
            throw std::invalid_argument("遮色片元件或不透明度無效");
        shapes.reserve(e.parts.size());
        for(const auto& p:e.parts) {
            shapes.emplace_back(p,w,h);
            needs_sample|=range_tool(p.kind);
        }
    }
    void index_stroke() {
        root.index_stroke();
        for(auto& shape:shapes) shape.index_stroke();
    }
    float weight(Point uv,RGB sample={}) const {
        if(!layer.enabled || layer.opacity==0) return 0;
        float value=root.weight(uv,sample);
        if(is_patch(layer.kind)) return value*layer.opacity;
        if(shapes.empty() && ((layer.kind==LocalKind::radial && (layer.a.x==layer.b.x || layer.a.y==layer.b.y)) ||
           (layer.kind==LocalKind::linear && layer.a==layer.b))) return 0;
        for(size_t i=0;i<shapes.size();++i) {
            float alpha=shapes[i].weight(uv,sample);
            value=layer.parts[i].subtract ? value*(1-alpha) : value+(1-value)*alpha;
        }
        return layer.opacity*(layer.invert?1-value:value);
    }
};

struct Adjustment {
    const LocalEdit& layer;
    float red,green,blue,sat,contrast,cosine,sine;
    explicit Adjustment(const LocalEdit& e) : layer(e),cosine(std::cos(e.hue*.01745329252f)),sine(std::sin(e.hue*.01745329252f)) {
        float r=std::exp2(e.temperature*.006f), b=1/r;
        float magenta=std::exp2(e.tint*.005f);
        r*=magenta; b*=magenta;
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
        const auto& e=layer;
        if(e.highlights || e.shadows || e.whites || e.blacks) {
            float zone=std::sqrt(std::min(l,1.f));
            float ev=e.highlights*smooth((zone-.4f)/.55f)+e.shadows*smooth((.65f-zone)/.55f)
                   + e.whites*smooth((zone-.72f)/.28f)+e.blacks*smooth((.3f-zone)/.3f);
            scale*=std::exp2(ev*.01f);
        }
        if(e.hue) {
            float u=target[0]-y,v=target[2]-y;
            target[0]=y+u*cosine+v*sine;
            target[2]=y+v*cosine-u*sine;
            target[1]=(y-.2126f*target[0]-.0722f*target[2])/.7152f;
        }
        if(e.color_amount) {
            float gain=l/std::max(.12f,effects::luma(e.color));
            for(int k=0;k<3;++k) target[k]+=e.color_amount*.01f*(e.color[k]*gain-target[k]);
        }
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

template<class Map,class Pixel,class Base>
void apply(const Image& image,const std::vector<LocalEdit>& layers,float* line,int count,
           Map source,Pixel pixel,Base reference) {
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
        bool spatial=e.texture || e.clarity || e.dehaze || e.fringe;
        bool detail=e.sharpness || e.noise || e.moire;
        if(!patch && !e.exposure && !e.contrast && !e.saturation && !e.temperature && !e.tint && !e.hue &&
           !e.highlights && !e.shadows && !e.whites && !e.blacks && !e.color_amount && !spatial && !detail) continue;
        Edits local;
        local.texture=e.texture; local.clarity=e.clarity; local.dehaze=e.dehaze; local.defringe=e.fringe;
        effects::Filter filter(local,w,h);
        Mask mask(e,w,h);
        mask.index_stroke();
        Adjustment adjustment(e);
        RGB correction{};
        bool need_ring=e.kind==LocalKind::heal;
        double dx=double(e.source.x-e.a.x)*w, dy=double(e.source.y-e.a.y)*h;
        for(int i=0;i<count;++i) {
            auto [u,v]=layers.size()>1 ? coords[i] : source(i);
            int sx=int(u+.5), sy=int(v+.5);
            float weight=mask.weight({float((u+.5)/w),float((v+.5)/h)},
                                      mask.needs_sample?reference(sx,sy):RGB{});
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
            if(spatial) value=filter.apply(sx,sy,value,pixel);
            if(detail) {
                // Source-neighborhood filtering cannot feed a changed row back into itself.
                RGB mean{};
                float weight_sum=0;
                const float center=effects::luma(value);
                for(int dy=-1;dy<=1;++dy) for(int dx=-1;dx<=1;++dx) {
                    RGB q=pixel(std::clamp(sx+dx,0,w-1),std::clamp(sy+dy,0,h-1));
                    float delta=effects::luma(q)-center;
                    float f=1/(1+delta*delta*160.f);
                    for(int k=0;k<3;++k) mean[k]+=f*q[k];
                    weight_sum+=f;
                }
                for(auto& c:mean) c/=weight_sum;
                float dl=center-effects::luma(mean);
                for(int k=0;k<3;++k) {
                    float dc=value[k]-mean[k]-dl;
                    value[k]+=.01f*((e.sharpness-e.noise)*dl-e.moire*dc);
                }
            }
            adjustment.blend(p,value,weight);
        }
    }
}
} // namespace dd::local
