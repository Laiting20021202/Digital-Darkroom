#pragma once

#include "widgets.hpp"
#include "image.hpp"
#include <algorithm>
#include <cmath>
#include <functional>

struct ColorPanel {
    GtkWidget *graph{}, *point_label{}, *point_value{}, *output{}, *name{};
    std::array<GtkWidget*,3> scales{}, numbers{};
    std::function<void(dd::Edits,int)> edit;
    dd::Edits state;
    int channel=0, node=2, color=0;
    bool updating=false;
    double drag_start=0;
    static constexpr const char* names[]={"紅色","橙色","黃色","綠色","青色","藍色","紫色","洋紅"};
    static constexpr float dd::Hsl::*fields[]={&dd::Hsl::hue,&dd::Hsl::saturation,&dd::Hsl::luminance};

    void refresh(const dd::Edits& e) {
        state=e;
        updating=true;
        text(name,names[color]);
        for(int i=0;i<3;++i) {
            int v=std::lround(e.hsl[color].*fields[i]);
            gtk_range_set_value(GTK_RANGE(scales[i]),v);
            gtk_button_set_label(GTK_BUTTON(numbers[i]),((v>0?"+":"")+std::to_string(v)).c_str());
        }
        text(point_label,"輸入 "+std::to_string(node*25)+"%     輸出");
        const auto v=e.curves[channel][node]*100;
        gtk_range_set_value(GTK_RANGE(output),v);
        gtk_button_set_label(GTK_BUTTON(point_value),(std::to_string(std::lround(v))+"%").c_str());
        gtk_widget_queue_draw(graph);
        updating=false;
    }

