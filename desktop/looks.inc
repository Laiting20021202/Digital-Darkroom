// Included in Presets. Both types of audition are based on the committed edit.
std::function<void(std::optional<dd::Edits>)> audition;
std::array<GtkWidget*,dd::look_names.size()> look_cards{},look_images{};
GtkWidget *featured_tab{}, *user_tab{}, *featured{}, *personal{}, *look_title{}, *look_apply{}, *look_cancel{};
GtkWidget *user_audition{}, *user_cancel{};
ColorSlider look_amount;
int look_index=-1;
bool user_applied=false;
void set_user_applied(bool applied) {
    user_applied=applied;
    for(auto* w:{apply,user_audition}) if(w) gtk_widget_set_sensitive(w,!applied && !names.empty());
}
bool apply_user() {
    if(user_applied || names.empty() || !use) return false;
    try {
        auto edits=result();
        cancel_look();
        use(edits);
        if(current()!=edits) return false;
        // Reapplying a partial blend to its own output would accumulate it.
        set_user_applied(true);
        thumbnail();
        return true;
    } catch(const std::exception& ex) {
        cancel_look(); message(ex.what(),true); return false;
    }
}
bool auditioning() const {
    return look_index>=0 || (user_audition && gtk_check_button_get_active(GTK_CHECK_BUTTON(user_audition)));
}
void cancel_look() {
    if(look_index>=0) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(look_cards[look_index]),FALSE);
        look_index=-1;
        look_amount.set(100,100);
        text(look_title,"選取風格");
        for(auto* w:{look_apply,look_cancel,look_amount.row}) gtk_widget_set_sensitive(w,FALSE);
        if(audition) audition(std::nullopt);
    } else if(auditioning()) {
        gtk_check_button_set_active(GTK_CHECK_BUTTON(user_audition),FALSE);
    }
}
bool apply_look_preview() {
    if(!auditioning() || !use) return false;
    if(look_index<0) return apply_user();
    try {
        auto edits=dd::styled(current(),look_index,float(look_amount.current));
        cancel_look();
        use(edits);
        return true;
    } catch(const std::exception& ex) {
        cancel_look(); message(ex.what(),true); return false;
    }
}
void enter_looks() {
    if(!featured_tab) return;
    cancel_look();
    set_user_applied(false);
    if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(user_tab))) {thumbnail();return;}
    bool loaded=current && source && source().width>0;
    bool ready=loaded && current().process>=11;
    text(look_title,!loaded?"請開啟相片":!ready?"請先升級顯影":"選取風格");
    for(size_t i=0;i<look_cards.size();++i) {
        gtk_widget_set_sensitive(look_cards[i],FALSE);
        gtk_picture_set_paintable(GTK_PICTURE(look_images[i]),nullptr);
    }
    if(!ready) return;
    attempt([&]{
        auto small=dd::preview(source(),160);
        for(size_t i=0;i<look_cards.size();++i) {
            paint_thumbnail(look_images[i],small,dd::styled(current(),int(i),100));
            gtk_widget_set_sensitive(look_cards[i],TRUE);
        }
    });
}
void select_look(int i) {
    if(!current || !source || !source().width || current().process<11) return;
    look_index=i;
    text(look_title,dd::look_names[i]);
    for(auto* w:{look_apply,look_cancel,look_amount.row}) gtk_widget_set_sensitive(w,TRUE);
    if(audition) audition(dd::styled(current(),i,float(look_amount.current)));
    // On small screens reveal the actions when the last row is picked.
    auto* scroller=gtk_widget_get_ancestor(featured,GTK_TYPE_SCROLLED_WINDOW);
    graphene_rect_t r{};
    if(scroller && gtk_widget_compute_bounds(look_apply,scroller,&r) && r.origin.y<0) {
        auto* a=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroller));
        gtk_adjustment_set_value(a,gtk_adjustment_get_value(a)+r.origin.y-8);
    }
}
void build_looks(GtkWidget* page) {
    auto* content=box(page,8,true);
    gtk_widget_add_css_class(content,"group");
    auto* tabs=box(content,6);
    gtk_box_set_homogeneous(GTK_BOX(tabs),TRUE);
    gtk_widget_add_css_class(tabs,"look-tabs");
    auto switch_tab=G_CALLBACK(+[](GtkToggleButton* b,Presets* p){
        if(!gtk_toggle_button_get_active(b)) return;
        bool show=GTK_WIDGET(b)==p->featured_tab;
        gtk_widget_set_visible(p->featured,show);
        gtk_widget_set_visible(p->personal,!show);
        p->enter_looks();
    });
    featured_tab=selector(tabs,"精選",nullptr,0,switch_tab,this);
    user_tab=selector(tabs,"我的預設集",featured_tab,1,switch_tab,this);
    featured=box(content,7,true);
    personal=box(content,8,true);
    gtk_widget_set_visible(personal,FALSE);
    auto* actions=box(featured,6);
    look_title=label(actions,"選取風格","heading",true);
    look_cancel=button(actions,nullptr,"取消","取消預覽  Esc",G_CALLBACK(+[](GtkButton*,Presets* p){
        p->cancel_look();
    }),this,"compact");
    look_apply=button(actions,nullptr,"套用","套用風格  Enter",G_CALLBACK(+[](GtkButton*,Presets* p){
        p->apply_look_preview();
    }),this,"primary");
    gtk_widget_add_css_class(look_apply,"compact");
    look_amount.build(featured,"總量",0,100,1,nullptr,[this](float v) {
        look_amount.set(v,100);
        if(look_index>=0 && audition) audition(dd::styled(current(),look_index,v));
    });
    look_amount.set(100,100);
    for(auto* w:{look_apply,look_cancel,look_amount.row}) gtk_widget_set_sensitive(w,FALSE);
    auto* grid=GTK_GRID(add(featured,gtk_grid_new()));
    gtk_grid_set_column_homogeneous(grid,TRUE);
    gtk_grid_set_column_spacing(grid,9);
    gtk_grid_set_row_spacing(grid,8);
    for(size_t i=0;i<look_cards.size();++i) {
        auto* card=look_cards[i]=gtk_toggle_button_new();
        gtk_widget_set_sensitive(card,FALSE);
        gtk_widget_add_css_class(card,"look-card");
        if(i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(card),GTK_TOGGLE_BUTTON(look_cards[0]));
        auto* tile=box(nullptr,3,true);
        gtk_button_set_child(GTK_BUTTON(card),tile);
        auto* frame=add(tile,gtk_overlay_new());
        gtk_widget_add_css_class(frame,"look-frame");
        gtk_widget_set_overflow(frame,GTK_OVERFLOW_HIDDEN);
        gtk_widget_set_size_request(frame,90,90);
        auto* image=look_images[i]=gtk_picture_new();
        gtk_picture_set_can_shrink(GTK_PICTURE(image),TRUE);
        gtk_overlay_add_overlay(GTK_OVERLAY(frame),image);
        auto* check=gtk_image_new_from_icon_name("object-select-symbolic");
        gtk_widget_add_css_class(check,"look-check");
        gtk_widget_set_halign(check,GTK_ALIGN_END);
        gtk_widget_set_valign(check,GTK_ALIGN_START);
        gtk_overlay_add_overlay(GTK_OVERLAY(frame),check);
        auto* name=label(tile,dd::look_names[i],nullptr);
        gtk_label_set_xalign(GTK_LABEL(name),.5);
        gtk_accessible_update_property(GTK_ACCESSIBLE(card),GTK_ACCESSIBLE_PROPERTY_LABEL,dd::look_names[i],-1);
        gtk_grid_attach(grid,card,i%2,i/2,1,1);
        g_object_set_data(G_OBJECT(card),"choice",GINT_TO_POINTER(int(i)));
        g_signal_connect(card,"toggled",G_CALLBACK(+[](GtkToggleButton* b,Presets* p){
            if(gtk_toggle_button_get_active(b)) p->select_look(choice(b));
        }),this);
    }
}
