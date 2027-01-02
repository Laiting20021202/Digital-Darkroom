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

// On a legacy photo, switching to a stronger curve while easing the slider
// towards zero could reverse the requested change in brightness.
inline bool use_highlight_curve(const dd::Edits& e,float value) {
    return e.highlight_curve || (e.process>=11 && e.raw_base &&
        (value==0 || value*e.highlights<0 || std::abs(value)>std::abs(e.highlights)));
}

struct Transfer {
    static constexpr const char* names[]{"曝光度","對比","亮部","陰影","色溫","色調","自然飽和度","飽和度",
        "白色","黑色","雜訊減少","色彩雜訊減少","銳化","半徑","銳化遮色片","曲線","顏色混合與黑白","顏色分級","效果","光學","HDR","描述檔","RAW 顯色與亮部復原"};
    std::array<GtkWidget*,std::size(names)> checks{};
    std::array<bool,std::size(names)> copied{};
    std::function<std::pair<dd::Edits,dd::Edits>()> modified;
    GtkWidget* paste{};

    bool capture() {
        auto selected=copied;
        for(size_t i=0;i<checks.size();++i)
            selected[i]=gtk_check_button_get_active(GTK_CHECK_BUTTON(checks[i]));
        if(std::none_of(selected.begin(),selected.end(),[](bool active){return active;})) return false;
        copied=selected;
        return true;
    }

    void select(int mode) {
        auto [e,base]=mode==1 && modified ? modified() : std::pair<dd::Edits,dd::Edits>{};
        std::array<bool,std::size(names)> changed{};
        for(int i=0;i<15;++i) {
            auto field=i<8?controls[i].field:extra_controls[i-8].field;
            changed[i]=e.*field!=base.*field;
        }
        changed[2]|=e.highlights!=0 && e.highlight_curve!=base.highlight_curve;
        changed[15]=e.splits!=base.splits || e.parametric!=base.parametric || e.curves!=base.curves || e.points!=base.points;
        changed[16]=e.hsl!=base.hsl || e.monochrome!=base.monochrome;
        changed[17]=e.grades!=base.grades || e.blend!=base.blend || e.balance!=base.balance;
        changed[19]=e.geometry.distortion!=base.geometry.distortion || e.geometry.optics!=base.geometry.optics;
        for(size_t i=0;i<std::size(detail_tools);++i) {
            auto f=detail_tools[i].field;
            changed[i==0?12:i<3?10:i<5?11:i<16?18:19]|=e.*f!=base.*f;
        }
        for(int i=0;i<int(std::size(effect_controls));++i) {
            auto field=effect_controls[i].field;
            changed[i<5?18:19]|=e.*field!=base.*field;
        }
        changed[20]=e.hdr!=base.hdr || e.headroom!=base.headroom;
        changed[21]=e.print_settings()!=base.print_settings() || e.look!=base.look || e.look_amount!=base.look_amount;
        changed[22]=e.recover!=base.recover || e.raw_base!=base.raw_base ||
                    e.camera_match!=base.camera_match || e.raw_standard!=base.raw_standard;
        for(size_t i=0;i<checks.size();++i)
            gtk_check_button_set_active(GTK_CHECK_BUTTON(checks[i]),
                mode==0 || (mode==1 && changed[i]) || (mode==2 && i!=19));
    }

    dd::Edits apply(const dd::Edits& src,dd::Edits dst) const {
        auto selected=[&](int i){ return copied[i]; };
        for(int i=0;i<15;++i) if(selected(i)) {
            auto f=i<8?controls[i].field:extra_controls[i-8].field;
            dst.*f=src.*f;
        }
        if(selected(2)) dst.highlight_curve=src.highlight_curve;
        if(selected(15)) { dst.splits=src.splits; dst.parametric=src.parametric; dst.curves=src.curves; dst.points=src.points; }
        if(selected(16)) { dst.hsl=src.hsl; dst.monochrome=src.monochrome; }
        if(selected(17)) { dst.grades=src.grades; dst.blend=src.blend; dst.balance=src.balance; }
        for(int i=0;i<int(std::size(effect_controls));++i) if(selected(i<5?18:19)) {
            auto f=effect_controls[i].field;
            dst.*f=src.*f;
        }
        if(selected(19)) { dst.geometry.distortion=src.geometry.distortion; dst.geometry.optics=src.geometry.optics; }
        for(size_t i=0;i<std::size(detail_tools);++i) if(selected(i==0?12:i<3?10:i<5?11:i<16?18:19)) {
            auto f=detail_tools[i].field;
            dst.*f=src.*f;
        }
        if(selected(20)) { dst.hdr=src.hdr; dst.headroom=src.headroom; }
        if(selected(21)) { dst.copy_print(src); dst.look=src.look; dst.look_amount=src.look_amount; }
        if(selected(22)) {
            dst.recover=src.recover; dst.raw_base=src.raw_base;
            dst.camera_match=src.camera_match; dst.raw_standard=src.raw_standard;
        }
        return dst;
    }

    GtkWidget* build(GtkWidget* parent,GCallback copy,GCallback paste_cb,gpointer data) {
        auto* b=add(parent,gtk_menu_button_new());
        gtk_menu_button_set_label(GTK_MENU_BUTTON(b),"複製與貼上設定");
        auto* popup=gtk_popover_new();
        auto* body=box(nullptr,8,true);
        gtk_popover_set_child(GTK_POPOVER(popup),body);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(b),popup);
        label(body,"選取要複製的設定","heading");
        auto* row=box(body,4);
        int mode=0;
        for(auto title:{"全部","已修改","預設","無"}) {
            auto* action=add(row,gtk_button_new_with_label(title),"compact");
            g_object_set_data(G_OBJECT(action),"mode",GINT_TO_POINTER(mode++));
            g_signal_connect(action,"clicked",G_CALLBACK(+[](GtkButton* b,Transfer* t){
                t->select(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"mode")));
            }),this);
        }
        auto* scroll=add(body,gtk_scrolled_window_new());
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll),250);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll),TRUE);
        auto* grid=gtk_grid_new();
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),grid);
        gtk_grid_set_column_spacing(GTK_GRID(grid),8);
        for(int i=0;i<int(checks.size());++i) {
            checks[i]=gtk_check_button_new_with_label(names[i]);
            gtk_check_button_set_active(GTK_CHECK_BUTTON(checks[i]),i!=19);
            gtk_grid_attach(GTK_GRID(grid),checks[i],i%2,i/2,1,1);
        }
        label(body,"貼上沿用複製時的選項，保留取景及局部編輯。","muted");
        auto* actions=box(body,6);
        button(actions,nullptr,"複製設定","複製設定  Ctrl+C",copy,data);
        paste=button(actions,nullptr,"貼上設定","貼上設定  Ctrl+V",paste_cb,data,"primary");
        return b;
    }
};
