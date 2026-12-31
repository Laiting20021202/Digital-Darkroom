#pragma once

#include "session.hpp"
#include <gtk/gtk.h>
#include <algorithm>
#include <cmath>

struct Frame {
    std::vector<uint32_t> pixels;
    std::array<std::array<int, 256>, 3> hist{};
    int width=0, height=0;

    void develop(const dd::Image& image, const dd::Edits& edits) {
        width=image.width;
        height=image.height;
        pixels.resize(size_t(width)*height);
        hist = {};
        std::vector<uint16_t> line(width*3);
        for (int y=0; y<height; ++y) {
            dd::render_row(image, edits, y, line.data());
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
    bool zoom=false, compare=false, dirty=true;
    double split=.5, cx=.5, cy=.5;
    double left=0, top=0, width=0, height=0;
    int previous_w=0, previous_h=0, density=1;

    void draw(cairo_t* cr, int w, int h, const Session& s, GtkWidget* histogram, int device_scale=1) {
        if (!s.original.width) return;
        if (dirty || (zoom && (w!=previous_w || h!=previous_h || density!=device_scale))) {
            density=device_scale;
            const dd::Image* im=&s.small;
            dd::Image part;
            if (zoom) {
                // A 1:1 view copies only the visible region, never a full-size display buffer.
                auto& src=s.original;
                part.width=std::min(src.width,w*density);
                part.height=std::min(src.height,h*density);
                int x0=std::clamp(int(src.width*cx)-part.width/2,0,src.width-part.width);
                int y0=std::clamp(int(src.height*cy)-part.height/2,0,src.height-part.height);
                cx=(x0+part.width*.5)/src.width;
                cy=(y0+part.height*.5)/src.height;
                part.rgb.resize(size_t(part.width)*part.height*3);
                for(int y=0;y<part.height;++y)
                    std::copy_n(src.rgb.data()+((y0+y)*size_t(src.width)+x0)*3, part.width*3,
                                part.rgb.data()+size_t(y)*part.width*3);
                im=&part;
            }
            after.develop(*im,s.edits);
            if (compare) before.develop(*im,{});
            if(histogram) gtk_widget_queue_draw(histogram);
            dirty=false; previous_w=w; previous_h=h;
        }
        double scale=zoom ? 1./density : std::min((w-56.)/after.width,(h-44.)/after.height);
        if (scale<=0) return;
        width=scale*after.width; height=scale*after.height;
        left=(w-width)*.5; top=(h-height)*.5;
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
