#pragma once

#include "session.hpp"
#include "display_profile.hpp"
#include "crop.hpp"
#include <gtk/gtk.h>
#include <algorithm>
#include <cmath>
#include <future>
#include <thread>
#include <optional>
#include <functional>

struct Frame {
    std::vector<uint32_t> pixels;
    std::array<std::array<int, 256>, 3> hist{};
    int width=0, height=0;

    using Histogram=decltype(hist);
    void develop(const dd::Image& image,const dd::Edits& edits,int x0,int y0,int w,int h,bool clipping=false,
                 float* scene=nullptr,bool reuse=false,const std::function<bool()>& cancelled={}) {
        width=w; height=h;
        pixels.resize(size_t(w)*h);
        hist={};
        // Independent strips have disjoint pixels and private histogram counters.
        auto strip=[&](int from,int to) {
            Histogram bins{};
            std::vector<uint16_t> line(w*3);
            for(int y=from;y<to;++y) {
                if(cancelled && cancelled()) break;
                if(scene) dd::render_preview_span(image,edits,x0,y+y0,w,line.data(),scene+size_t(y)*w*3,reuse);
                else dd::render_span(image,edits,x0,y+y0,w,line.data());
                for(int x=0;x<w;++x) {
                    const auto* px=line.data()+3*x;
                    unsigned r=(px[0]+128)/257,g=(px[1]+128)/257,b=(px[2]+128)/257;
                    auto code=(r<<16)|(g<<8)|b;
                    if(clipping) {
                        bool high=std::max({px[0],px[1],px[2]})==65535;
                        bool low=std::min({px[0],px[1],px[2]})==0;
                        if(high || low) code=high?(low?0xfd4cff:0xff3636):0x2582ff;
                    }
                    pixels[size_t(y)*w+x]=code;
                    ++bins[0][r]; ++bins[1][g]; ++bins[2][b];
                }
            }
            return bins;
        };
        const unsigned jobs=w*h<160000?1:std::clamp(std::thread::hardware_concurrency(),1u,image.raw && !reuse?2u:8u);
        std::vector<std::future<Histogram>> parts;
        for(unsigned i=1;i<jobs;++i)
            parts.push_back(std::async(std::launch::async,strip,h*i/jobs,h*(i+1)/jobs));
        hist=strip(0,h/jobs);
        for(auto& part:parts) {
            auto bins=part.get();
            for(int i=0;i<3;++i) for(int j=0;j<256;++j) hist[i][j]+=bins[i][j];
        }
    }

    void paint(cairo_t* cr, bool exact) {
        auto* s=cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(pixels.data()),
                                                   CAIRO_FORMAT_RGB24,width,height,4*width);
        cairo_set_source_surface(cr,s,0,0);
        if (exact) cairo_pattern_set_filter(cairo_get_source(cr),CAIRO_FILTER_NEAREST);
        cairo_pattern_set_extend(cairo_get_source(cr),CAIRO_EXTEND_PAD);
        cairo_rectangle(cr,0,0,width,height);
        cairo_fill(cr);
        cairo_surface_destroy(s);
    }

    void chart(cairo_t* cr,int w,int h) const {
        cairo_set_source_rgba(cr,1,1,1,.09);
        cairo_set_line_width(cr,1);
        for (int i=1; i<4; ++i) {
            cairo_move_to(cr, w*i/4+.5,0); cairo_line_to(cr,w*i/4+.5,h);
            cairo_move_to(cr, 0,h*i/4+.5); cairo_line_to(cr,w,h*i/4+.5);
        }
        cairo_stroke(cr);
        if (!width) return;
        int top=1;
        for (auto& c: hist)
            top=std::max(top,*std::max_element(c.begin()+1,c.end()-1));
        const double rgb[3][3]={{1,.29,.31},{.14,.84,.55},{.24,.56,1}};
        cairo_set_operator(cr,CAIRO_OPERATOR_SCREEN);
        for (int k=0;k<3;++k) {
            cairo_move_to(cr,0,h);
            for(int i=0;i<256;++i)
                cairo_line_to(cr,i*(w-1)/255.,h-(h-4)*std::min(1.,std::sqrt(double(hist[k][i])/top)));
            cairo_line_to(cr,w,h);
            cairo_set_source_rgba(cr,rgb[k][0],rgb[k][1],rgb[k][2],.52);
            cairo_fill_preserve(cr);
            cairo_set_source_rgba(cr,rgb[k][0],rgb[k][1],rgb[k][2],.9);
            cairo_stroke(cr);
        }
    }
};

