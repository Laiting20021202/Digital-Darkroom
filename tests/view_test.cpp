#include "view.hpp"

// Odd margins at native zoom must not blend adjacent pixels, even on HiDPI.
int main() {
    const dd::Image large{6024,4024,{}};
    Crop crop;
    crop.begin(.5,.5,1000,600);
    crop.drag(.002,.001);
    if(crop.bounds!=dd::Geometry{}) return 2;
    crop.drag(-.3,.4);
    if(crop.bounds!=dd::Geometry{0,0,.2,.5,.5,.9}) return 3;
    for(unsigned i=2;i<std::size(Crop::presets);++i) {
        crop=Crop{};
        crop.bounds.distortion=-35;
        crop.constrain(large,i);
        for(float angle:{-45.f,-3.f,0.f,1.f,3.f,45.f}) {
            crop.bounds.angle=angle;
            if(crop.frame().distortion!=-35 || crop.result(large,i).distortion!=-35) return 6;
            auto size=dd::output_size(large,crop.result(large,i));
            if(size.width*Crop::presets[i].height!=size.height*Crop::presets[i].width) return 4;
        }
    }
    // Edits can change the texture, never the full-resolution framing.
    for(int turns:{0,1}) for(int density:{1,2}) {
        Session s;
        s.original=large;
        s.small={31,21,std::vector<float>(31*21*3,.33f)};
        s.edits.geometry={turns,7.2f,.14,.2,.89,.94};
        auto* surface=cairo_image_surface_create(CAIRO_FORMAT_RGB24,803*density,601*density);
        cairo_surface_set_device_scale(surface,density,density);
        auto* cr=cairo_create(surface);
        View v;
        v.draw(cr,803,601,s,nullptr,density);
        auto edges=[&]{return std::array{v.left,v.top,v.width,v.height};};
        auto original=edges();
        auto pixels=v.after.pixels;
        s.edits.contrast=15;
        v.dirty=v.compare=true;
        v.draw(cr,803,601,s,nullptr,density);
        if(edges()!=original || pixels!=v.before.pixels || pixels==v.after.pixels) return 5;
        cairo_destroy(cr);
        cairo_surface_destroy(surface);
    }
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
