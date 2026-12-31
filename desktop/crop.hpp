#pragma once

#include "image.hpp"
#include <algorithm>
#include <cmath>
#include <cairo.h>

// A pending crop is separate from the history. Motion works entirely in the
// normalized, straightened image, so a preview resize never changes the recipe.
struct Crop {
    dd::Geometry bounds, start;
    double ratio=0, x0=0, y0=0, canvas_w=0, canvas_h=0;
    int horizontal=0, vertical=0;

    dd::Geometry frame() const {
        auto g=bounds;
        g.left=g.top=0;
        g.right=g.bottom=1;
        return g;
    }

    static constexpr dd::Size presets[]={{0,0},{0,0},{1,1},{3,2},{2,3},{4,5},{5,4},{16,9},{9,16}};

    // Match the chosen pixel ratio even when straightening changes rounding.
    // Snap the final integer rectangle around the same center for both the
    // dimension readout and the committed edit. Free crops retain all precision.
    dd::Geometry result(const dd::Image& image, unsigned preset) const {
        if(preset<2 || preset>=std::size(presets)) return bounds;
        const auto [p,q]=presets[preset];
        const auto [w,h]=dd::output_size(image,frame());
        const int k=std::min({w/p,h/q,int(std::lround((bounds.right-bounds.left)*w/p))});
        if(!k) return bounds;
        const int x=std::clamp(int(std::lround(((bounds.left+bounds.right)*w-k*p)/2)),0,w-k*p);
        const int y=std::clamp(int(std::lround(((bounds.top+bounds.bottom)*h-k*q)/2)),0,h-k*q);
        auto g=bounds;
        g.left=double(x)/w; g.top=double(y)/h;
        g.right=double(x+k*p)/w; g.bottom=double(y+k*q)/h;
        return g;
    }

    void constrain(const dd::Image& image,unsigned preset) {
        if(preset>=std::size(presets)) return;
        const auto [p,q]=presets[preset];
        const auto [fw,fh]=dd::output_size(image,frame());
        double target=preset<2 ? double(preset) : double(p)*fh/(double(q)*fw);
        ratio=target;
        if(!ratio) return;
        double w=std::min(1.,ratio), h=w/ratio;
        bounds.left=(1-w)/2; bounds.top=(1-h)/2;
        bounds.right=(1+w)/2; bounds.bottom=(1+h)/2;
    }

    void begin(double x,double y,double w,double h) {
        start=bounds; canvas_w=w; canvas_h=h;
        x0=std::clamp(x,0.,1.); y0=std::clamp(y,0.,1.);
        auto edge=[](double v,double a,double b,double size) {
            if(v<a+14/size && v<(a+b)/2) return -1;
            if(v>b-14/size) return 1;
            return 0;
        };
        horizontal=edge(x0,start.left,start.right,w);
        vertical=edge(y0,start.top,start.bottom,h);
        if(!horizontal && !vertical && start.left==0 && start.top==0 && start.right==1 && start.bottom==1) {
            // Starting inside an untouched frame draws a new box in any direction.
            horizontal=vertical=2;
        }
    }

    void drag(double dx,double dy) {
        auto& g=bounds;
        g=start;
        if(std::hypot(dx*canvas_w,dy*canvas_h)<3) return;
        const double w=start.right-start.left, h=start.bottom-start.top;
        if(!horizontal && !vertical) {
            g.left=std::clamp(start.left+dx,0.,1.-w);
            g.top=std::clamp(start.top+dy,0.,1.-h);
            g.right=std::min(1.,g.left+w); g.bottom=std::min(1.,g.top+h);
            return;
        }
        const bool fresh=horizontal==2;
        int sx=fresh ? (dx<0?-1:1):horizontal, sy=fresh ? (dy<0?-1:1):vertical;
        const double ax=fresh?x0:sx<0?start.right:start.left;
        const double ay=fresh?y0:sy<0?start.bottom:start.top;
        double maxw=sx<0?ax:1-ax, maxh=sy<0?ay:1-ay;
        double nw=fresh?std::abs(dx):w+sx*dx, nh=fresh?std::abs(dy):h+sy*dy;
        if (ratio) {
            maxw=std::min(maxw,maxh*ratio);
            nw=!sx ? nh*ratio:!sy ? nw:std::min(nw,nh*ratio);
            nw=std::min(maxw,std::max(.01,nw));
            nh=nw/ratio;
        } else {
            nw=std::min(maxw,std::max(.01,nw));
            nh=std::min(maxh,std::max(.01,nh));
        }
        if(nw<=0 || nh<=0) return;
        g.left=std::max(0.,sx<0?ax-nw:ax); g.right=std::min(1.,sx<0?ax:ax+nw);
        g.top=std::max(0.,sy<0?ay-nh:ay); g.bottom=std::min(1.,sy<0?ay:ay+nh);
    }

    void draw(cairo_t* cr,double width,double height) const {
        const auto& g=bounds;
        double x=g.left*width,y=g.top*height,w=(g.right-g.left)*width,h=(g.bottom-g.top)*height;
        cairo_save(cr);
        cairo_set_fill_rule(cr,CAIRO_FILL_RULE_EVEN_ODD);
        cairo_rectangle(cr,0,0,width,height);
        cairo_rectangle(cr,x,y,w,h);
        cairo_set_source_rgba(cr,0,0,0,.63); cairo_fill(cr);
        cairo_set_source_rgba(cr,1,1,1,.56);
        cairo_set_line_width(cr,1);
        for(int i:{1,2}) {
            cairo_move_to(cr,x+i*w/3,y); cairo_rel_line_to(cr,0,h);
            cairo_move_to(cr,x,y+i*h/3); cairo_rel_line_to(cr,w,0);
        }
        cairo_rectangle(cr,x,y,w,h); cairo_stroke(cr);
        cairo_set_source_rgb(cr,1,1,1); cairo_set_line_width(cr,3);
        for(int i:{0,1}) for(int j:{0,1}) {
            cairo_move_to(cr,x+i*w+(1-2*i)*std::min(w/3,17.),y+j*h);
            cairo_line_to(cr,x+i*w,y+j*h);
            cairo_rel_line_to(cr,0,(1-2*j)*std::min(h/3,17.));
        }
        cairo_stroke(cr);
        cairo_restore(cr);
    }
};
