// Included in Editor. These dialogs edit local records, never source files.
std::optional<dd::Edits> opening_edits;
void begin_session() {
    opening_edits=photo.edits;
    library.identify(photo.source,photo.recipe.stem().string());
    if(tab==7) presets.enter_looks();
}
void finish_session() {
    if(!opening_edits || !photo.lock || *opening_edits==photo.edits) return;
    try { save_version(photo,"",true); opening_edits=photo.edits; }
    catch(const std::exception& ex) { notify(ex.what(),true); }
}
void organize_controls(GtkWidget* albums) {
    presets.source=[this]() -> const dd::Image& {return photo.small;};
    library.information=[this,albums]{gtk_popover_popdown(GTK_POPOVER(albums)); metadata_dialog();};
    library.versions=[this,albums]{gtk_popover_popdown(GTK_POPOVER(albums)); versions_dialog();};
    library.organize=[this,albums]{gtk_popover_popdown(GTK_POPOVER(albums)); organize_dialog();};
}

GtkWidget *inspector{}, *inspector_status{};
GtkWidget* inspector_body(const char* title) {
    inspector=gtk_dialog_new();
    gtk_window_set_transient_for(GTK_WINDOW(inspector),GTK_WINDOW(window));
    gtk_window_set_modal(GTK_WINDOW(inspector),TRUE);
    gtk_window_set_destroy_with_parent(GTK_WINDOW(inspector),TRUE);
    gtk_window_set_title(GTK_WINDOW(inspector),title);
    gtk_window_set_default_size(GTK_WINDOW(inspector),385,-1);
    gtk_dialog_add_button(GTK_DIALOG(inspector),"關閉",GTK_RESPONSE_CLOSE);
    auto* wrap=gtk_dialog_get_content_area(GTK_DIALOG(inspector));
    auto* scroll=add(wrap,gtk_scrolled_window_new());
    gtk_widget_set_vexpand(scroll,TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll),TRUE);
    gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll),415);
    auto* body=box(nullptr,9,true);
    gtk_widget_add_css_class(body,"group");
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),body);
    inspector_status=label(wrap,"","accent");
    gtk_label_set_max_width_chars(GTK_LABEL(inspector_status),36);
    gtk_label_set_wrap(GTK_LABEL(inspector_status),TRUE);
    return body;
}
static GtkWidget* inspector_field(GtkWidget* body,const char* name,const std::string& value) {
    auto* row=box(body,8);
    auto* caption=label(row,name,"caption");
    gtk_label_set_width_chars(GTK_LABEL(caption),8);
    auto* field=add(row,gtk_entry_new(),nullptr,true);
    gtk_editable_set_text(GTK_EDITABLE(field),value.c_str());
    gtk_accessible_update_property(GTK_ACCESSIBLE(field),GTK_ACCESSIBLE_PROPERTY_LABEL,name,-1);
    return field;
}
static GtkWidget* inspector_choices(GtkWidget* body,const std::vector<std::string>& names) {
    auto* model=gtk_string_list_new(nullptr);
    for(auto& name:names) gtk_string_list_append(model,name.c_str());
    auto* drop=add(body,gtk_drop_down_new(G_LIST_MODEL(model),nullptr),"color-control");
    auto* factory=gtk_signal_list_item_factory_new();
    g_signal_connect(factory,"setup",G_CALLBACK(+[](GtkListItemFactory*,GtkListItem* item,gpointer){
        auto* w=gtk_label_new(nullptr);
        gtk_label_set_xalign(GTK_LABEL(w),0);
        gtk_label_set_max_width_chars(GTK_LABEL(w),27);
        gtk_label_set_ellipsize(GTK_LABEL(w),PANGO_ELLIPSIZE_MIDDLE);
        gtk_list_item_set_child(item,w);
    }),nullptr);
    g_signal_connect(factory,"bind",G_CALLBACK(+[](GtkListItemFactory*,GtkListItem* item,gpointer){
        auto* w=gtk_list_item_get_child(item);
        auto* value=gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(item)));
        gtk_label_set_text(GTK_LABEL(w),value);
        gtk_widget_set_tooltip_text(w,value);
    }),nullptr);
    gtk_drop_down_set_factory(GTK_DROP_DOWN(drop),factory);
    g_object_unref(factory);
    return drop;
}

