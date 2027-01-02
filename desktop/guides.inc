// Store guide endpoints in original-image coordinates, just like masks.
GtkWidget *guide_toggle{}, *guide_count{}, *guide_apply{};
std::vector<dd::Guide> guides;
std::optional<dd::Guide> drawing_guide;
bool guiding() const {
    return view.cropping && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(guide_toggle));
}
void guide_status() {
    text(guide_count,std::to_string(guides.size())+" / 4");
    gtk_widget_set_sensitive(guide_apply,guides.size()>=2);
    gtk_widget_queue_draw(canvas);
}
void clear_guides() {
    drawing_guide.reset(); guides.clear();
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(guide_toggle),false);
    guide_status();
}
dd::Point guide_at(double x,double y) const {
    const auto& src=photo.original;
    auto g=view.crop.frame();
    auto dim=dd::output_size(src,g);
    auto [u,v]=dd::source_xy(src,g,(x-view.left)*dim.width/view.width-.5,(y-view.top)*dim.height/view.height-.5);
    return {float(std::clamp((u+.5)/src.width,0.,1.)),float(std::clamp((v+.5)/src.height,0.,1.))};
}
void guide_finish(double x,double y) {
    if(!drawing_guide) return;
    auto a=drawing_guide->a;
    auto b=guide_at(x,y);
    if(std::hypot(a.x-b.x,a.y-b.y)>.025) guides.push_back({a,b});
    else notify("引導線太短，請沿建築物或地平線拖曳");
    drawing_guide.reset(); guide_status();
}
void draw_guides(cairo_t* cr) {
    if(!guiding() || !view.width || !photo.original.width) return;
    auto& im=photo.original;
    auto g=view.crop.frame();
    auto dim=dd::output_size(im,g);
    auto project=[&](dd::Point p){
        auto [x,y]=dd::output_xy(im,g,p.x*im.width-.5,p.y*im.height-.5);
        return std::pair{view.left+(x+.5)*view.width/dim.width,view.top+(y+.5)*view.height/dim.height};
    };
    auto line=[&](dd::Guide l){
        auto [x,y]=project(l.a); auto [u,v]=project(l.b);
        if(!std::isfinite(x+y+u+v)) return;
        cairo_move_to(cr,x,y); cairo_line_to(cr,u,v);
        cairo_set_line_width(cr,3); cairo_set_source_rgba(cr,0,0,0,.7); cairo_stroke_preserve(cr);
        cairo_set_line_width(cr,1.5); cairo_set_source_rgb(cr,.72,.82,1); cairo_stroke(cr);
        cairo_arc(cr,x,y,3,0,2*G_PI); cairo_fill(cr);
        cairo_arc(cr,u,v,3,0,2*G_PI); cairo_fill(cr);
    };
    cairo_save(cr); cairo_rectangle(cr,view.left,view.top,view.width,view.height); cairo_clip(cr);
    for(auto& l:guides) line(l);
    if(drawing_guide) line(*drawing_guide);
    cairo_restore(cr);
}
void build_guides(GtkWidget* page) {
    auto* row=box(page,4);
    guide_toggle=button(row,nullptr,"引導式","沿水平或垂直邊緣繪製 2 至 4 條線",G_CALLBACK(+[](GtkButton* b,Editor* e){
        if(!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b))) e->clear_guides();
        else e->notify("在相片上沿水平或垂直邊緣畫 2 至 4 條線");
    }),this,"compact",true);
    guide_count=label(row,"0 / 4","caption",true);
    button(row,nullptr,"復原線段","移除最後一條引導線",G_CALLBACK(+[](GtkButton*,Editor* e){
        if(!e->guides.empty()) e->guides.pop_back();
        e->guide_status();
    }),this,"compact");
    guide_apply=button(row,nullptr,"套用","依引導線校正透視",G_CALLBACK(+[](GtkButton*,Editor* e){
        auto g=e->frame_geometry();
        if(!dd::upright(e->photo.small,g,dd::Upright::guided,e->guides)) {
            e->notify("引導線不足或方向不確定，請復原線段後重畫"); return;
        }
        e->clear_guides(); e->set_frame_geometry(g); e->notify("");
    }),this,"compact");
    gtk_widget_set_sensitive(guide_apply,false);
}
