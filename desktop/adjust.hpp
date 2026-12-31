#pragma once

#include "color_widgets.hpp"
#include "session.hpp"
#include "view.hpp"
#include <optional>

// Only sample the scene-linear source. Display overlays and the edited hue
// must not feed back into the white balance / targeted mixer.
inline std::optional<std::array<float,3>> pick_linear(const Session& s,const View& v,double x,double y,bool neutral=false) {
    if(!v.width || !v.height) return {};
    double u=(x-v.left)/v.width, t=(y-v.top)/v.height;
    if(u<0 || t<0 || u>=1 || t>=1) return {};
    auto& src=s.original;
    auto& g=s.edits.geometry;
    auto size=dd::output_size(src,g);
    auto [sx,sy]=dd::source_xy(src,g,v.origin_x+u*(v.zoom?v.after.width:size.width)-.5,
                                    v.origin_y+t*(v.zoom?v.after.height:size.height)-.5);
    std::array<float,3> sum{},squared{};
    int count=0;
    for(int j=-3;j<=3;++j) for(int i=-3;i<=3;++i) {
        int px=int(std::lround(sx))+i,py=int(std::lround(sy))+j;
        if(px<0 || py<0 || px>=src.width || py>=src.height) continue;
        auto p=dd::sample_linear(src,px,py,s.edits.v3);
        for(int k=0;k<3;++k) {
            if(neutral && (p[k]<=.001f || p[k]>=.999f)) return {};
            sum[k]+=p[k]; squared[k]+=p[k]*p[k];
        }
        ++count;
    }
    if(!count) return {};
    for(int k=0;k<3;++k) {
        sum[k]/=count;
        if(neutral && squared[k]/count>1.04f*sum[k]*sum[k]) return {};
    }
    return sum;
}

inline bool auto_white(const dd::Image& im,dd::Edits& e) {
    std::array<float,3> sum{};
    double weights=0;
    // Weight plausible neutrals instead of turning a dominant sunset gray.
    for(int y=0;y<im.height;y+=4) for(int x=0;x<im.width;x+=4) {
        auto* p=im.rgb.data()+3*(y*im.width+x);
        auto [lo,hi]=std::minmax_element(p,p+3);
        if(*lo<.025f || *hi>.90f || *lo<.5f*(*hi)) continue;
        float w=std::pow(*lo / *hi,4.f);
        for(int i=0;i<3;++i) sum[i]+=w*p[i];
        weights+=w;
    }
    if(weights<2) return false;
    for(auto& c:sum) c/=weights;
    return dd::white_balance(sum,e);
}

struct Transfer {
    static constexpr const char* names[]{"曝光","對比","高光","陰影","色溫","色調","自然飽和度","飽和度",
        "白色","黑色","明度降噪","色彩降噪","銳化","半徑","邊緣遮蔽","色調曲線","混色與黑白","色彩分級","效果","鏡頭校正","HDR"};
    std::array<GtkWidget*,std::size(names)> checks{};
    GtkWidget* paste{};

    dd::Edits apply(const dd::Edits& src,dd::Edits dst) const {
        auto selected=[&](int i){ return gtk_check_button_get_active(GTK_CHECK_BUTTON(checks[i])); };
        for(int i=0;i<15;++i) if(selected(i)) {
            auto f=i<8?controls[i].field:extra_controls[i-8].field;
            dst.*f=src.*f;
        }
        if(selected(15)) { dst.curves=src.curves; dst.points=src.points; }
        if(selected(16)) { dst.hsl=src.hsl; dst.monochrome=src.monochrome; }
        if(selected(17)) { dst.grades=src.grades; dst.blend=src.blend; dst.balance=src.balance; }
        for(int i=0;i<int(std::size(effect_controls));++i) if(selected(i<5?18:19)) {
            auto f=effect_controls[i].field;
            dst.*f=src.*f;
        }
        if(selected(19)) dst.geometry.distortion=src.geometry.distortion;
        if(selected(20)) { dst.hdr=src.hdr; dst.headroom=src.headroom; }
        return dst;
    }

    GtkWidget* build(GtkWidget* parent,GCallback copy,GCallback paste_cb,gpointer data) {
        auto* b=add(parent,gtk_menu_button_new());
        gtk_menu_button_set_label(GTK_MENU_BUTTON(b),"複製與貼上");
        auto* popup=gtk_popover_new();
        auto* body=box(nullptr,8,true);
        gtk_popover_set_child(GTK_POPOVER(popup),body);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(b),popup);
        label(body,"選擇要貼上的調整","heading");
        auto* grid=add(body,gtk_grid_new());
        gtk_grid_set_column_spacing(GTK_GRID(grid),8);
        for(int i=0;i<int(checks.size());++i) {
            checks[i]=gtk_check_button_new_with_label(names[i]);
            gtk_check_button_set_active(GTK_CHECK_BUTTON(checks[i]),i!=19);
            gtk_grid_attach(GTK_GRID(grid),checks[i],i%2,i/2,1,1);
        }
        auto* row=box(body,6);
        for(auto title:{"全選","清除"}) {
            auto* action=add(row,gtk_button_new_with_label(title),"flat");
            g_signal_connect(action,"clicked",G_CALLBACK(+[](GtkButton* b,Transfer* t){
                bool all=g_str_equal(gtk_button_get_label(b),"全選");
                for(auto w:t->checks) gtk_check_button_set_active(GTK_CHECK_BUTTON(w),all);
            }),this);
        }
        auto* actions=box(body,6);
        button(actions,nullptr,"複製","複製  Ctrl+C",copy,data);
        paste=button(actions,nullptr,"貼上所選","貼上  Ctrl+V",paste_cb,data,"primary");
        return b;
    }
};