std::array<GtkWidget*,6> info_fields{};
void metadata_dialog() {
    if(busy || !photo.lock) {notify("請先開啟相片");return;}
    auto* body=inspector_body("資訊與評等");
    auto m=library.metadata(photo.source);
    for(auto& value:{m.date,m.camera,m.lens,m.exposure}) if(!value.empty()) {
        auto* w=label(body,value.c_str(),"muted");
        gtk_label_set_wrap(GTK_LABEL(w),TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(w),32);
    }
    const char* names[]={"標題","說明","版權","關鍵字","緯度","經度"};
    for(size_t i=0;i<info_fields.size();++i) info_fields[i]=inspector_field(body,names[i],m.*m.fields[i]);
    label(body,"位置僅儲存在本機。清空兩格即可移除。","muted");
    gtk_dialog_add_button(GTK_DIALOG(inspector),"儲存",GTK_RESPONSE_ACCEPT);
    g_signal_connect(inspector,"response",G_CALLBACK(+[](GtkDialog* d,int response,Editor* e){
        if(response==GTK_RESPONSE_ACCEPT) {
            auto m=e->library.metadata(e->photo.source);
            for(size_t i=0;i<e->info_fields.size();++i)
                m.*m.fields[i]=gtk_editable_get_text(GTK_EDITABLE(e->info_fields[i]));
            if(!e->library.describe(e->photo.source,m)) {
                text(e->inspector_status,"無法儲存。請確認文字長度、經緯度與圖庫狀態。");return;
            }
        }
        gtk_window_destroy(GTK_WINDOW(d));
    }),this);
    gtk_window_present(GTK_WINDOW(inspector));
}

std::vector<EditVersion> saved_versions;
GtkWidget *version_choices{}, *version_name{}, *version_preview{}, *version_delete{}, *version_rename{};
bool confirming_delete=false;
unsigned version_index() const {return gtk_drop_down_get_selected(GTK_DROP_DOWN(version_choices));}
dd::Edits selected_version() const {
    auto index=version_index();
    return index==0?photo.edits:index==1?photo.baseline:load_version(photo,saved_versions.at(index-2));
}
void preview_version() {
    confirming_delete=false;
    gtk_button_set_label(GTK_BUTTON(version_delete),"刪除");
    gtk_widget_set_sensitive(version_delete,version_index()>=2);
    gtk_widget_set_sensitive(version_rename,version_index()>=2);
    try {
        text(inspector_status,"");
        Presets::render_thumbnail(version_preview,photo.small,selected_version(),320);
    } catch(const std::exception& ex) {
        gtk_picture_set_paintable(GTK_PICTURE(version_preview),nullptr);
        text(inspector_status,ex.what());
    }
}
void change_version(int response) {
    try {
        std::string name=gtk_editable_get_text(GTK_EDITABLE(version_name));
        if(response==GTK_RESPONSE_ACCEPT) {
            auto next=selected_version();
            if(next!=photo.edits) {
                save_version(photo,"",true);
                edit(next,-1400);
                if(next!=photo.edits) throw std::runtime_error("此版本無法套用，已保留現行編輯");
            }
        } else if(response==1) {
            if(name.find_first_not_of(' ')==std::string::npos)
                name=Library::numbered_name("版本",saved_versions,&EditVersion::name);
            save_version(photo,name);
        } else if(response==2) rename_version(photo,saved_versions.at(version_index()-2),name);
        else if(response==3) {
            if(!confirming_delete) {
                confirming_delete=true;
                gtk_button_set_label(GTK_BUTTON(version_delete),"確認刪除");
                return;
            }
            delete_version(photo,saved_versions.at(version_index()-2));
        }
        gtk_window_destroy(GTK_WINDOW(inspector));
        if(response>=1 && response<=3) versions_dialog(response==3?"":name);
    } catch(const std::exception& ex) {text(inspector_status,ex.what());}
}
void versions_dialog(const std::string& choice={}) {
    if(busy || !photo.lock || view.cropping) {notify("請先開啟相片並完成裁切");return;}
    try {saved_versions=edit_versions(photo);}
    catch(const std::exception& ex) {notify(ex.what(),true);return;}
    auto* body=inspector_body("版本");
    std::vector<std::string> names{"現行","原始"};
    for(auto& v:saved_versions) names.push_back((v.automatic?"自動　":"已命名　")+v.name);
    version_choices=inspector_choices(body,names);
    for(size_t i=0;i<saved_versions.size();++i)
        if(!saved_versions[i].automatic && saved_versions[i].name==choice)
            gtk_drop_down_set_selected(GTK_DROP_DOWN(version_choices),i+2);
    version_preview=add(body,gtk_picture_new());
    gtk_widget_set_size_request(version_preview,230,158);
    version_name=inspector_field(body,"版本名稱","");
    gtk_entry_set_placeholder_text(GTK_ENTRY(version_name),"建立時留空自動編號");
    auto* row=box(body,6);
    auto action=[&](const char* name,int response) {
        auto* w=add(row,gtk_button_new_with_label(name),"compact");
        g_object_set_data(G_OBJECT(w),"response",GINT_TO_POINTER(response));
        g_signal_connect(w,"clicked",G_CALLBACK(+[](GtkButton* w,Editor* e){
            e->change_version(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(w),"response")));
        }),this);
        return w;
    };
    action("建立版本",1);
    version_rename=action("重新命名",2);
    version_delete=action("刪除",3);
    gtk_dialog_add_button(GTK_DIALOG(inspector),"套用",GTK_RESPONSE_ACCEPT);
    g_signal_connect(version_choices,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,Editor* e){
        e->preview_version();
    }),this);
    g_signal_connect(inspector,"response",G_CALLBACK(+[](GtkDialog*,int r,Editor* e){e->change_version(r);}),this);
    preview_version();
    gtk_window_present(GTK_WINDOW(inspector));
}

