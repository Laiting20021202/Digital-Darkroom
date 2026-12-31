#pragma once
#include "session.hpp"
#include "color_widgets.hpp"

struct Presets {
    GtkWidget *list{}, *entry{}, *apply{}, *remove{}, *confirm{}, *target{}, *style{}, *output{}, *run{};
    std::vector<std::string> names;
    dd::Edits expected;
    static void note(GtkWidget* group,const char* msg) {
        auto* w=GTK_LABEL(label(group,msg,"muted"));
        gtk_label_set_wrap(w,TRUE);
        gtk_label_set_wrap_mode(w,PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(w,24);
    }
    std::function<void(std::string,bool)> message;
    std::function<void(const dd::Edits&)> use;
    std::function<const dd::Edits&()> current;
    std::function<void(dd::Format,bool)> batch;

    template<class F>
    void attempt(F fn) {
        try { fn(); }
        catch(const std::exception& ex) { message(ex.what(),true); }
    }

    void reload(const std::string& choice={}) {
        attempt([&]{
            names=preset_names();
            auto* model=gtk_string_list_new(nullptr);
            for(auto& name:names) gtk_string_list_append(model,name.c_str());
            if(names.empty()) gtk_string_list_append(model,"尚無使用者預設集");
            gtk_drop_down_set_model(GTK_DROP_DOWN(list),G_LIST_MODEL(model));
            g_object_unref(model);
            auto it=std::find(names.begin(),names.end(),choice);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(list),it==names.end()?0:guint(it-names.begin()));
            for(auto* w:{list,apply,remove}) gtk_widget_set_sensitive(w,!names.empty());
            gtk_widget_set_visible(confirm,FALSE);
        });
    }

    std::string selected() const { return names.at(gtk_drop_down_get_selected(GTK_DROP_DOWN(list))); }

    void count(size_t n) {
        if(!target) return;
        text(target,"目前篩選結果　"+std::to_string(n)+" 張");
        gtk_widget_set_sensitive(run,n!=0);
    }

    GtkWidget* build() {
        auto* page=box(nullptr,0,true);
        auto* top=box(page,8,true);
        gtk_widget_add_css_class(top,"group");
        label(top,"使用者預設集","heading");
        auto* name_row=box(top,4);
        entry=add(name_row,gtk_entry_new(),nullptr,true);
        gtk_editable_set_width_chars(GTK_EDITABLE(entry),9);
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry),"輸入預設名稱");
        button(name_row,nullptr,"儲存","將目前的調色存成新預設集",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{
                std::string name=gtk_editable_get_text(GTK_EDITABLE(p->entry));
                save_preset(name,p->current());
                gtk_editable_set_text(GTK_EDITABLE(p->entry),"");
                p->reload(name);
                p->message("已儲存預設集",false);
            });
        }),this,"compact");
        list=add(top,gtk_drop_down_new(nullptr,nullptr),"color-control");
        auto* factory=gtk_signal_list_item_factory_new();
        g_signal_connect(factory,"setup",G_CALLBACK(+[](GtkListItemFactory*,GtkListItem* item,gpointer){
            auto* name=GTK_LABEL(gtk_label_new(nullptr));
            gtk_label_set_max_width_chars(name,13);
            gtk_label_set_ellipsize(name,PANGO_ELLIPSIZE_END);
            gtk_label_set_xalign(name,0);
            gtk_list_item_set_child(item,GTK_WIDGET(name));
        }),nullptr);
        g_signal_connect(factory,"bind",G_CALLBACK(+[](GtkListItemFactory*,GtkListItem* item,gpointer){
            auto* name=gtk_list_item_get_child(item);
            auto* value=gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(item)));
            gtk_label_set_text(GTK_LABEL(name),value);
            gtk_widget_set_tooltip_text(name,value);
        }),nullptr);
        gtk_drop_down_set_factory(GTK_DROP_DOWN(list),factory);
        g_object_unref(factory);
        g_signal_connect(list,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,Presets* p){
            gtk_widget_set_visible(p->confirm,FALSE);
        }),this);
        auto* actions=box(top,6);
        apply=button(actions,nullptr,"套用預設集","套用後可復原",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{ p->use(load_preset(p->selected())); });
        }),this,"primary");
        remove=button(actions,nullptr,"刪除","移除所選預設集",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{
                p->expected=load_preset(p->selected());
                gtk_widget_set_visible(p->confirm,!gtk_widget_get_visible(p->confirm));
            });
        }),this,"flat");
        confirm=button(top,nullptr,"確定刪除這個預設集","保留所有照片",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{gtk_widget_set_visible(p->confirm,FALSE); delete_preset(p->selected(),p->expected);p->reload();});
        }),this);
        note(top,"包含全域光色、分級、細節與效果。保留各張相片的取景、遮色片、移除與鏡頭校正。");
        auto* queue=box(page,8,true);
        gtk_widget_add_css_class(queue,"group");
        label(queue,"批次匯出","heading");
        target=label(queue,"","caption");
        const char* modes[]={"保留每張的編輯","統一套用目前照片的調色",nullptr};
        style=add(queue,gtk_drop_down_new_from_strings(modes),"color-control");
        const char* formats[]={"JPEG","TIFF · 16 位元","HDR TIFF · 32 位元",nullptr};
        output=add(queue,gtk_drop_down_new_from_strings(formats),"color-control");
        auto* alert=label(queue,"32 位元 TIFF 強制使用 HDR 顯影。\n請先在「光線」檢查 SDR 預覽。","accent");
        gtk_widget_set_visible(alert,FALSE);
        g_signal_connect(output,"notify::selected",G_CALLBACK(+[](GtkDropDown* list,GParamSpec*,GtkWidget* w){
            gtk_widget_set_visible(w,gtk_drop_down_get_selected(list)==guint(dd::Format::tiff32));
        }),alert);
        run=button(queue,nullptr,"選擇資料夾並匯出","依照膠卷的篩選結果逐張匯出",
            G_CALLBACK(+[](GtkButton*,Presets* p){
                p->batch(dd::Format(gtk_drop_down_get_selected(GTK_DROP_DOWN(p->output))),
                         gtk_drop_down_get_selected(GTK_DROP_DOWN(p->style))==1);
            }),this,"primary");
        note(queue,"色域、長邊與壓縮沿用「匯出為」設定。只建立新檔。");
        reload();
        return page;
    }
};
