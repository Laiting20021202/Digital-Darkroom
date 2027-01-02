#pragma once
#include "session.hpp"
#include "color_widgets.hpp"
#include "looks.hpp"
#include "library.hpp"
#include <optional>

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

    GtkWidget *group{}, *groups{}, *favorite{}, *preview{}, *export_button{};
    std::array<GtkWidget*,7> sections{};
    ColorSlider amount;
    std::function<const dd::Image&()> source;
    std::vector<std::string> folders;
    bool syncing=false;

    #include "looks.inc"

    dd::Edits result() const {
        auto name=selected();
        return preset_result(load_preset(name),current(),preset_options(name).sections,float(amount.current));
    }
    void thumbnail() {
        if(syncing || !preview) return;
        gtk_picture_set_paintable(GTK_PICTURE(preview),nullptr);
        gtk_widget_set_visible(preview,FALSE);
        if(names.empty()) return;
        try {
            auto options=preset_options(selected());
            gtk_button_set_label(GTK_BUTTON(favorite),options.favorite?"★":"☆");
            if(!source || !source().width) return;
            auto edits=user_applied?current():result();
            render_thumbnail(preview,source(),edits,180);
            if(user_audition && gtk_check_button_get_active(GTK_CHECK_BUTTON(user_audition)) && audition)
                audition(edits);
        } catch(const std::exception& ex) {
            if(look_index<0) cancel_look();
            message(ex.what(),true);
        }
    }
    static void render_thumbnail(GtkWidget* preview,const dd::Image& source,const dd::Edits& e,int edge) {
        paint_thumbnail(preview,dd::preview(source,edge),e);
    }
    static void paint_thumbnail(GtkWidget* preview,const dd::Image& image,const dd::Edits& e) {
        auto size=dd::output_size(image,e.geometry);
        std::vector<uint16_t> row(size.width*3);
        std::vector<guchar> data(row.size()*size.height);
        for(int y=0;y<size.height;++y) {
            dd::render_row(image,e,y,row.data());
            std::transform(row.begin(),row.end(),data.begin()+y*row.size(),[](uint16_t v){return guchar(v>>8);});
        }
        g_autoptr(GBytes) bytes=g_bytes_new(data.data(),data.size());
        g_autoptr(GdkTexture) texture=gdk_memory_texture_new(size.width,size.height,GDK_MEMORY_R8G8B8,bytes,row.size());
        gtk_picture_set_paintable(GTK_PICTURE(preview),GDK_PAINTABLE(texture));
        gtk_widget_set_visible(preview,TRUE);
    }
    void choose_file(bool saving) {
        auto* d=gtk_file_chooser_native_new(saving?"匯出預設集":"匯入預設集",
            GTK_WINDOW(gtk_widget_get_root(list)),saving?GTK_FILE_CHOOSER_ACTION_SAVE:GTK_FILE_CHOOSER_ACTION_OPEN,
            saving?"匯出":"匯入","取消");
        auto* filter=gtk_file_filter_new();
        gtk_file_filter_add_pattern(filter,"*.ddpreset");
        gtk_file_filter_set_name(filter,"數位暗房預設集 (.ddpreset)");
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d),filter);
        if(saving) gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d),(selected()+".ddpreset").c_str());
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(d),TRUE);
        g_signal_connect(d,"response",G_CALLBACK(+[](GtkNativeDialog* dialog,int response,Presets* p){
            if(response==GTK_RESPONSE_ACCEPT) p->attempt([&]{
                auto* chooser=GTK_FILE_CHOOSER(dialog);
                g_autoptr(GFile) file=gtk_file_chooser_get_file(chooser);
                g_autofree char* path=file?g_file_get_path(file):nullptr;
                if(!path) throw std::runtime_error("請選擇本機檔案");
                if(gtk_file_chooser_get_action(chooser)==GTK_FILE_CHOOSER_ACTION_SAVE) {
                    export_preset(p->selected(),path);
                    p->message("已匯出預設集",false);
                } else {
                    auto name=std::filesystem::path(path).stem().string();
                    import_preset(path,name);
                    p->reload(name);
                    p->message("已匯入預設集",false);
                }
            });
            g_object_unref(dialog);
        }),this);
        gtk_native_dialog_show(GTK_NATIVE_DIALOG(d));
    }
    void reload(const std::string& choice={}) {
        if(syncing) return;
        cancel_look();
        syncing=true;
        attempt([&]{
            auto idx=gtk_drop_down_get_selected(GTK_DROP_DOWN(groups));
            bool stars=choice.empty() && idx==1;
            auto subset=choice.empty() && idx>=2 && idx-2<folders.size()?folders[idx-2]:std::string{};
            auto previous=std::move(folders);
            names.clear(); folders.clear();
            for(auto& name:preset_names()) {
                PresetOptions options;
                try {options=preset_options(name);}
                catch(const std::exception& ex) { message(ex.what(),true); continue; }
                if(!options.group.empty()) folders.push_back(options.group);
                if((!stars || options.favorite) && (subset.empty() || options.group==subset)) names.push_back(name);
            }
            std::sort(folders.begin(),folders.end());
            folders.erase(std::unique(folders.begin(),folders.end()),folders.end());
            g_autoptr(GtkStringList) choices=gtk_string_list_new(nullptr);
            gtk_string_list_append(choices,"所有預設集");
            gtk_string_list_append(choices,"★ 最愛");
            unsigned index=stars?1:0;
            for(size_t i=0;i<folders.size();++i) {
                gtk_string_list_append(choices,folders[i].c_str());
                if(folders[i]==subset) index=i+2;
            }
            if(!index && !subset.empty()) names=preset_names();
            // Changing the model always emits notify::selected, including
            // after the current callback unwinds. Keep it for filter changes.
            if(previous!=folders || !gtk_drop_down_get_model(GTK_DROP_DOWN(groups)))
                gtk_drop_down_set_model(GTK_DROP_DOWN(groups),G_LIST_MODEL(choices));
            gtk_drop_down_set_selected(GTK_DROP_DOWN(groups),index);
            g_autoptr(GtkStringList) model=gtk_string_list_new(nullptr);
            for(auto& name:names) gtk_string_list_append(model,name.c_str());
            if(names.empty()) gtk_string_list_append(model,"尚無使用者預設集");
            gtk_drop_down_set_model(GTK_DROP_DOWN(list),G_LIST_MODEL(model));
            auto it=std::find(names.begin(),names.end(),choice);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(list),it==names.end()?0:guint(it-names.begin()));
            for(auto* w:{list,apply,remove,favorite,export_button,amount.row,user_audition}) gtk_widget_set_sensitive(w,!names.empty());
            gtk_widget_set_visible(confirm,FALSE);
        });
        syncing=false;
        set_user_applied(false);
        thumbnail();
    }
    std::string selected() const { return names.at(gtk_drop_down_get_selected(GTK_DROP_DOWN(list))); }

    void count(size_t n) {
        if(!target) return;
        text(target,"目前篩選結果　"+std::to_string(n)+" 張");
        gtk_widget_set_sensitive(run,n!=0);
    }

    GtkWidget* build() {
        auto* page=box(nullptr,0,true);
        build_looks(page);
        auto* top=personal;
        auto* expander=add(top,gtk_expander_new("建立預設集"));
        auto* create=box(nullptr,4,true);
        gtk_expander_set_child(GTK_EXPANDER(expander),create);
        group=add(create,gtk_entry_new());
        gtk_entry_set_placeholder_text(GTK_ENTRY(group),"群組名稱（選填）");
        auto* fields=add(create,gtk_grid_new());
        const char* titles[]={"光線","顏色","曲線","顏色分級","細節","效果","HDR"};
        for(size_t i=0;i<sections.size();++i) {
            sections[i]=gtk_check_button_new_with_label(titles[i]);
            gtk_check_button_set_active(GTK_CHECK_BUTTON(sections[i]),TRUE);
            gtk_grid_attach(GTK_GRID(fields),sections[i],i%2,i/2,1,1);
        }
        auto* name_row=box(create,4);
        entry=add(name_row,gtk_entry_new(),nullptr,true);
        gtk_editable_set_width_chars(GTK_EDITABLE(entry),9);
        gtk_entry_set_placeholder_text(GTK_ENTRY(entry),"名稱，留空自動編號");
        button(name_row,nullptr,"儲存","將目前的調色存成新預設集",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{
                std::string name=gtk_editable_get_text(GTK_EDITABLE(p->entry));
                if(name.find_first_not_of(' ')==std::string::npos)
                    name=Library::numbered_name("預設集",preset_names());
                PresetOptions options;
                options.group=gtk_editable_get_text(GTK_EDITABLE(p->group));
                options.sections=0;
                for(size_t i=0;i<p->sections.size();++i)
                    if(gtk_check_button_get_active(GTK_CHECK_BUTTON(p->sections[i]))) options.sections|=1<<i;
                save_preset(name,p->current(),options);
                gtk_editable_set_text(GTK_EDITABLE(p->entry),"");
                p->reload(name);
                p->message("已儲存預設集「"+name+"」",false);
            });
        }),this,"compact");
        groups=add(top,gtk_drop_down_new(nullptr,nullptr),"color-control");
        g_signal_connect(groups,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,Presets* p){p->reload();}),this);
        preview=add(top,gtk_picture_new());
        gtk_widget_set_size_request(preview,120,108);
        gtk_picture_set_can_shrink(GTK_PICTURE(preview),TRUE);
        amount.build(top,"總量",0,100,1,nullptr,[this](float v){amount.set(v,100);set_user_applied(false);thumbnail();});
        amount.set(100,100);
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
        gtk_drop_down_set_factory(GTK_DROP_DOWN(groups),factory);
        g_object_unref(factory);
        g_signal_connect(list,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,Presets* p){
            gtk_widget_set_visible(p->confirm,FALSE);
            p->set_user_applied(false);
            p->thumbnail();
        }),this);
        auto* audition_row=box(top,6);
        user_audition=add(audition_row,gtk_check_button_new_with_label("在相片上預覽"),nullptr,true);
        user_cancel=button(audition_row,nullptr,"取消","取消預覽  Esc",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->cancel_look();
        }),this,"compact");
        gtk_widget_set_sensitive(user_cancel,FALSE);
        g_signal_connect(user_audition,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Presets* p){
            bool enabled=gtk_check_button_get_active(b);
            gtk_widget_set_sensitive(p->user_cancel,enabled);
            if(enabled) p->thumbnail();
            else if(p->audition) p->audition(std::nullopt);
        }),this);
        auto* actions=box(top,6);
        apply=button(actions,nullptr,"套用預設集","套用後可復原",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->apply_user();
        }),this,"primary");
        favorite=button(actions,nullptr,"☆","加入或移除最愛",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{
                auto name=p->selected();
                favorite_preset(name,!preset_options(name).favorite);
                p->reload();
            });
        }),this,"compact");
        remove=button(actions,nullptr,"刪除","移除所選預設集",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{
                p->cancel_look();
                p->expected=load_preset(p->selected());
                gtk_widget_set_visible(p->confirm,!gtk_widget_get_visible(p->confirm));
            });
        }),this,"flat");
        confirm=button(top,nullptr,"確定刪除這個預設集","保留所有照片",G_CALLBACK(+[](GtkButton*,Presets* p){
            p->attempt([&]{gtk_widget_set_visible(p->confirm,FALSE); delete_preset(p->selected(),p->expected);p->reload();});
        }),this);
        auto* exchange=box(top,4);
        button(exchange,nullptr,"匯入預設集","開啟 .ddpreset",G_CALLBACK(+[](GtkButton*,Presets* p){p->choose_file(false);}),this,"compact");
        export_button=button(exchange,nullptr,"匯出預設集","另存 .ddpreset",G_CALLBACK(+[](GtkButton*,Presets* p){p->choose_file(true);}),this,"compact");
        note(top,"保留相片的取景、遮色片、移除與鏡頭校正。");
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
                p->cancel_look();
                p->batch(dd::Format(gtk_drop_down_get_selected(GTK_DROP_DOWN(p->output))),
                         gtk_drop_down_get_selected(GTK_DROP_DOWN(p->style))==1);
            }),this,"primary");
        note(queue,"色域、長邊與壓縮沿用「匯出為」設定。只建立新檔。");
        reload();
        return page;
    }
};
