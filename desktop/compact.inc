// Size decisions belong to the top-level surface. Filmstrip visibility and
// changing image dimensions must not cause the workspace to switch layouts.
GtkWidget *brand{}, *export_title{}, *footer{}, *rotate_left{}, *rotate_right{}, *histogram_expand{};
bool compact_width=false, compact_height=false;
std::string full_info;

void refresh_status() {
    const char* value=save_timer?"儲存中…":unsaved?"編輯尚未儲存":photo.original.width?"本機編輯":"";
    if(compact_width) value=save_timer?"儲存中":unsaved?"未儲存":"";
    text(status,value);
}
void refresh_histogram() {
    bool expanded=!compact_height || gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(histogram_expand));
    gtk_widget_set_visible(chart,expanded);
    gtk_widget_set_visible(histogram_expand,compact_height);
    gtk_button_set_icon_name(GTK_BUTTON(histogram_expand),expanded?"pan-down-symbolic":"pan-end-symbolic");
    gtk_widget_set_tooltip_text(histogram_expand,expanded?"收合色階分佈圖":"展開色階分佈圖");
}
void toggle_histogram() {
    bool show=!gtk_widget_get_visible(histogram);
    gtk_widget_set_visible(histogram,show);
    if(show && compact_height) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(histogram_expand),TRUE);
}
void layout_for_size(int width,int height) {
    if(width<1 || height<1) return;
    if(compact_width!=(width<=1130)) {
        compact_width=width<=1130;
        if(compact_width) gtk_widget_add_css_class(footer,"narrow");
        else gtk_widget_remove_css_class(footer,"narrow");
        gtk_box_set_spacing(GTK_BOX(footer),compact_width?2:4);
        gtk_widget_set_margin_start(info,compact_width?1:6);
        gtk_widget_set_margin_start(status,compact_width?0:7);
        gtk_widget_set_size_request(brand,compact_width?144:184,36);
        gtk_widget_set_visible(gtk_widget_get_last_child(gtk_button_get_child(GTK_BUTTON(open))),!compact_width);
        gtk_widget_set_visible(export_title,!compact_width);
        auto* fit_text=gtk_widget_get_last_child(gtk_button_get_child(GTK_BUTTON(fit)));
        gtk_widget_set_visible(fit_text,!compact_width);
        if(photo.original.width) dimensions();
        refresh_status();
    }
    if(compact_height!=(height<=650)) {
        compact_height=height<=650;
        if(compact_height) gtk_widget_add_css_class(histogram,"condensed");
        else gtk_widget_remove_css_class(histogram,"condensed");
        gtk_widget_set_margin_top(tabs,compact_height?6:12);
        refresh_histogram();
    }
}
void watch_window_size() {
    // Permit the first resize from a full-width layout to reach 850 px.
    for(auto* b:{crop_button,fit,open}) {
        auto* caption=gtk_widget_get_last_child(gtk_button_get_child(GTK_BUTTON(b)));
        gtk_label_set_ellipsize(GTK_LABEL(caption),PANGO_ELLIPSIZE_END);
    }
    g_signal_connect(window,"realize",G_CALLBACK(+[](GtkWidget* w,Editor* self){
        auto* surface=gtk_native_get_surface(GTK_NATIVE(w));
        g_signal_connect_after(surface,"layout",G_CALLBACK(+[](GdkSurface*,int width,int height,Editor* e){
            e->layout_for_size(width,height);
        }),self);
    }),this);
}
