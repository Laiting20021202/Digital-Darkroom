// Reuse the editor's pending canvas frame. Meter once, then interpolate from
// the committed edit, never from the preceding slider event.
std::optional<dd::Edits> natural_goal;
ColorSlider natural_strength;
GtkWidget *natural_value{}, *natural_panel{}, *natural_button{}, *natural_apply{}, *automatic{};

void natural_values(const dd::Edits& state) {
    for(int i:{0,1,2,3,8,9}) {
        auto field=i<8?controls[i].field:extra_controls[i-8].field;
        sliders[i].set(state.*field,photo.baseline.*field);
        gtk_widget_set_sensitive(sliders[i].row,!natural_goal);
    }
    gtk_widget_set_sensitive(automatic,!natural_goal);
}
void preview_natural(float percent) {
    if(!natural_goal) return;
    natural_strength.set(percent,0);
    auto edits=dd::natural_amount(photo.edits,*natural_goal,percent);
    natural_values(edits);
    auto delta=int(std::round(edits.vibrance));
    text(natural_value,"自然飽和度  "+std::string(delta>0?"+":"")+std::to_string(delta));
    gtk_widget_set_sensitive(natural_apply,edits!=photo.edits);
    show_audition(std::move(edits));
}
void end_natural(bool apply) {
    if(!natural_goal) return;
    auto next=apply?std::move(audition_edits):std::nullopt;
    natural_goal.reset();
    gtk_widget_set_visible(natural_panel,FALSE);
    gtk_widget_set_has_tooltip(natural_button,TRUE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(natural_button),FALSE);
    natural_values(photo.edits);
    show_audition(std::nullopt);
    if(next) edit(std::move(*next));
}
void begin_natural() {
    if(busy || view.cropping || !photo.original.width || tab!=0 || natural_goal) return;
    try {
        auto target=dd::natural_target(photo.small,photo.edits);
        if(target==photo.edits) {
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(natural_button),FALSE);
            notify("目前相片不需要額外增強");
            return;
        }
        natural_goal=std::move(target);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(natural_button),TRUE);
        gtk_widget_set_has_tooltip(natural_button,FALSE);
        gtk_widget_set_visible(natural_panel,TRUE);
        preview_natural(60);
    } catch(const std::exception& ex) {
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(natural_button),FALSE);
        notify(ex.what(),true);
    }
}
void build_natural(GtkWidget* light) {
    natural_button=button(light,nullptr,"自然增強","依構圖試調光線、色彩與 RAW 細節",G_CALLBACK(+[](GtkButton*,Editor* e){
        if(e->natural_goal) e->end_natural(false); else e->begin_natural();
    }),this,"compact",true);
    gtk_widget_set_size_request(natural_button,-1,44);
    natural_panel=box(light,4,true);
    auto* actions=box(natural_panel,6);
    natural_value=label(actions,"","muted",true);
    button(actions,nullptr,"取消","還原試看前設定  Esc",G_CALLBACK(+[](GtkButton*,Editor* e){
        e->end_natural(false);
    }),this,"compact");
    natural_apply=button(actions,nullptr,"套用","套用自然增強  Enter",G_CALLBACK(+[](GtkButton*,Editor* e){
        e->end_natural(true);
    }),this,"primary");
    gtk_widget_add_css_class(natural_apply,"compact");
    label(natural_panel,"按住相片比較增強前的效果","muted");
    natural_strength.build(natural_panel,"總量",0,100,1,nullptr,[this](float v){preview_natural(v);});
    gtk_widget_set_visible(natural_panel,FALSE);
}
