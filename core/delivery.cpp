#include "image.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <pango/pangocairo.h>
#include <png.h>

namespace dd {
HdrHistogram hdr_histogram(const Image& small,const Edits& e) {
    auto size=output_size(small,e.geometry);
    std::vector<float> row(3*size.width);
    HdrHistogram result;
    const float ceiling=std::exp2(e.headroom);
    for(int y=0;y<size.height;++y) {
        if(e.process>=11) render_float_row(small,e,y,row.data(),true);
        else render_hdr_row(small,e,y,row.data());
        for(int i=0;i<size.width*3;i+=3) {
            float peak=std::max({0.f,row[i],row[i+1],row[i+2]});
            if(!std::isfinite(peak)) throw std::runtime_error("HDR 像素無效");
            int bin=peak<=1 ? int(peak*127):128+int(32*std::log2(peak));
            ++result.bins[std::min(255,bin)];
            ++result.pixels;
            result.above_white+=peak>1;
            result.clipped+=peak>=ceiling;
            result.peak=std::max(peak,result.peak);
        }
    }
    return result;
}

WatermarkOverlay watermark_overlay(int width,int height,const Watermark& mark) {
    if(width<=0 || height<=0 || mark.anchor<0 || mark.anchor>8 ||
       !(mark.size>=1 && mark.size<=100 && mark.offset_x>=0 && mark.offset_x<=50 &&
         mark.offset_y>=0 && mark.offset_y<=50 && mark.opacity>=0 && mark.opacity<=100))
        throw std::runtime_error("浮水印設定無效");
    if((mark.text.empty() && mark.image.empty()) || !mark.opacity) return {};
    using Surface=std::unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)>;
    using Context=std::unique_ptr<cairo_t,decltype(&cairo_destroy)>;
    using Layout=std::unique_ptr<PangoLayout,decltype(&g_object_unref)>;
    Surface source(nullptr,cairo_surface_destroy);
    Layout layout(nullptr,g_object_unref);
    PangoRectangle bounds{};
    double scale=1;
    if(!mark.image.empty()) {
        png_image probe{};
        probe.version=PNG_IMAGE_VERSION;
        bool ok=png_image_begin_read_from_file(&probe,mark.image.c_str()) &&
                std::uint64_t(probe.width)*probe.height<=16000000;
        png_image_free(&probe);
        if(!ok) throw std::runtime_error("圖像浮水印需要 16 MP 以下的 PNG 檔");
        source.reset(cairo_image_surface_create_from_png(mark.image.c_str()));
        if(cairo_surface_status(source.get())!=CAIRO_STATUS_SUCCESS)
            throw std::runtime_error("圖像浮水印需要可讀取的 PNG 檔");
        bounds.width=cairo_image_surface_get_width(source.get());
        bounds.height=cairo_image_surface_get_height(source.get());
        scale=width*mark.size*.01/bounds.width;
    } else {
        if(mark.text.size()>2048 || !g_utf8_validate(mark.text.data(),mark.text.size(),nullptr))
            throw std::runtime_error("浮水印文字無效或過長");
        Surface measuring(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,1,1),cairo_surface_destroy);
        Context cr(cairo_create(measuring.get()),cairo_destroy);
        layout.reset(pango_cairo_create_layout(cr.get()));
        std::unique_ptr<PangoFontDescription,decltype(&pango_font_description_free)> font(
            pango_font_description_from_string("Sans Bold"),pango_font_description_free);
        pango_font_description_set_absolute_size(font.get(),std::clamp(std::min(width,height)*mark.size*.01,2.,1024.)*PANGO_SCALE);
        pango_layout_set_font_description(layout.get(),font.get());
        pango_layout_set_text(layout.get(),mark.text.c_str(),int(mark.text.size()));
        pango_layout_get_pixel_extents(layout.get(),&bounds,nullptr);
        if(bounds.width<1 || bounds.height<1) throw std::runtime_error("浮水印沒有可見文字");
    }
    scale=std::min({scale,double(width)/bounds.width,double(height)/bounds.height});
    WatermarkOverlay out;
    out.width=std::max(1,int(std::lround(bounds.width*scale)));
    out.height=std::max(1,int(std::lround(bounds.height*scale)));
    if(std::uint64_t(out.width)*out.height>16000000) throw std::runtime_error("浮水印過大，請調低比例");
    auto position=[](int length,int span,int anchor,float margin) {
        int gap=std::min(length-span,int(std::lround(length*margin*.01)));
        return anchor==0?gap:anchor==1?(length-span)/2:length-span-gap;
    };
    out.x=position(width,out.width,mark.anchor%3,mark.offset_x);
    out.y=position(height,out.height,mark.anchor/3,mark.offset_y);
    Surface surface(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,out.width,out.height),cairo_surface_destroy);
    Context cr(cairo_create(surface.get()),cairo_destroy);
    cairo_scale(cr.get(),scale,scale);
    if(source) {
        cairo_set_source_surface(cr.get(),source.get(),0,0);
        cairo_paint_with_alpha(cr.get(),mark.opacity*.01);
    } else {
        cairo_move_to(cr.get(),-bounds.x,-bounds.y);
        cairo_set_source_rgba(cr.get(),1,1,1,mark.opacity*.01);
        pango_cairo_show_layout(cr.get(),layout.get());
    }
    if(cairo_status(cr.get())!=CAIRO_STATUS_SUCCESS) throw std::runtime_error("無法繪製浮水印");
    cairo_surface_flush(surface.get());
    auto* pixels=cairo_image_surface_get_data(surface.get());
    int stride=cairo_image_surface_get_stride(surface.get());
    out.rgba.resize(4*size_t(out.width)*out.height);
    for(int y=0;y<out.height;++y) for(int x=0;x<out.width;++x) {
        std::uint32_t packed;
        std::memcpy(&packed,pixels+y*stride+4*x,4);
        auto* dst=&out.rgba[4*(y*out.width+x)];
        dst[3]=packed>>24;
        for(int i=0;i<3;++i) dst[i]=dst[3] ? std::min(255u,(((packed>>(16-8*i))&255)*255+dst[3]/2)/dst[3]):0;
    }
    return out;
}
} // namespace dd