struct View {
    Frame before, after;
    std::optional<dd::Edits> temporary;
    const DisplayProfile* monitor=nullptr;
    bool zoom=false, compare=false, dirty=true, cropping=false, clipping=false;
    int origin_x=0,origin_y=0;
    Crop crop;
    double split=.5, cx=.5, cy=.5;
    double left=0, top=0, width=0, height=0;
    int previous_w=0, previous_h=0, density=1;

    void draw(cairo_t* cr, int w, int h, const Session& s, GtkWidget* histogram, int device_scale=1,
              bool managed=false) {
        if (!s.original.width) return;
        if (!managed && (dirty || (zoom && (w!=previous_w || h!=previous_h || density!=device_scale)))) {
            density=device_scale;
            auto edits=temporary.value_or(s.edits);
            if(cropping) edits.geometry=crop.frame();
            auto full=dd::output_size(s.original,edits.geometry);
            const auto& im=zoom || std::max(full.width,full.height)<=1600 ? s.original : s.small;
            auto [pw,ph]=dd::output_size(im,edits.geometry);
            int x0=0,y0=0;
            if (zoom) {
                pw=std::min(full.width,w*density);
                ph=std::min(full.height,h*density);
                x0=std::clamp(int(full.width*cx)-pw/2,0,full.width-pw);
                y0=std::clamp(int(full.height*cy)-ph/2,0,full.height-ph);
                cx=(x0+pw*.5)/full.width;
                cy=(y0+ph*.5)/full.height;
            }
            origin_x=x0; origin_y=y0;
            after.develop(im,edits,x0,y0,pw,ph,clipping);
            if(monitor) monitor->convert(after.pixels);
            if(compare) {
                auto baseline=s.baseline;
                baseline.geometry=edits.geometry;
                before.develop(im,baseline,x0,y0,pw,ph);
                if(monitor) monitor->convert(before.pixels);
            }
            if(histogram) gtk_widget_queue_draw(histogram);
            dirty=false; previous_w=w; previous_h=h;
        }
        if(!after.width || (compare && !before.width)) return;
        const double available=h-(cropping?54.:0.);
        // Only the full-resolution crop sets framing. A change in the preview
        // texture must never change the position of a single canvas edge.
        auto full=dd::output_size(s.original,cropping?crop.frame():s.edits.geometry);
        double scale=zoom ? 1./density : std::min((w-48.)/full.width,(available-36.)/full.height);
        if (scale<=0) return;
        width=scale*(zoom?after.width:full.width); height=scale*(zoom?after.height:full.height);
        left=(w-width)*.5; top=(available-height)*.5;
        if(zoom) { left=std::floor(left*density)/density; top=std::floor(top*density)/density; }
        cairo_save(cr);
        cairo_translate(cr,left,top);
        cairo_scale(cr,width/after.width,height/after.height);
        // Rasterize the photo bounds and split clip on whole device pixels.
        // The image filter still samples the original fractional transform.
        cairo_set_antialias(cr,CAIRO_ANTIALIAS_NONE);
        after.paint(cr,zoom);
        if (compare) {
            cairo_rectangle(cr,0,0,split*after.width,after.height);
            cairo_clip(cr);
            before.paint(cr,zoom);
        }
        cairo_restore(cr);
        if(cropping) {
            cairo_save(cr); cairo_translate(cr,left,top);
            crop.draw(cr,width,height);
            cairo_restore(cr);
        }
        if (compare) {
            double x=left+split*width, mid=h*.5;
            cairo_set_source_rgba(cr,1,1,1,.96);
            cairo_set_line_width(cr,1.5);
            cairo_move_to(cr,x,top); cairo_line_to(cr,x,top+height); cairo_stroke(cr);
            cairo_arc(cr,x,mid,13,0,2*G_PI); cairo_fill(cr);
            cairo_set_source_rgb(cr,.12,.14,.15);
            for(int sign: {-1,1}) {
                cairo_move_to(cr,x+sign*3,mid-3);
                cairo_line_to(cr,x+sign*6,mid);
                cairo_line_to(cr,x+sign*3,mid+3);
            }
            cairo_stroke(cr);
        }
    }
};
