#pragma once

#include "session.hpp"
#include "crop.hpp"
#include <gtk/gtk.h>
#include <algorithm>
#include <cmath>

struct Frame {
    std::vector<uint32_t> pixels;
    std::array<std::array<int, 256>, 3> hist{};
    int width=0, height=0;

    void develop(const dd::Image& image, const dd::Edits& edits, int x0, int y0, int w, int h) {
        width=w;
        height=h;
        pixels.resize(size_t(width)*height);
        hist = {};
        std::vector<uint16_t> line(width*3);
        for (int y=0; y<height; ++y) {
            dd::render_span(image, edits, x0, y+y0, width, line.data());
            for (int x=0; x<width; ++x) {
                unsigned r=(line[x*3]+128)/257, g=(line[x*3+1]+128)/257, b=(line[x*3+2]+128)/257;
                pixels[size_t(y)*width+x]=(r<<16)|(g<<8)|b;
                ++hist[0][r]; ++hist[1][g]; ++hist[2][b];
            }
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
    bool zoom=false, compare=false, dirty=true, cropping=false, draft=false;
    Crop crop;
    double split=.5, cx=.5, cy=.5;
    double left=0, top=0, width=0, height=0;
    int previous_w=0, previous_h=0, density=1;

    void draw(cairo_t* cr, int w, int h, const Session& s, GtkWidget* histogram, int device_scale=1) {
        if (!s.original.width) return;
        if (dirty || (zoom && (w!=previous_w || h!=previous_h || density!=device_scale))) {
            density=device_scale;
            auto edits=s.edits;
            if(cropping) edits.geometry=crop.frame();
            auto full=dd::output_size(s.original,edits.geometry);
            const auto& im=zoom || std::max(full.width,full.height)<=1600 ? s.original
                         : draft ? s.draft : s.small;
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
            after.develop(im,edits,x0,y0,pw,ph);
            if(compare) {
                auto baseline=s.baseline;
                baseline.geometry=edits.geometry;
                before.develop(im,baseline,x0,y0,pw,ph);
            }
            if(histogram) gtk_widget_queue_draw(histogram);
            dirty=false; previous_w=w; previous_h=h;
        }
        const double available=h-(cropping?54.:0.);
        double scale=zoom ? 1./density : std::min((w-48.)/after.width,(available-36.)/after.height);
        if (scale<=0) return;
        width=scale*after.width; height=scale*after.height;
        left=(w-width)*.5; top=(available-height)*.5;
        if(zoom) { left=std::floor(left*density)/density; top=std::floor(top*density)/density; }
        cairo_save(cr);
        cairo_translate(cr,left,top);
        cairo_scale(cr,scale,scale);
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
