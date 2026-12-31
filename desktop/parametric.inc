std::array<ColorSlider,7> zones;
GtkWidget *zone_graph{}, *zone_page{}, *zone_tab{}, *point_tab{};
std::array<float,8> pick_weights{},pick_values{};
int zone_target=-1;
float zone_origin=0;

GtkWidget* curves_page() {
    auto* page=box(nullptr,3,true);
    auto* row=segments(page);
    auto* stack=add(page,gtk_stack_new());
    gtk_stack_set_hhomogeneous(GTK_STACK(stack),false);
    gtk_stack_set_vhomogeneous(GTK_STACK(stack),false);
    auto toggle=G_CALLBACK(+[](GtkToggleButton* b,GtkStack* s){
        if(gtk_toggle_button_get_active(b)) gtk_stack_set_visible_child_name(s,choice(b)?"zones":"points");
    });
    point_tab=selector(row,"點曲線",nullptr,0,toggle,stack);
    zone_tab=selector(row,"參數型曲線",point_tab,1,toggle,stack);
    gtk_stack_add_named(GTK_STACK(stack),color.curves(),"points");
    zone_page=box(nullptr,4,true);
    gtk_widget_add_css_class(zone_page,"group");
    gtk_stack_add_named(GTK_STACK(stack),zone_page,"zones");
    zone_graph=add(zone_page,gtk_drawing_area_new(),"chart");
    gtk_widget_set_size_request(zone_graph,190,170);
    gtk_widget_set_cursor_from_name(zone_graph,"ns-resize");
    gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(zone_graph),[](GtkDrawingArea*,cairo_t* c,int w,int h,gpointer ptr){
        const auto& e=static_cast<Editor*>(ptr)->photo.edits;
        cairo_set_source_rgba(c,1,1,1,.18);
        for(float x:e.splits) {cairo_move_to(c,x*.01*w,0);cairo_line_to(c,x*.01*w,h);}
        cairo_move_to(c,0,h); cairo_line_to(c,w,0); cairo_stroke(c);
        cairo_set_source_rgb(c,.65,.94,.85);
        for(int i=0;i<=w;++i) cairo_line_to(c,i,h*(1-dd::sample_parametric(e,float(i)/w)));
        cairo_stroke(c);
    },this,nullptr);
    auto* drag=gtk_gesture_drag_new();
    g_signal_connect(drag,"drag-begin",G_CALLBACK(+[](GtkGestureDrag*,double x,double,Editor* s){
        auto& e=s->photo.edits;
        float p=x*100/gtk_widget_get_width(s->zone_graph);
        s->zone_target=std::upper_bound(e.splits.begin(),e.splits.end(),p)-e.splits.begin();
        s->zone_origin=e.parametric[s->zone_target];
    }),this);
    g_signal_connect(drag,"drag-update",G_CALLBACK(+[](GtkGestureDrag*,double,double dy,Editor* s){
        if(s->zone_target<0) return;
        auto e=s->photo.edits;
        e.parametric[s->zone_target]=std::clamp(s->zone_origin-float(dy),-100.f,100.f);
        s->edit(e,930+s->zone_target);
    }),this);
    gtk_widget_add_controller(zone_graph,GTK_EVENT_CONTROLLER(drag));
    const char* labels[]={"陰影","暗部","光線","亮部","陰影分界","中間色調分界","亮部分界"};
    for(int i:{3,2,1,0,4,5,6}) {
        zones[i].build(zone_page,labels[i],i<4?-100:1,i<4?100:99,1,nullptr,[this,i](float v){
            if(updating) return;
            auto e=photo.edits;
            if(i<4) e.parametric[i]=v;
            else {
                int k=i-4;
                float lo=k?e.splits[k-1]+1:1,hi=k<2?e.splits[k+1]-1:99;
                e.splits[k]=std::clamp(v,lo,hi);
                zones[i].set(e.splits[k],25*(k+1));
            }
            edit(e,930+i);
        });
    }
    button(zone_page,nullptr,"重設參數型曲線","保留點曲線",G_CALLBACK(+[](GtkButton*,Editor* s){
        auto e=s->photo.edits; e.parametric={}; e.splits=dd::Edits{}.splits; s->edit(e);
    }),this,"compact");
    return page;
}
void refresh_zones() {
    auto& e=photo.edits;
    if(e.process<11) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(point_tab),true);
    gtk_widget_set_sensitive(zone_tab,e.process>=11);
    for(int i=0;i<7;++i) zones[i].set(i<4?e.parametric[i]:e.splits[i-4],i<4?0:25*(i-3));
    gtk_widget_queue_draw(zone_graph);
}