    void plot(cairo_t* cr,int w,int h) const {
        cairo_translate(cr,10,10); w-=20; h-=20;
        cairo_set_line_width(cr,1);
        cairo_set_source_rgba(cr,1,1,1,.13);
        for(int k=0;k<=4;++k) {
            cairo_move_to(cr,w*k/4.,0); cairo_line_to(cr,w*k/4.,h);
            cairo_move_to(cr,0,h*k/4.); cairo_line_to(cr,w,h*k/4.);
        }
        cairo_move_to(cr,0,h); cairo_line_to(cr,w,0); cairo_stroke(cr);
        constexpr double colors[][3]={{.88,.93,.95},{1,.42,.39},{.37,.9,.61},{.39,.7,1}};
        const auto& rgb=colors[channel];
        auto& curve=state.curves[channel];
        cairo_set_source_rgb(cr,rgb[0],rgb[1],rgb[2]); cairo_set_line_width(cr,2);
        for(int i=0;i<=w;++i) cairo_line_to(cr,i,(1-dd::sample_curve(curve,float(i)/w))*h);
        cairo_stroke(cr);
        for(int i=0;i<5;++i) {
            cairo_arc(cr,w*i/4.,h*(1-curve[i]),i==node?6:4,0,2*G_PI);
            cairo_set_source_rgb(cr,.12,.14,.15); cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr,rgb[0],rgb[1],rgb[2]);
            if(i==node) cairo_fill(cr); else cairo_stroke(cr);
        }
    }

    GtkWidget* curves() {
        auto* page=box(nullptr,13,true);
        gtk_widget_add_css_class(page,"group");
        label(page,"色調曲線","heading");
        auto* channels=segments(page);
        GtkWidget* first=nullptr;
        int i=0;
        for(auto title:{"RGB","紅","綠","藍"}) {
            auto* b=selector(channels,title,first,i++,G_CALLBACK(+[](GtkToggleButton* b,ColorPanel* p){
                if(gtk_toggle_button_get_active(b)) { p->channel=choice(b); p->refresh(p->state); }
            }),this);
            if(!first) first=b;
        }
        graph=add(page,gtk_drawing_area_new(),"chart");
        gtk_widget_set_size_request(graph,200,247);
        gtk_widget_set_cursor_from_name(graph,"crosshair");
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(graph),[](GtkDrawingArea*,cairo_t* cr,int w,int h,gpointer p){
            static_cast<ColorPanel*>(p)->plot(cr,w,h);
        },this,nullptr);
        auto* drag=gtk_gesture_drag_new();
        g_signal_connect(drag,"drag-begin",G_CALLBACK(+[](GtkGestureDrag*,double x,double,ColorPanel* p) {
            p->node=std::clamp(int(std::lround(4*(x-10)/(gtk_widget_get_width(p->graph)-20))),0,4);
            p->drag_start=p->state.curves[p->channel][p->node];
            p->refresh(p->state);
        }),this);
        g_signal_connect(drag,"drag-update",G_CALLBACK(+[](GtkGestureDrag*,double,double dy,ColorPanel* p){
            gtk_range_set_value(GTK_RANGE(p->output),100*(p->drag_start-dy/(gtk_widget_get_height(p->graph)-20)));
        }),this);
        gtk_widget_add_controller(graph,GTK_EVENT_CONTROLLER(drag));
        auto* row=box(page,5);
        point_label=label(row,"","caption",true);
        point_value=button(row,nullptr,"","重設此節點",G_CALLBACK(+[](GtkButton*,ColorPanel* p){
            gtk_range_set_value(GTK_RANGE(p->output),p->node*25);
        }),this,"number");
        output=add(page,gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,0,100,1),"slider");
        gtk_range_set_round_digits(GTK_RANGE(output),0);
        gtk_accessible_update_property(GTK_ACCESSIBLE(output),GTK_ACCESSIBLE_PROPERTY_LABEL,"節點輸出",-1);
        g_signal_connect(output,"value-changed",G_CALLBACK(+[](GtkRange* r,ColorPanel* p){
            if(p->updating) return;
            auto e=p->state;
            e.curves[p->channel][p->node]=float(gtk_range_get_value(r)/100.);
            p->edit(e,10+p->channel*5+p->node);
        }),this);
        label(page,"上下拖曳節點，或選取節點後微調","muted");
        button(page,nullptr,"重設目前通道","只重設目前通道",G_CALLBACK(+[](GtkButton*,ColorPanel* p){
            auto e=p->state; e.curves[p->channel]=dd::identity_curve; p->edit(e,-1);
        }),this);
        return page;
    }

    GtkWidget* mixer() {
        auto* page=box(nullptr,13,true);
        gtk_widget_add_css_class(page,"group");
        auto* head=box(page,4);
        label(head,"混色器","heading",true);
        name=label(head,"","accent");
        auto* swatches=box(page,0);
        gtk_box_set_homogeneous(GTK_BOX(swatches),TRUE);
        GtkWidget* first=nullptr;
        for(int i=0;i<8;++i) {
            auto* b=selector(swatches,"",first,i,G_CALLBACK(+[](GtkToggleButton* b,ColorPanel* p){
                if(gtk_toggle_button_get_active(b)) { p->color=choice(b); p->refresh(p->state); }
            }),this);
            gtk_button_set_child(GTK_BUTTON(b),nullptr);
            if(!first) first=b;
            gtk_widget_set_halign(b,GTK_ALIGN_CENTER);
            gtk_widget_add_css_class(b,"swatch");
            gtk_widget_add_css_class(b,("hue"+std::to_string(i)).c_str());
            gtk_widget_set_tooltip_text(b,names[i]);
            gtk_accessible_update_property(GTK_ACCESSIBLE(b),GTK_ACCESSIBLE_PROPERTY_LABEL,names[i],-1);
        }
        gtk_widget_set_margin_top(swatches,5); gtk_widget_set_margin_bottom(swatches,9);
        int i=0;
        for(auto title:{"色相","飽和度","明亮度"}) {
            auto* row=box(page,4);
            label(row,title,"caption",true);
            numbers[i]=button(row,nullptr,"0","重設此數值",G_CALLBACK(+[](GtkButton* b,ColorPanel* p){
                for(int k=0;k<3;++k) if(GTK_WIDGET(b)==p->numbers[k]) gtk_range_set_value(GTK_RANGE(p->scales[k]),0);
            }),this,"number");
            auto* r=add(page,gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,-100,100,1),"slider");
            gtk_widget_add_css_class(r,i==0?"saturation":i==1?"vibrance":"exposure");
            gtk_range_set_round_digits(GTK_RANGE(r),0);
            gtk_accessible_update_property(GTK_ACCESSIBLE(r),GTK_ACCESSIBLE_PROPERTY_LABEL,title,-1);
            scales[i++]=r;
            g_signal_connect(r,"value-changed",G_CALLBACK(+[](GtkRange* r,ColorPanel* p){
                if(p->updating) return;
                for(int j=0;j<3;++j) if(p->scales[j]==GTK_WIDGET(r)) {
                    auto e=p->state;
                    e.hsl[p->color].*fields[j]=float(gtk_range_get_value(r));
                    p->edit(e,30+p->color*3+j);
                }
            }),this);
        }
        button(page,nullptr,"重設此色系","只重設目前色系",G_CALLBACK(+[](GtkButton*,ColorPanel* p){
            auto e=p->state; e.hsl[p->color]=dd::Hsl{}; p->edit(e,-1);
        }),this);
        return page;
    }
};
