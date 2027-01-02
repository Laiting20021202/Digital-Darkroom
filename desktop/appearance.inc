// Header reflection is a bounded, soft average of the displayed preview.
// Only the UI surface receives it, never the image or its color transform.
GtkWidget *reflection{}, *day_mode{}, *night_mode{}, *cancel_stroke{};
bool daylight=false;
static fs::path appearance_path() {
    return fs::path(g_get_user_data_dir())/"digital-darkroom"/"light-theme";
}
void apply_theme(bool light,bool save=true) {
    daylight=light;
    if(light) gtk_widget_add_css_class(window,"light");
    else gtk_widget_remove_css_class(window,"light");
    g_object_set(gtk_settings_get_default(),"gtk-application-prefer-dark-theme",!light,nullptr);
    if(!save) return;
    auto path=appearance_path();
    std::error_code ec;
    if(light) {
        if(g_mkdir_with_parents(path.parent_path().c_str(),0700) || !g_file_set_contents(path.c_str(),"1",1,nullptr))
            notify("無法記住外觀偏好",true);
    } else if(!fs::remove(path,ec) && ec) notify("無法記住外觀偏好",true);
}
void appearance_options(GtkWidget* col) {
    auto* line=box(col,8);
    label(line,"外觀","heading",true);
    auto* options=segments(line);
    auto changed=G_CALLBACK(+[](GtkToggleButton* b,Editor* e){
        if(gtk_toggle_button_get_active(b) && (choice(b)!=0)!=e->daylight)
            e->apply_theme(choice(b)!=0);
    });
    night_mode=selector(options,"深色",nullptr,0,changed,this);
    day_mode=selector(options,"淺色",night_mode,1,changed,this);
    gtk_widget_set_size_request(day_mode,72,34);
    gtk_widget_set_size_request(night_mode,72,34);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(daylight?day_mode:night_mode),TRUE);
}
GtkWidget* header_glass(GtkWidget* bar) {
    auto* layer=gtk_overlay_new();
    reflection=gtk_drawing_area_new();
    gtk_widget_set_can_target(reflection,FALSE);
    gtk_overlay_set_child(GTK_OVERLAY(layer),reflection);
    gtk_overlay_add_overlay(GTK_OVERLAY(layer),bar);
    gtk_overlay_set_measure_overlay(GTK_OVERLAY(layer),bar,TRUE);
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(reflection),
        [](GtkDrawingArea*,cairo_t* cr,int width,int height,gpointer p) {
            auto& frame=static_cast<Editor*>(p)->view.after;
            if(!frame.width || !frame.height || frame.pixels.empty()) return;
            // Eight wide overlapping samples, interpolated by Cairo. Fixed
            // cost even on HiDPI screens, with no full-size blurred surface.
            auto* grad=cairo_pattern_create_linear(0,0,width,height*.5);
            for(int i=0;i<=8;++i) {
                unsigned r=0,g=0,b=0;
                for(int y=0;y<8;++y) for(int x=-6;x<=6;++x) {
                    int u=std::clamp((i*8+x)*frame.width/64,0,frame.width-1);
                    int v=y*frame.height/24;
                    auto c=frame.pixels[size_t(v)*frame.width+u];
                    r+=(c>>16)&255; g+=(c>>8)&255; b+=c&255;
                }
                constexpr double unit=1./(104*255);
                cairo_pattern_add_color_stop_rgb(grad,i/8.,r*unit,g*unit,b*unit);
            }
            cairo_set_source(cr,grad);
            cairo_paint(cr);
            cairo_pattern_destroy(grad);
        },this,nullptr);
    return layer;
}
