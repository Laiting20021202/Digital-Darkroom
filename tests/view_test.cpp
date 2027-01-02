#include "preview.hpp"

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
    // Fractional FIT edges must cover complete device pixels, including
    // both sides of the comparison clip, without sampling the canvas color.
    for(int density:{1,2}) for(int turns:{0,1}) for(bool compare:{false,true}) {
        constexpr int w=133,h=119;
        Session s;
        s.original={127,83,std::vector<float>(127*83*3,.23f)};
        s.edits.geometry.turns=turns;
        s.edits.exposure=1;
        View v;
        v.compare=compare;
        v.split=.41;
        auto paint=[&](double background) {
            std::vector<uint32_t> pixels(w*h*density*density);
            auto* surface=cairo_image_surface_create_for_data(reinterpret_cast<unsigned char*>(pixels.data()),
                CAIRO_FORMAT_RGB24,w*density,h*density,4*w*density);
            cairo_surface_set_device_scale(surface,density,density);
            auto* cr=cairo_create(surface);
            cairo_set_source_rgb(cr,background,background,background);
            cairo_paint(cr);
            v.draw(cr,w,h,s,nullptr,density);
            cairo_surface_flush(surface);
            cairo_destroy(cr);
            cairo_surface_destroy(surface);
            return pixels;
        };
        auto dark=paint(0),light=paint(1);
        double divider=v.left+v.width*v.split;
        for(int y=0;y<h*density;++y) for(int x=0;x<w*density;++x) {
            double u=(x+.5)/density,z=(y+.5)/density;
            bool inside=u>=v.left && u<v.left+v.width && z>=v.top && z<v.top+v.height;
            int i=y*w*density+x;
            if(inside && dark[i]!=light[i]) return 10;
            if(compare && std::abs(u-divider)<14) continue; // split handle and line
            if(!inside) {
                if((dark[i]&0xffffffu)!=0 || (light[i]&0xffffffu)!=0xffffffu) return 11;
            } else {
                const auto& frame=compare && u<divider?v.before:v.after;
                if((dark[i]&0xffffffu)!=frame.pixels.front()) return 12;
            }
        }
    }
    // A stale request must never be consumed after a newer edit or ROI.
    {
        dd::Image src{320,240,std::vector<float>(320*240*3,.24f)};
        Preview worker;
        Preview::Job j{&src,{},{},7,9,300,200,true,true};
        j.edits.texture=20; j.edits.clarity=30;
        dd::LocalEdit mask; mask.a={0,0}; mask.b={.9f,.9f}; mask.exposure=.8f;
        j.edits.locals={mask};
        for(int n=0;n<6;++n) {
            j.edits.contrast=n*7;
            if(n==2) { j.edits.locals[0].exposure=1.5f; j.x+=5; }
            if(n==4) j.edits.geometry.turns=2;
            auto stale=j; stale.edits.exposure=-4;
            for(int k=0;k<10;++k) worker.submit(stale);
            worker.submit(j);
            std::optional<Preview::Result> result;
            for(int k=0;k<5000 && !result;++k) {
                result=worker.take();
                if(!result) std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
            if(!result || result->error || !result->before.width) return 7;
            Frame exact;
            exact.develop(src,j.edits,j.x,j.y,j.w,j.h,true);
            if(exact.pixels!=result->after.pixels || exact.hist!=result->after.hist) return 8;
        }
        worker.submit(j); worker.drain();
        if(worker.valid()) return 9;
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
