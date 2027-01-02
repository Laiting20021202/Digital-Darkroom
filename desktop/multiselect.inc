// Multi-selection is indexed by the stable filmstrip, independent of sort order.
std::set<size_t> chosen;
size_t anchor=size_t(-1);
GtkWidget *select_toggle{},*selection_bar{},*selection_count{},*selection_paste_button{};
fs::path copied_recipe, previous_path;
std::optional<dd::Edits> previous_settings;
std::future<SelectionResult> selection_job;
std::vector<fs::path> export_selection;

std::vector<fs::path> targets() const {
    std::vector<fs::path> files;
    for(auto i:film.visible) if(chosen.contains(i)) files.push_back(film.paths[i]);
    return files;
}
bool selecting() const {return gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(select_toggle));}
void refresh_selection() {
    gtk_widget_set_visible(selection_bar,selecting());
    text(selection_count,"已選取 "+std::to_string(chosen.size())+" 張");
    gtk_widget_set_sensitive(selection_paste_button,!chosen.empty() && copied.has_value());
    for(auto* cell=gtk_widget_get_first_child(flow);cell;cell=gtk_widget_get_next_sibling(cell)) {
        auto* tile=gtk_flow_box_child_get_child(GTK_FLOW_BOX_CHILD(cell));
        auto i=GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(tile),"index"));
        if(selecting()?chosen.contains(i):i==current) gtk_widget_add_css_class(tile,"selected");
        else gtk_widget_remove_css_class(tile,"selected");
    }
}
void toggle_pick(size_t index,bool range) {
    if(busy) return;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(select_toggle),TRUE);
    auto a=std::find(film.visible.begin(),film.visible.end(),anchor);
    auto b=std::find(film.visible.begin(),film.visible.end(),index);
    if(b==film.visible.end()) return;
    if(range && a!=film.visible.end()) chosen.insert(std::min(a,b),std::max(a,b)+1);
    else if(!chosen.erase(index)) chosen.insert(index);
    anchor=index; refresh_selection();
}
void select_visible(bool on) {
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(select_toggle),TRUE);
    chosen.clear(); anchor=size_t(-1);
    if(on) chosen.insert(film.visible.begin(),film.visible.end());
    refresh_selection();
}
void pick_controls(GtkWidget* head) {
    select_toggle=button(head,nullptr,"選取","長按縮圖或按住 Ctrl 點選",G_CALLBACK(+[](GtkButton*,Editor* e){
        e->chosen.clear(); e->anchor=size_t(-1);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->range_mode),FALSE);
        e->refresh_selection();
    }),this,"compact",true);
    selection_bar=box(grid,5);
    gtk_widget_set_visible(selection_bar,FALSE);
    selection_count=label(selection_bar,"","caption",true);
    range_mode=add(selection_bar,gtk_toggle_button_new_with_label("連選"),"compact");
    gtk_widget_set_tooltip_text(range_mode,"點選起點，再點終點選取整段相片");
    button(selection_bar,nullptr,"全選","選取全部篩選結果",G_CALLBACK(+[](GtkButton*,Editor* e){e->select_visible(true);}),this,"compact");
    button(selection_bar,nullptr,"清除","取消選取",G_CALLBACK(+[](GtkButton*,Editor* e){e->select_visible(false);}),this,"compact");
    button(selection_bar,nullptr,"加入相簿","加入目前的相簿",G_CALLBACK(+[](GtkButton*,Editor* e){
        if(e->library.add_files(e->targets())) text(e->selection_count,"已加入相簿");
    }),this,"compact");
    selection_paste_button=button(selection_bar,nullptr,"貼上設定","只貼到所選相片　Ctrl+V",G_CALLBACK(+[](GtkButton*,Editor* e){
        e->confirm_paste();
    }),this,"compact");
    button(selection_bar,nullptr,"匯出為","僅匯出所選相片",G_CALLBACK(+[](GtkButton*,Editor* e){
        if(e->chosen.empty()) return;
        e->open_delivery();
    }),this,"compact");
}
void install_pick(GtkWidget* tile) {
    auto* click=gtk_gesture_click_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click),GTK_PHASE_CAPTURE);
    g_signal_connect(click,"pressed",G_CALLBACK(+[](GtkGestureClick* g,int,double,double,gpointer){
        auto* c=GTK_EVENT_CONTROLLER(g);
        auto* b=gtk_event_controller_get_widget(c);
        auto mods=gtk_event_controller_get_current_event_state(c);
        g_object_set_data(G_OBJECT(b),"press-flags",GUINT_TO_POINTER(mods));
        g_object_set_data(G_OBJECT(b),"long-picked",nullptr);
    }),nullptr);
    gtk_widget_add_controller(tile,GTK_EVENT_CONTROLLER(click));
    auto* press=gtk_gesture_long_press_new();
    gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(press),GTK_PHASE_CAPTURE);
    g_signal_connect(press,"pressed",G_CALLBACK(+[](GtkGestureLongPress* g,double,double,Editor* e){
        gtk_gesture_set_state(GTK_GESTURE(g),GTK_EVENT_SEQUENCE_CLAIMED);
        auto* b=gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
        g_object_set_data(G_OBJECT(b),"long-picked",GINT_TO_POINTER(1));
        e->toggle_pick(GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(b),"index")),false);
    }),this);
    gtk_widget_add_controller(tile,GTK_EVENT_CONTROLLER(press));
}
void confirm_paste() {
    if(busy || chosen.empty() || !copied || !photo.lock) return;
    auto* body=inspector_body("貼上設定");
    auto* msg=label(body,("將設定貼到 "+std::to_string(chosen.size())+" 張相片。每張變更前都會建立自動版本。相同內容共用編輯，來源和重複項目會略過。").c_str(),"caption");
    gtk_label_set_wrap(GTK_LABEL(msg),true); gtk_label_set_max_width_chars(GTK_LABEL(msg),32);
    for(size_t i=0;i<transfer.copied.size();++i) if(transfer.copied[i]) label(body,Transfer::names[i],"muted");
    gtk_dialog_add_button(GTK_DIALOG(inspector),"貼上設定",GTK_RESPONSE_ACCEPT);
    g_signal_connect(inspector,"response",G_CALLBACK(+[](GtkDialog* w,int response,Editor* e){
        gtk_window_destroy(GTK_WINDOW(w));
        if(response==GTK_RESPONSE_ACCEPT) e->start_paste();
    }),this);
    gtk_window_present(GTK_WINDOW(inspector));
}
void start_paste() {
    if(busy || !copied || chosen.empty() || !persist()) return;
    auto files=targets();
    if(files.empty()) return;
    busy=true; stop_preview(); queue.cancel=false;
    Transfer fields; fields.copied=transfer.copied;
    selection_job=std::async(std::launch::async,[this,fields,files=std::move(files),src=*copied] {
        return selection_paste(files,photo,src,[&](dd::Edits dst){return fields.apply(src,std::move(dst));},queue.cancel,copied_recipe);
    });
    text(selection_count,"正在貼上設定…"); sync_buttons();
    g_timeout_add(50,[](gpointer data)->gboolean {
        auto& e=*static_cast<Editor*>(data);
        if(e.selection_job.wait_for(0s)!=std::future_status::ready) return G_SOURCE_CONTINUE;
        e.busy=false;
        try {
            auto result=e.selection_job.get();
            if(std::find(result.changed.begin(),result.changed.end(),e.photo.source)!=result.changed.end()) {
                e.edit(e.transfer.apply(*e.copied,e.photo.edits)); e.persist();
            }
            e.film.invalidate(result.changed,e.photo.source);
            e.fill_grid();
            e.selection_report(result);
        } catch(const std::exception& err) {text(e.selection_count,err.what());}
        e.sync_buttons(); e.redraw(); return G_SOURCE_REMOVE;
    },this);
}
void selection_report(const SelectionResult& r) {
    auto* body=inspector_body("貼上結果");
    auto summary="完成 "+std::to_string(r.done)+"　略過 "+std::to_string(r.skipped)+"　失敗 "+std::to_string(r.failed)+(r.cancelled?"　已停止":"");
    label(body,summary.c_str(),"heading");
    std::string list;
    for(auto& [p,reason]:r.details) {
        g_autofree char* name=g_filename_display_basename(p.c_str());
        list+=std::string(name)+"　"+reason+"\n";
    }
    auto* detail=label(body,list.c_str(),"caption");
    gtk_label_set_wrap(GTK_LABEL(detail),true); gtk_label_set_max_width_chars(GTK_LABEL(detail),42);
    gtk_label_set_selectable(GTK_LABEL(detail),true);
    g_signal_connect(inspector,"response",G_CALLBACK(+[](GtkDialog* w,int,gpointer){gtk_window_destroy(GTK_WINDOW(w));}),nullptr);
    gtk_window_present(GTK_WINDOW(inspector));
}
void apply_previous(bool all) {
    if(!previous_settings || !photo.lock || busy || view.cropping) {notify("沒有可用的先前相片");return;}
    auto& src=*previous_settings;
    if(src.process!=photo.edits.process || src.v3!=photo.edits.v3 || src.modern!=photo.edits.modern) {
        notify("先前相片的顯影版本不同"); return;
    }
    auto* body=inspector_body("套用先前調整");
    g_autofree char* name=g_filename_display_basename(previous_path.c_str());
    auto* title=label(body,name,"heading"); gtk_label_set_ellipsize(GTK_LABEL(title),PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(title),30);
    label(body,all?"全部編輯，包含裁切、遮色片與光學":"光色與效果，保留取景、遮色片與光學","caption");
    auto* picture=add(body,gtk_picture_new());
    gtk_widget_set_size_request(picture,240,168);
    Presets::render_thumbnail(picture,photo.small,all?src:apply_look(src,photo.edits),260);
    gtk_dialog_add_button(GTK_DIALOG(inspector),"套用",all?2:1);
    g_signal_connect(inspector,"response",G_CALLBACK(+[](GtkDialog* w,int response,Editor* e){
        gtk_window_destroy(GTK_WINDOW(w));
        if(response!=1 && response!=2) return;
        auto& src=*e->previous_settings;
        e->edit(response==2?src:apply_look(src,e->photo.edits));
    }),this);
    gtk_window_present(GTK_WINDOW(inspector));
}
