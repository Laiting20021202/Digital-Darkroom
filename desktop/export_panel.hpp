#pragma once
#include "color_widgets.hpp"
#include "display_profile.hpp"

struct ExportPanel {
    DisplayProfile monitor;
    GtkWidget *menu{}, *space{}, *quality{}, *limit{}, *compress{}, *icc_name{};
    std::function<void(dd::Format)> choose;
    std::function<void()> load_display, reset_display;

    dd::ExportOptions settings(dd::Format f) const {
        gtk_spin_button_update(GTK_SPIN_BUTTON(quality));
        gtk_spin_button_update(GTK_SPIN_BUTTON(limit));
        return {f,dd::Space(gtk_drop_down_get_selected(GTK_DROP_DOWN(space))),
            gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(quality)),
            gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(limit)),
            bool(gtk_check_button_get_active(GTK_CHECK_BUTTON(compress)))};
    }

    void profile_label() {
        auto name=monitor.name();
        auto* value=name.empty()?nullptr:g_filename_display_name(name.c_str());
        text(icc_name,value?value:"sRGB · 預設");
        gtk_widget_set_tooltip_text(icc_name,value);
        g_free(value);
    }

    void build(GtkWidget* parent) {
        menu=parent;
        auto* pop=gtk_popover_new();
        auto* content=box(nullptr,6,true);
        gtk_popover_set_child(GTK_POPOVER(pop),content);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu),pop);
        label(content,"輸出設定","heading");
        auto* row=box(content,10);
        label(row,"色彩空間","caption",true);
        const char* colors[]={"sRGB","Display P3","Adobe RGB 相容",nullptr};
        space=add(row,gtk_drop_down_new_from_strings(colors),"color-control");
        auto spin=[&](const char* name,int min,int max,int value){
            auto* line=box(content,10);
            label(line,name,"caption",true);
            auto* w=add(line,gtk_spin_button_new_with_range(min,max,1),"color-control");
            gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(w),TRUE);
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(w),value);
            return w;
        };
        quality=spin("JPEG 品質",1,100,95);
        limit=spin("長邊 px · 0 原尺寸",0,65535,0);
        compress=add(content,gtk_check_button_new_with_label("TIFF 無損壓縮"));
        gtk_check_button_set_active(GTK_CHECK_BUTTON(compress),TRUE);
        for(auto [name,f]:{std::pair{"JPEG",dd::Format::jpeg},{"TIFF · 16 位元",dd::Format::tiff16},
                           {"HDR TIFF · 32 位元浮點",dd::Format::tiff32}}) {
            auto* b=button(content,nullptr,name,name,G_CALLBACK(+[](GtkButton* b,ExportPanel* p){
                gtk_menu_button_popdown(GTK_MENU_BUTTON(p->menu));
                p->choose(dd::Format(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"format"))));
            }),this,f==dd::Format::jpeg?"primary":"flat");
            g_object_set_data(G_OBJECT(b),"format",GINT_TO_POINTER(int(f)));
        }
        label(content,"浮點輸出自動採用 HDR 顯影","muted");
        label(content,"在「細節」開啟 HDR 可預覽","muted");
        add(content,gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        auto* screen=box(content,6);
        label(screen,"螢幕 ICC","heading");
        icc_name=label(screen,"","muted",true);
        gtk_label_set_ellipsize(GTK_LABEL(icc_name),PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(GTK_LABEL(icc_name),16);
        profile_label();
        auto* actions=box(content,6);
        button(actions,nullptr,"選擇描述檔","僅轉換本視窗相片預覽",G_CALLBACK(+[](GtkButton*,ExportPanel* p){
            gtk_menu_button_popdown(GTK_MENU_BUTTON(p->menu));
            p->load_display();
        }),this,"compact");
        button(actions,nullptr,"恢復預設","停止額外螢幕轉色",G_CALLBACK(+[](GtkButton*,ExportPanel* p){
            p->reset_display();
        }),this,"compact");
    }
};
