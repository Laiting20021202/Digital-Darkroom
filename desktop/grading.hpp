#pragma once

#include "color_widgets.hpp"
#include <memory>

struct GradePanel {
    explicit GradePanel(ColorSettings& s) : settings(s) {}
    ColorSettings& settings;
    int band=0;
    std::array<ColorSlider,5> controls;
    std::array<GtkWidget*,4> bands{};
    GtkWidget* wheel{};
    GtkWidget* shared{};
    std::unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)> disc{nullptr,cairo_surface_destroy};
    static constexpr int pixels=384;

    static double hue(double x,double y) {
        return std::fmod(std::atan2(-y,x)*180/G_PI+360.,360.);
    }

    // Cache the color field once. Dragging only moves the selection marker.
    void field() {
        disc.reset(cairo_image_surface_create(CAIRO_FORMAT_RGB24,pixels,pixels));
        if (cairo_surface_status(disc.get())!=CAIRO_STATUS_SUCCESS) return;
        auto* data=cairo_image_surface_get_data(disc.get());
        for(int j=0;j<pixels;++j) {
            auto* row=reinterpret_cast<uint32_t*>(data+j*cairo_image_surface_get_stride(disc.get()));
            for(int i=0;i<pixels;++i) {
                double x=(i+.5)*2/pixels-1, y=(j+.5)*2/pixels-1;
                float r,g,b,s=std::min(1.,std::hypot(x,y));
                gtk_hsv_to_rgb(hue(x,y)/360,s,.53f+.43f*s,&r,&g,&b);
                row[i]=(unsigned(r*255)<<16)|(unsigned(g*255)<<8)|unsigned(b*255);
            }
        }
        cairo_surface_mark_dirty(disc.get());
    }

    static double radius(int w,int h) { return std::max(1,std::min(w,h)/2-10); }

    void draw(cairo_t* cr,int w,int h) {
        if (!disc) field();
        const double r=radius(w,h);
        cairo_translate(cr,w*.5,h*.5);
        cairo_arc(cr,0,0,r,0,2*G_PI);
        cairo_save(cr);
        cairo_clip(cr);
        cairo_translate(cr,-r,-r);
        cairo_scale(cr,2*r/pixels,2*r/pixels);
        cairo_set_source_surface(cr,disc.get(),0,0);
        cairo_paint(cr);
        cairo_restore(cr);
        cairo_set_source_rgba(cr,1,1,1,.32);
        cairo_set_line_width(cr,1);
        for (int i=1;i<=3;++i) {
            cairo_new_sub_path(cr);
            cairo_arc(cr,0,0,r*i/3.,0,2*G_PI);
        }
        cairo_stroke(cr);
        const auto& g=settings.state.grades[band];
        const double a=g.hue*G_PI/180, x=r*std::cos(a)*g.saturation*.01, y=-r*std::sin(a)*g.saturation*.01;
        cairo_move_to(cr,0,0); cairo_line_to(cr,x,y); cairo_stroke(cr);
        cairo_arc(cr,x,y,6.,0,2*G_PI);
        cairo_set_source_rgb(cr,.06,.07,.08); cairo_set_line_width(cr,4); cairo_stroke_preserve(cr);
        cairo_set_source_rgb(cr,1,1,1); cairo_set_line_width(cr,2); cairo_stroke(cr);
    }

    void pick(double x,double y) {
        int w=gtk_widget_get_width(wheel),h=gtk_widget_get_height(wheel);
        x-=w*.5; y-=h*.5;
        auto e=settings.state;
        auto& g=e.grades[band];
        g.saturation=std::min(100.,std::round(100*std::hypot(x,y)/radius(w,h)));
        if (g.saturation) g.hue=std::round(hue(x,y));
        settings.edit(std::move(e),300+band*4);
    }

    void refresh() {
        if (!wheel) return;
        const auto& e=settings.state;
        const auto& g=e.grades[band];
        controls[0].set(g.hue);
        controls[1].set(g.saturation);
        controls[2].set(g.luminance);
        controls[3].set(e.blend,50);
        controls[4].set(e.balance);
        gtk_widget_set_visible(shared,band!=3);
        for (int i=0;i<4;++i) {
            if (e.grades[i]!=dd::Grade{}) gtk_widget_add_css_class(bands[i],"adjusted");
            else gtk_widget_remove_css_class(bands[i],"adjusted");
        }
        gtk_widget_queue_draw(wheel);
    }

    GtkWidget* build() {
        auto* page=box(nullptr,6,true);
        gtk_widget_add_css_class(page,"group");
        auto* header=box(page,4);
        label(header,"顏色分級","heading",true);
        button(header,nullptr,"重設色輪","只重設目前色輪",G_CALLBACK(+[](GtkButton*,GradePanel* p) {
            auto e=p->settings.state; e.grades[p->band]={}; p->settings.edit(std::move(e),-1);
        }),this,"number");
        auto* group=segments(page);
        gtk_box_set_homogeneous(GTK_BOX(group),FALSE);
        const char* titles[]={"陰影","中間色調","亮部","全域"};
        for (int i=0;i<4;++i) {
            bands[i]=selector(group,titles[i],bands[0],i,G_CALLBACK(+[](GtkToggleButton* b,GradePanel* p) {
                if (gtk_toggle_button_get_active(b)) { p->band=choice(b); p->refresh(); }
            }),this);
            color_selector_keys(bands[i]);
        }
        wheel=add(page,gtk_drawing_area_new(),"color-control");
        gtk_widget_set_size_request(wheel,190,192);
        gtk_widget_set_cursor_from_name(wheel,"crosshair");
        gtk_widget_set_tooltip_text(wheel,"角度調整色相，離圓心愈遠飽和度愈高");
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(wheel),[](GtkDrawingArea*,cairo_t* cr,int w,int h,gpointer p) {
            static_cast<GradePanel*>(p)->draw(cr,w,h);
        },this,nullptr);
        auto* drag=gtk_gesture_drag_new();
        g_signal_connect(drag,"drag-begin",G_CALLBACK(+[](GtkGestureDrag* d,double x,double y,GradePanel* p) {
            int w=gtk_widget_get_width(p->wheel); int h=gtk_widget_get_height(p->wheel);
            if (std::hypot(x-w*.5,y-h*.5)>radius(w,h)+6) {
                gtk_gesture_set_state(GTK_GESTURE(d),GTK_EVENT_SEQUENCE_DENIED);
                return;
            }
            p->pick(x,y);
        }),this);
        g_signal_connect(drag,"drag-update",G_CALLBACK(+[](GtkGestureDrag* d,double dx,double dy,GradePanel* p) {
            double x; double y;
            if (gtk_gesture_drag_get_start_point(d,&x,&y)) p->pick(x+dx,y+dy);
        }),this);
        gtk_widget_add_controller(wheel,GTK_EVENT_CONTROLLER(drag));
        auto* pair=box(page,6);
        gtk_box_set_homogeneous(GTK_BOX(pair),TRUE);
        shared=box(page,6,true);
        const char* names[]={"色相 °","飽和度","明度","混合","平衡"};
        for (int i=0;i<5;++i) {
            auto* container=i<2?pair:i==2?page:shared;
            controls[i].build(container,names[i],i==2||i==4?-100:0,i==0?360:100,1,
                              i==0?"spectrum":i==2?"exposure":nullptr,[this,i](float v) {
                auto e=settings.state;
                auto& g=e.grades[band];
                if (i==0) g.hue=v;
                if (i==1) g.saturation=v;
                if (i==2) g.luminance=v;
                if (i==3) e.blend=v;
                if (i==4) e.balance=v;
                settings.edit(std::move(e),i<3?301+band*4+i:317+i);
            });
        }
        gtk_box_reorder_child_after(GTK_BOX(page),shared,controls[2].row);
        refresh();
        return page;
    }
};