GtkWidget *folder_name{}, *destination_album{}, *missing_choice{}, *new_path{};
std::vector<std::string> other_albums;
Library::Paths missing_files;
fs::path picked_replacement;
void choose_replacement() {
    auto* chooser=gtk_file_chooser_native_new("選擇相片的新位置",GTK_WINDOW(inspector),
        GTK_FILE_CHOOSER_ACTION_OPEN,"選擇","取消");
    gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser),TRUE);
    // Tie the native dialog to this inspector, including parent-window closure.
    g_object_set_data_full(G_OBJECT(inspector),"replacement-dialog",chooser,+[](gpointer d){
        gtk_native_dialog_destroy(GTK_NATIVE_DIALOG(d));
        g_object_unref(d);
    });
    g_signal_connect(chooser,"response",G_CALLBACK(+[](GtkNativeDialog* d,int response,Editor* e){
        if(response!=GTK_RESPONSE_ACCEPT) return;
        g_autoptr(GFile) file=gtk_file_chooser_get_file(GTK_FILE_CHOOSER(d));
        g_autofree char* path=file?g_file_get_path(file):nullptr;
        if(!path || !g_file_test(path,G_FILE_TEST_IS_REGULAR)) {
            text(e->inspector_status,"請選擇可讀取的本機相片檔案"); return;
        }
        // A display name can lose non-UTF-8 filename bytes. Keep the actual
        // path until the entry is edited or a different missing photo selected.
        g_autofree char* shown=g_filename_display_name(path);
        gtk_editable_set_text(GTK_EDITABLE(e->new_path),shown);
        e->picked_replacement=path;
        gtk_editable_set_position(GTK_EDITABLE(e->new_path),-1);
        text(e->inspector_status,"請核對新位置後按「確認重新連結」");
    }),this);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
}
void organize_dialog() {
    if(busy || !library.reload()) return;
    auto* body=inspector_body("整理相簿與圖庫");
    auto name=library.selected_album();
    other_albums=library.albums();
    std::erase(other_albums,name);
    if(!name.empty()) {
        label(body,name.c_str(),"heading");
        folder_name=inspector_field(body,"檔案夾",library.folder());
        auto* cover=box(body,8);
        auto path=library.cover();
        for(size_t i=0;i<film.paths.size();++i) if(film.paths[i]==path) {
            auto* picture=add(cover,film.grid_image(i));
            gtk_widget_set_size_request(picture,76,52);
            break;
        }
        g_autofree char* file=g_filename_display_basename(path.c_str());
        auto* caption=label(cover,path.empty()?"尚無封面":file,"caption",true);
        gtk_label_set_ellipsize(GTK_LABEL(caption),PANGO_ELLIPSIZE_MIDDLE);
        auto* row=box(body,6);
        button(row,nullptr,"儲存檔案夾","清空即可移出檔案夾",G_CALLBACK(+[](GtkButton*,Editor* e){
            bool ok=e->library.set_folder(gtk_editable_get_text(GTK_EDITABLE(e->folder_name)));
            text(e->inspector_status,ok?"已儲存檔案夾":"無法儲存檔案夾");
        }),this,"compact");
        if(photo.lock) button(row,nullptr,"設為封面","使用目前相片作為相簿封面",G_CALLBACK(+[](GtkButton*,Editor* e){
            if(!e->library.set_cover(e->photo.source)) {text(e->inspector_status,"請先將相片加入此相簿");return;}
            gtk_window_destroy(GTK_WINDOW(e->inspector));e->organize_dialog();
        }),this,"compact");
        if(photo.lock && !other_albums.empty()) {
            destination_album=inspector_choices(body,other_albums);
            button(body,nullptr,"將目前相片移至所選相簿","只移動圖庫記錄",G_CALLBACK(+[](GtkButton*,Editor* e){
                auto i=gtk_drop_down_get_selected(GTK_DROP_DOWN(e->destination_album));
                bool ok=e->library.move_to(e->other_albums.at(i),{e->photo.source});
                if(ok) gtk_window_destroy(GTK_WINDOW(e->inspector));
                else text(e->inspector_status,"未移動。請檢查相簿是否包含此相片。");
            }),this,"compact");
        }
    } else label(body,"先在「相簿」建立本機相簿。","muted");
    missing_files=library.assets(true);
    if(missing_files.empty()) label(body,"所有相片均可在本機找到。","muted");
    else {
        label(body,"重新連結遺失的相片","heading");
        std::vector<std::string> labels;
        for(auto& path:missing_files) {
            g_autofree char* shown=g_filename_display_name(path.c_str());
            labels.emplace_back(shown);
        }
        missing_choice=inspector_choices(body,labels);
        new_path=inspector_field(body,"新位置","");
        picked_replacement.clear();
        gtk_entry_set_placeholder_text(GTK_ENTRY(new_path),"選擇檔案或輸入完整路徑");
        g_signal_connect(new_path,"changed",G_CALLBACK(+[](GtkEditable*,Editor* e){
            e->picked_replacement.clear();
            text(e->inspector_status,"");
        }),this);
        g_signal_connect(missing_choice,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,Editor* e){
            gtk_editable_set_text(GTK_EDITABLE(e->new_path),"");
        }),this);
        button(body,"document-open-symbolic","選擇檔案…","選擇相片的新位置",
            G_CALLBACK(+[](GtkButton*,Editor* e){e->choose_replacement();}),this,"compact");
        auto* hint=label(body,"請核對檔名。未開啟過的相片缺少內容指紋，需自行確認。","muted");
        gtk_label_set_wrap(GTK_LABEL(hint),TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(hint),32);
        button(body,nullptr,"確認重新連結","不移動原圖",G_CALLBACK(+[](GtkButton*,Editor* e){
            try {
                auto path=e->picked_replacement;
                if(path.empty()) path=gtk_editable_get_text(GTK_EDITABLE(e->new_path));
                auto i=gtk_drop_down_get_selected(GTK_DROP_DOWN(e->missing_choice));
                if(!path.is_absolute()) throw std::runtime_error("請選擇本機相片或輸入完整路徑");
                const auto& missing=e->missing_files.at(i);
                auto id=file_identity(path);
                // Previously unopened assets have no identity to verify. Reject
                // unreadable replacements before moving catalog references.
                if(e->library.metadata(missing).identity.empty()) dd::load_image(path);
                if(!e->library.relink(missing,path,id))
                    throw std::runtime_error("無法重新連結。請核對檔案內容及圖庫是否已有記錄。");
                gtk_window_destroy(GTK_WINDOW(e->inspector));
                e->import({path});
            } catch(const std::exception& ex) {text(e->inspector_status,ex.what());}
        }),this,"compact");
    }
    g_signal_connect(inspector,"response",G_CALLBACK(+[](GtkDialog* d,int,Editor*){gtk_window_destroy(GTK_WINDOW(d));}),this);
    gtk_window_present(GTK_WINDOW(inspector));
}
