#include "view.hpp"

// Odd margins at native zoom must not blend adjacent pixels, even on HiDPI.
int main() {
    Session photo;
    photo.original = {10,10,{}};
    for(int i=0;i<100;++i)
        photo.original.rgb.insert(photo.original.rgb.end(),3,float(i%2));
    for(int density : {1,2}) {
        auto* surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,11*density,11*density);
        cairo_surface_set_device_scale(surface,density,density);
        auto* cr=cairo_create(surface);
        View view;
        view.zoom=true;
        view.draw(cr,11,11,photo,nullptr,density);
        cairo_surface_flush(surface);
        auto* pixels=reinterpret_cast<uint32_t*>(cairo_image_surface_get_data(surface));
        int start=(11*density-10)/2;
        for(int i=0;i<10;++i)
            if((pixels[start*11*density+start+i]&255u)!=unsigned(i%2)*255) return 1;
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
    }
}
