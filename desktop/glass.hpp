#pragma once

#include "view.hpp"

// Sample only beneath the floating controls. The scene-linear image and its
// histogram stay untouched, and Cairo owns all memory used by the overlay.
inline void draw_tool_glass(cairo_t* cr, GtkWidget* canvas, GtkWidget* tools, const View& view) {
    graphene_rect_t bounds;
    if (!tools || !gtk_widget_get_mapped(tools) || view.after.pixels.empty() ||
        view.width <= 0 || view.height <= 0 ||
        !gtk_widget_compute_bounds(tools, canvas, &bounds)) return;

    const double x = bounds.origin.x, y = bounds.origin.y;
    const double w = bounds.size.width, h = bounds.size.height;
    if (w < 1 || h < 1 || x >= view.left+view.width || x+w <= view.left ||
        y >= view.top+view.height || y+h <= view.top) return;

    // A small frosted backing with a curved sampling offset near the rim.
    const int nx = int(std::ceil(w/5)), ny = int(std::ceil(h/5));
    auto* backing = cairo_image_surface_create(CAIRO_FORMAT_RGB24, nx, ny);
    if (cairo_surface_status(backing) != CAIRO_STATUS_SUCCESS) {
        cairo_surface_destroy(backing);
        return;
    }
    auto* data = cairo_image_surface_get_data(backing);
    const int stride = cairo_image_surface_get_stride(backing);
    const auto sample = [&](double px, double py) -> uint32_t {
        const double u = (px-view.left)/view.width, v = (py-view.top)/view.height;
        if (u<0 || u>=1 || v<0 || v>=1) return 0x121416;
        const auto& frame = view.compare && u<view.split ? view.before : view.after;
        if (frame.pixels.empty()) return 0x121416;
        return frame.pixels[size_t(v*frame.height)*frame.width + int(u*frame.width)];
    };
    for (int j=0; j<ny; ++j) {
        auto* row = reinterpret_cast<uint32_t*>(data + j*stride);
        const double v = (j+.5)*h/ny;
        const double py = y+v + 0.6*(std::max(0., v-h+10)-std::max(0., 10-v));
        for (int i=0; i<nx; ++i) {
            const double u = (i+.5)*w/nx;
            const double px = x+u + 0.6*(std::max(0., u-w+10)-std::max(0., 10-u));
            unsigned r=0, g=0, b=0;
            for (int dy=-6;dy<=6;dy+=6)
                for (int dx=-6;dx<=6;dx+=6) {
                    const auto c = sample(px+dx,py+dy);
                    r += (c>>16)&255; g += (c>>8)&255; b += c&255;
                }
            // Keep white labels legible over bright skies without darkening
            // shadow detail. Apply the same highlight roll-off to all channels.
            const double peak = std::max({r,g,b}) / 9.;
            const double high = std::max(0., peak - 108);
            const double gain = high ? (108 + high*60/(high+60))/(9*peak) : 1./9;
            row[i] = (unsigned(r*gain)<<16) | (unsigned(g*gain)<<8) | unsigned(b*gain);
        }
    }
    cairo_surface_mark_dirty(backing);
    cairo_save(cr);
    cairo_translate(cr,x,y);
    const double radius = std::min({22.,w*.5,h*.5});
    cairo_new_sub_path(cr);
    cairo_arc(cr,w-radius,radius,radius,-G_PI_2,0);
    cairo_arc(cr,w-radius,h-radius,radius,0,G_PI_2);
    cairo_arc(cr,radius,h-radius,radius,G_PI_2,G_PI);
    cairo_arc(cr,radius,radius,radius,G_PI,3*G_PI_2);
    cairo_close_path(cr);
    cairo_clip(cr);
    cairo_scale(cr,w/nx,h/ny);
    cairo_set_source_surface(cr,backing,0,0);
    cairo_pattern_set_extend(cairo_get_source(cr),CAIRO_EXTEND_PAD);
    cairo_pattern_set_filter(cairo_get_source(cr),CAIRO_FILTER_BILINEAR);
    cairo_paint(cr);
    cairo_restore(cr);
    cairo_surface_destroy(backing);
}
