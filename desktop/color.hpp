#pragma once

#include "curves.hpp"
#include "grading.hpp"

struct ColorPanel : ColorSettings {
    CurveEditor curve{*this};
    GradePanel grades{*this};
    std::function<void(int)> target;
    std::array<ColorSlider,3> sliders;
    std::array<GtkWidget*,3> targets{};
    std::array<GtkWidget*,8> swatches{};
    GtkWidget *name{}, *mono{};
    int color=0, displayed=-1;
    static constexpr const char* names[]={"紅色","橙色","黃色","綠色","青色","藍色","紫色","洋紅"};
    static constexpr float dd::Hsl::*fields[]={&dd::Hsl::hue,&dd::Hsl::saturation,&dd::Hsl::luminance};

    GtkWidget* curves() { return curve.build(); }
    GtkWidget* grading() { return grades.build(); }

    void set_target(int mode) {
        for (int i=0;i<3;++i) if (targets[i])
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(targets[i]),i==mode);
    }

    void refresh(const dd::Edits& e) {
        state=e;
        curve.refresh();
        grades.refresh();
        refresh_mixer();
    }

    void refresh_mixer() {
        if (!mono) return;
        const bool bw=state.monochrome;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(mono),bw);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(swatches[color]),TRUE);
        text(name,names[color]);
        for (int i=0;i<3;++i) {
            sliders[i].set(state.hsl[color].*fields[i]);
            gtk_widget_set_visible(sliders[i].row,!bw || i==2);
            gtk_widget_set_sensitive(targets[i],!bw || i==2);
            if (color!=displayed) {
                auto* scale=sliders[i].scale;
                if (displayed>=0) gtk_widget_remove_css_class(scale,("band"+std::to_string(displayed)).c_str());
                gtk_widget_add_css_class(scale,("band"+std::to_string(color)).c_str());
            }
        }
        displayed=color;
    }

    GtkWidget* mixer() {
        auto* page=box(nullptr,12,true);
        gtk_widget_add_css_class(page,"group");
        auto* head=box(page,8);
        label(head,"顏色混合","heading");
        name=label(head,"","accent",true);
        mono=button(head,nullptr,"黑白","以八個色系的明度混合黑白影像",G_CALLBACK(+[](GtkButton* b,ColorPanel* p) {
            auto e=p->state;
            e.monochrome=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b));
            if (p->target) p->target(-1);
            p->edit(std::move(e),-1);
        }),this,"compact",true);
        auto* colors=box(page);
        gtk_box_set_homogeneous(GTK_BOX(colors),TRUE);
        for (int i=0;i<8;++i) {
            auto* b=selector(colors,"",swatches[0],i,G_CALLBACK(+[](GtkToggleButton* b,ColorPanel* p) {
                if (!gtk_toggle_button_get_active(b) || p->color==choice(b)) return;
                p->color=choice(b);
                p->refresh_mixer();
            }),this);
            swatches[i]=b;
            color_selector_keys(b);
            gtk_button_set_child(GTK_BUTTON(b),nullptr);
            gtk_widget_set_halign(b,GTK_ALIGN_CENTER);
            gtk_widget_add_css_class(b,"swatch");
            gtk_widget_add_css_class(b,("hue"+std::to_string(i)).c_str());
            gtk_widget_set_tooltip_text(b,names[i]);
            gtk_accessible_update_property(GTK_ACCESSIBLE(b),GTK_ACCESSIBLE_PROPERTY_LABEL,names[i],-1);
        }
        gtk_widget_set_margin_top(colors,4); gtk_widget_set_margin_bottom(colors,5);
        const char* titles[]={"色相","飽和度","明度"};
        auto* direct=box(page,4);
        label(direct,"目標調整","caption",true);
        for (int i=0;i<3;++i) {
            targets[i]=button(direct,nullptr,titles[i],"在相片上按住並向任一方向拖曳調整此項",G_CALLBACK(+[](GtkButton* b,ColorPanel* p) {
                int mode=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)) ? choice(GTK_TOGGLE_BUTTON(b)) : -1;
                p->set_target(mode);
                if (p->target) p->target(mode);
            }),this,"compact",true);
            g_object_set_data(G_OBJECT(targets[i]),"choice",GINT_TO_POINTER(i));
            const char* style=i==0?"hue-shift":i==1?"chroma":"exposure";
            sliders[i].build(page,titles[i],-100,100,1,style,[this,i](float v) {
                auto e=state;
                e.hsl[color].*fields[i]=v;
                edit(std::move(e),200+color*3+i);
            });
        }
        button(page,nullptr,"重設此色系","僅重設目前色系，黑白模式僅重設明度",G_CALLBACK(+[](GtkButton*,ColorPanel* p) {
            auto e=p->state;
            if (e.monochrome) e.hsl[p->color].luminance=0;
            else e.hsl[p->color]={};
            p->edit(std::move(e),-1);
        }),this);
        refresh_mixer();
        return page;
    }
};
