// Editor operations that leave the saved recipe alone until explicitly applied.
GtkWidget *grid{}, *flow{}, *grid_count{}, *rating_bar{}, *rating_text{}, *info_overlay{}, *subtools{}, *histogram{};
GtkWidget *photo_column{}, *workspace{}, *wb_done{}, *workspace_options{};
std::array<GtkWidget*,13> nav{};
size_t grid_offset=0;
static constexpr size_t page_size=48;
bool reviewing=false, legacy_keys=false, held=false, pressable=false, adjusting_rating=false;
bool temp_clip=false, old_clip=false;
int info_mode=0, drag_axis=0, last_tool=0, rating_start=0, rating_value=0;
double pointer_x=0,pointer_y=0;
guint hold_timer=0;
std::optional<dd::Edits> wb_draft;
GtkEventController* keys{};

void refresh_info() {
    if(!photo.original.width) return;
    auto m=library.mark(photo.source);
    std::string stars=std::to_string(m.stars)+" ★    "+(m.flag>0?"已挑選":m.flag<0?"已拒絕":"未標註");
    text(rating_text,stars);
    text(info_overlay,info_mode==1?gtk_label_get_text(GTK_LABEL(file)):
        info_mode==2?full_info:stars);
    gtk_widget_set_visible(info_overlay,info_mode!=0);
}
void cycle_info() {info_mode=(info_mode+1)%4; refresh_info();}
void rate_mode(bool value) {
    reviewing=value;
    gtk_widget_set_visible(rating_bar,reviewing);
    if(reviewing) {
        cancel_draft();
        cancel_mask();
        if(picker>=0) target(-1);
        if(view.compare) toggle_compare();
        refresh_info();
    }
    gtk_widget_set_visible(tools,!value && photo.original.width);
    gtk_widget_set_sensitive(pages,!value);
    gtk_widget_queue_draw(canvas);
}
void go(int i) {
    if(busy || view.cropping) return;
    rate_mode(false);
    if(nav[i] && !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(nav[i])))
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(nav[i]),TRUE);
    else {tab=i; show_page();}
}
void fill_grid() {
    while(auto* tile=gtk_widget_get_first_child(flow)) gtk_flow_box_remove(GTK_FLOW_BOX(flow),tile);
    std::erase_if(chosen,[this](size_t i){return !film.included(i);});
    if(grid_offset>=film.visible.size()) grid_offset=0;
    size_t end=std::min(grid_offset+page_size,film.visible.size());
    film.grid_page(grid_offset,page_size);
    text(grid_count,film.visible.empty()?"沒有相符的相片":std::to_string(grid_offset+1)+" – "+
        std::to_string(end)+"  /  "+std::to_string(film.visible.size()));
    for(size_t k=grid_offset;k<end;++k) {
        const auto i=film.visible[k];
        auto* b=gtk_button_new();
        gtk_widget_add_css_class(b,"tile");
        if(i==current) gtk_widget_add_css_class(b,"selected");
        auto* col=box(nullptr,5,true);
        gtk_button_set_child(GTK_BUTTON(b),col);
        if(library.order==Library::Sort::date) {
            auto day=library.day(film.paths[i]);
            label(col,day.empty()?"拍攝日期不詳":day.c_str(),"caption");
        }
        auto* image=add(col,film.grid_image(i));
        gtk_widget_set_size_request(image,146,104);
        auto* name=g_filename_display_basename(film.paths[i].c_str());
        auto m=library.mark(film.paths[i]);
        auto caption=std::string(m.flag>0?"⚑ ":m.flag<0?"× ":"")+(m.stars?std::to_string(m.stars)+"★  ":"")+name;
        auto* title=label(col,caption.c_str(),"caption");
        gtk_label_set_ellipsize(GTK_LABEL(title),PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(GTK_LABEL(title),17);
        gtk_widget_set_tooltip_text(b,name); g_free(name);
        g_object_set_data(G_OBJECT(b),"index",GSIZE_TO_POINTER(i));
        g_signal_connect(b,"clicked",G_CALLBACK(+[](GtkButton* b,Editor* e){
            auto i=GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(b),"index"));
            if(g_object_steal_data(G_OBJECT(b),"long-picked")) return;
            auto flags=GPOINTER_TO_UINT(g_object_steal_data(G_OBJECT(b),"press-flags"));
            if(e->selecting() || (flags&(GDK_CONTROL_MASK|GDK_SHIFT_MASK))) {
                e->toggle_pick(i,(flags&GDK_SHIFT_MASK) || gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(e->range_mode))); return;
            }
            e->grid_mode(false); e->select(i);
        }),this);
        install_pick(b);
        gtk_flow_box_insert(GTK_FLOW_BOX(flow),b,-1);
    }
    refresh_selection();
}
void grid_mode(bool on) {
    if(view.cropping || busy || (on && film.paths.empty())) return;
    if(on) {
        cancel_draft();
        if(!persist()) return;
        rate_mode(false);
        if(picker>=0) target(-1);
        auto p=std::find(film.visible.begin(),film.visible.end(),current);
        if(p!=film.visible.end()) grid_offset=(p-film.visible.begin())/page_size*page_size;
        fill_grid();
    } else {gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(select_toggle),FALSE);film.grid_page(0,0);}
    gtk_widget_set_visible(grid,on);
    gtk_widget_set_visible(photo_column,!on);
    gtk_widget_set_visible(scroll,!on);
    sync_buttons();
    if(!on) gtk_widget_grab_focus(canvas);
}
void build_grid(GtkWidget* body) {
    grid=box(body,10,true);
    gtk_widget_set_hexpand(grid,true);
    auto* head=box(grid,10);
    gtk_widget_add_css_class(head,"group");
    button(head,"go-previous-symbolic","編輯","返回細節檢視　E",G_CALLBACK(+[](GtkButton*,Editor* e){e->grid_mode(false);}),this);
    label(head,"格點","heading");
    grid_count=label(head,"","muted",true);
    button(head,nullptr,"上一頁","上一頁",G_CALLBACK(+[](GtkButton*,Editor* e){
        if(e->grid_offset>=page_size) { e->grid_offset-=page_size; e->fill_grid(); }
    }),this);
    button(head,nullptr,"下一頁","下一頁",G_CALLBACK(+[](GtkButton*,Editor* e){
        if(e->grid_offset+page_size<e->film.visible.size()) { e->grid_offset+=page_size; e->fill_grid(); }
    }),this);
    pick_controls(head);
    auto* sc=add(grid,gtk_scrolled_window_new());
    gtk_widget_set_vexpand(sc,true);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sc),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    flow=gtk_flow_box_new();
    gtk_widget_set_valign(flow,GTK_ALIGN_START);
    gtk_flow_box_set_selection_mode(GTK_FLOW_BOX(flow),GTK_SELECTION_NONE);
    gtk_flow_box_set_homogeneous(GTK_FLOW_BOX(flow),TRUE);
    gtk_flow_box_set_max_children_per_line(GTK_FLOW_BOX(flow),12);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(sc),flow);
    gtk_widget_set_visible(grid,false);
}
void build_review() {
    rating_bar=box(nullptr,6);
    gtk_widget_add_css_class(rating_bar,"glass-tools");
    gtk_widget_set_halign(rating_bar,GTK_ALIGN_CENTER);
    gtk_widget_set_valign(rating_bar,GTK_ALIGN_END);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay),rating_bar);
    label(rating_bar,"資訊與評等","heading");
    rating_text=label(rating_bar,"","caption");
    button(rating_bar,nullptr,"挑選","挑選 P",G_CALLBACK(+[](GtkButton*,Editor* e){e->library.flag(1);}),this,"compact");
    button(rating_bar,nullptr,"拒絕","拒絕 X",G_CALLBACK(+[](GtkButton*,Editor* e){e->library.flag(-1);}),this,"compact");
    button(rating_bar,nullptr,"完成","編輯 E",G_CALLBACK(+[](GtkButton*,Editor* e){e->rate_mode(false);}),this,"compact");
    gtk_widget_set_visible(rating_bar,false);
    info_overlay=gtk_label_new("");
    gtk_label_set_ellipsize(GTK_LABEL(info_overlay),PANGO_ELLIPSIZE_MIDDLE);
    gtk_label_set_max_width_chars(GTK_LABEL(info_overlay),32);
    gtk_widget_add_css_class(info_overlay,"notice");
    gtk_widget_set_halign(info_overlay,GTK_ALIGN_START); gtk_widget_set_valign(info_overlay,GTK_ALIGN_START);
    gtk_widget_set_can_target(info_overlay,false);
    gtk_overlay_add_overlay(GTK_OVERLAY(overlay),info_overlay);
    gtk_widget_set_visible(info_overlay,false);
}
void clear_hold() {
    if(hold_timer) g_source_remove(std::exchange(hold_timer,0));
    if(std::exchange(held,false)) {
        view.temporary.reset(); redraw(); notify("");
    }
}
static void remove_film(dd::Edits& e) {
    e.look=dd::Look::neutral; e.look_amount=100; e.film_print=false;
}
void temporary(int group) {
    if(!photo.original.width || busy || view.cropping || picker>=0 || held) return;
    auto t=photo.edits;
    auto& b=photo.baseline;
    const bool compare_film=group==12 || (group<0 && tab==12);
    if(compare_film) remove_film(t);
    else if(group<0) {
        if(!audition_edits) t=b;
        t.geometry=photo.edits.geometry;
    }
    else if(group==0 || group==1) {
        t.exposure=b.exposure; t.contrast=b.contrast; t.highlights=b.highlights;
        t.highlight_curve=b.highlight_curve;
        t.shadows=b.shadows; t.whites=b.whites; t.blacks=b.blacks; t.points=b.points; t.curves=b.curves; t.splits=b.splits; t.parametric=b.parametric;
    } else if(group==9 || group==2 || group==3) {
        t.hsl=b.hsl; t.grades=b.grades; t.temperature=b.temperature; t.tint=b.tint;
        t.saturation=b.saturation; t.vibrance=b.vibrance; t.monochrome=b.monochrome;
    } else if(group==4) t.denoise=t.color_noise=t.sharpening=0;
    else if(group==6) t.texture=t.clarity=t.dehaze=t.vignette=t.grain=t.glow=0;
    else if(group==10) t.ca_red=t.ca_blue=t.defringe=t.shading=t.geometry.distortion=0;
    else if(group==5 || group==11) {
        std::erase_if(t.locals,[&](const auto& m){return LocalPanel::patch(m.kind)==(group==11);});
    } else return;
    held=true; view.temporary=std::move(t); redraw();
    notify(compare_film?"套用底片前":group<0?"調整前":"暫停這組調整");
}
void defer_hold(int group) {
    clear_hold();
    last_tool=group;
    hold_timer=g_timeout_add(350,[](gpointer p)->gboolean{
        auto* e=static_cast<Editor*>(p); e->hold_timer=0;
        e->temporary(e->last_tool); return G_SOURCE_REMOVE;
    },this);
}
void set_clip(bool active) {
    if(temp_clip==active) return;
    temp_clip=active;
    if(active) old_clip=view.clipping;
    view.clipping=active || old_clip;
    sync_buttons(); redraw();
}
void finish_wb(bool apply) {
    auto draft=std::exchange(wb_draft,std::nullopt);
    view.temporary.reset(); picker=picked=-1;
    if(apply && draft) edit(*draft);
    notify(""); refresh();
}
GtkWidget *show_graph{}, *show_info{}, *review_action{}, *prev_light{}, *prev_all{}, *range_mode{}, *view_actions{};
void fullscreen() {
    if(gtk_window_is_fullscreen(GTK_WINDOW(window))) gtk_window_unfullscreen(GTK_WINDOW(window));
    else gtk_window_fullscreen(GTK_WINDOW(window));
}
void shortcut_menu(GtkWidget* bar) {
    workspace_options=add(bar,gtk_menu_button_new(),"compact");
    gtk_menu_button_set_icon_name(GTK_MENU_BUTTON(workspace_options),"open-menu-symbolic");
    gtk_widget_set_tooltip_text(workspace_options,"檢視、外觀與先前調整");
    auto* pop=gtk_popover_new();
    gtk_menu_button_set_popover(GTK_MENU_BUTTON(workspace_options),pop);
    auto* col=box(nullptr,7,true); gtk_popover_set_child(GTK_POPOVER(pop),col);
    appearance_options(col);
    auto row=[&](GtkWidget* parent) {
        auto* r=box(parent,7);
        gtk_box_set_homogeneous(GTK_BOX(r),TRUE);
        return r;
    };
    auto* line=row(col);
    button(line,nullptr,"格點 / 編輯","切換相片瀏覽方式",G_CALLBACK(+[](GtkButton*,Editor* e){
        gtk_menu_button_popdown(GTK_MENU_BUTTON(e->workspace_options));
        e->grid_mode(!gtk_widget_get_visible(e->grid));
    }),this);
    button(line,nullptr,"全螢幕","進入或離開全螢幕",G_CALLBACK(+[](GtkButton*,Editor* e){
        gtk_menu_button_popdown(GTK_MENU_BUTTON(e->workspace_options));
        e->fullscreen();
    }),this);
    auto* actions=view_actions=box(col,7,true);
    line=row(actions);
    review_action=button(line,nullptr,"資訊與評等","切換評等模式",G_CALLBACK(+[](GtkButton*,Editor* e){
        gtk_menu_button_popdown(GTK_MENU_BUTTON(e->workspace_options));
        e->rate_mode(!e->reviewing);
    }),this);
    show_info=button(line,nullptr,"切換資訊覆疊","循環顯示檔名、尺寸、星等或隱藏",G_CALLBACK(+[](GtkButton*,Editor* e){
        gtk_menu_button_popdown(GTK_MENU_BUTTON(e->workspace_options));
        e->cycle_info();
    }),this);
    show_graph=button(actions,nullptr,"顯示 / 隱藏色階分佈圖","切換色階分佈圖",G_CALLBACK(+[](GtkButton*,Editor* e){
        gtk_menu_button_popdown(GTK_MENU_BUTTON(e->workspace_options));
        e->toggle_histogram();
    }),this);
    label(actions,"套用先前相片的調整","heading");
    line=row(actions);
    prev_light=button(line,nullptr,"光色與效果","保留目前構圖與遮色片",G_CALLBACK(+[](GtkButton*,Editor* e){
        gtk_menu_button_popdown(GTK_MENU_BUTTON(e->workspace_options));
        e->apply_previous(false);
    }),this);
    prev_all=button(line,nullptr,"全部編輯","含裁切、光學及遮色片",G_CALLBACK(+[](GtkButton*,Editor* e){
        gtk_menu_button_popdown(GTK_MENU_BUTTON(e->workspace_options));
        e->apply_previous(true);
    }),this);
    auto* controls=row(col);
    auto* left=add(controls,gtk_check_button_new_with_label("左手編輯"));
    touch_options(controls);
    g_signal_connect(left,"toggled",G_CALLBACK(+[](GtkCheckButton* w,Editor* e){
        gtk_box_reorder_child_after(GTK_BOX(e->workspace),e->scroll,
            gtk_check_button_get_active(w)?nullptr:e->photo_column);
    }),this);
    auto* old=add(col,gtk_check_button_new_with_label("使用 v0.7 鍵位（0／1 縮放、R 裁切）"));
    g_signal_connect(old,"toggled",G_CALLBACK(+[](GtkCheckButton* w,Editor* e){e->legacy_keys=gtk_check_button_get_active(w);}),this);
}
