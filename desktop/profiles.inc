static constexpr int current_process=11;
GtkWidget *profile_choice{}, *profile_page{}, *camera_status{}, *recover{}, *save_default{}, *profile_fav{};
ColorSlider look_amount;

static bool reprepare(const dd::Edits& a,const dd::Edits& b) {
    return a.v3!=b.v3 || a.process!=b.process || a.recover!=b.recover;
}
bool transition(const dd::Edits& to) {
    if(!reprepare(photo.edits,to)) return true;
    stop_preview();
    try { prepare_preview(photo,to); }
    catch(const std::exception& x) { notify(x.what(),true); redraw(); return false; }
    return true;
}
void profiles(GtkWidget* parent) {
    auto* page=profile_page=box(nullptr,8,true);
    gtk_widget_add_css_class(page,"group");
    gtk_stack_add_named(GTK_STACK(pages),page,"profiles");
    auto* title=box(page,5);
    label(title,"描述檔","heading",true);
    profile_fav=button(title,nullptr,"★ 最愛","選取或移除最愛描述檔",G_CALLBACK(+[](GtkButton*,Editor* e) {
        if(!e->updating) e->set_favorite();
    }),this,"compact",true);
    const char* labels[]={"中性","彩色","單色",nullptr};
    profile_choice=add(page,gtk_drop_down_new_from_strings(labels),"color-control");
    g_signal_connect(profile_choice,"notify::selected",G_CALLBACK(+[](GtkDropDown* list,GParamSpec*,Editor* e) {
        if(e->updating) return;
        auto edits=e->photo.edits; edits.look=dd::Look(gtk_drop_down_get_selected(list));
        e->edit(edits);
    }),this);
    look_amount.build(page,"總量",0,200,1,nullptr,[this](float v){
        auto edits=photo.edits; edits.look_amount=v; edit(edits,901);
    });
    recover=add(page,gtk_check_button_new_with_label("重建 RAW 亮部"));
    g_signal_connect(recover,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Editor* e){
        if(e->updating) return;
        auto edits=e->photo.edits; edits.recover=gtk_check_button_get_active(b); e->edit(edits);
    }),this);
    camera_status=label(page,"","muted");
    gtk_label_set_wrap(GTK_LABEL(camera_status),TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(camera_status),PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(camera_status),24);
    save_default=button(page,nullptr,"設為此相機的 RAW 預設設定","只對未儲存配方的新相片套用此描述檔",
        G_CALLBACK(+[](GtkButton*,Editor* e) {
            if(save_camera_default(e->photo)) e->notify("已儲存此機型的描述檔與總量");
            else e->notify("無法儲存此機型的預設設定",true);
        }),this);
    Presets::note(page,"本機顯影外觀。亮部重建只估算仍留有可用訊號的區域。色溫以相對值顯示。");
    button(page,nullptr,"完成","返回光線",G_CALLBACK(+[](GtkButton*,Editor* e){e->go(0);}),this,"compact");
    button(parent,nullptr,"描述檔","選擇顯影描述檔  Shift+B",G_CALLBACK(+[](GtkButton*,Editor* e){e->go(12);}),this,"compact");
}
fs::path favorite_path() const {
    return fs::path(g_get_user_data_dir())/"digital-darkroom"/("favorite-"+std::to_string(int(photo.edits.look)));
}
void set_favorite() {
    auto path=favorite_path();
    std::error_code ec;
    if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(profile_fav))) {
        if(!g_file_set_contents(path.c_str(),"1",1,nullptr)) notify("無法儲存最愛",true);
    } else if(!fs::remove(path,ec) && ec) notify("無法移除最愛",true);
}
void refresh_profiles() {
    auto& e=photo.edits;
    auto& cam=photo.original.camera;
    gtk_widget_set_sensitive(profile_page,e.process>=10);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(profile_choice),guint(e.look));
    std::error_code ec;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(profile_fav),fs::exists(favorite_path(),ec));
    gtk_check_button_set_active(GTK_CHECK_BUTTON(recover),e.recover);
    gtk_widget_set_visible(recover,bool(photo.original.raw));
    gtk_widget_set_visible(save_default,photo.original.raw && !cam.model.empty());
    look_amount.set(e.look_amount,100);
    gtk_widget_set_visible(look_amount.row,e.look==dd::Look::color);
    text(camera_status,!photo.original.raw?"已顯影影像 · 相對色溫":cam.model+"  ·  "+
        (cam.wb_applied?"已套用白平衡":cam.valid && cam.as_shot?"拍攝設定 · 相機白平衡":"相對白平衡"));
}
