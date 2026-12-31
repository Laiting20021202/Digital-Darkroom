#pragma once

#include "color_widgets.hpp"

struct CurveEditor {
    explicit CurveEditor(ColorSettings& s) : settings(s) {}
    ColorSettings& settings;
    GtkWidget *graph{}, *heading{}, *remove{};
    std::array<GtkWidget*,5> channels{};
    ColorSlider input, output;
    int channel=0, node=0;
    static constexpr const char* titles[]={"RGB","紅","綠","藍","明度"};
    static constexpr const char* tips[]={"白色色版 · RGB","紅色色版 · 上加紅，下偏青","綠色色版 · 上加綠，下偏洋紅",
                                         "藍色色版 · 上加藍，下偏黃","明度曲線"};
    static constexpr double colors[][3]={{.88,.93,.95},{1,.42,.39},{.37,.9,.61},{.39,.7,1},{1,1,1}};
    static constexpr float gap=.004f;
    dd::Points points;
    dd::Point origin{};
    int dragged=-1;

    bool modified(int c) const {
        const auto& e=settings.state;
        return !e.points[c].empty() || (c<4 && e.curves[c]!=dd::identity_curve);
    }

    void refresh() {
        if (!graph) return;
        const auto& e=settings.state;
        points=e.points[channel];
        if (points.empty()) {
            // Old recipes have five fixed knots. Preserve all of them when
            // converting a non-linear legacy curve to free control points.
            if (channel<4 && (!e.v3 || e.curves[channel]!=dd::identity_curve)) {
                for (int i=0;i<5;++i) points.push_back({i*.25f,e.curves[channel][i]});
            } else points={{0,0},{1,1}};
        }
        node=std::clamp(node,0,int(points.size())-1);
        for (int i=0;i<5;++i) {
            if (modified(i)) gtk_widget_add_css_class(channels[i],"adjusted");
            else gtk_widget_remove_css_class(channels[i],"adjusted");
        }
        text(heading,std::string("點曲線  ·  ")+titles[channel]);
        auto p=points[node];
        bool movable=interior();
        gtk_widget_set_sensitive(remove,movable);
        gtk_widget_set_sensitive(input.row,movable);
        input.set(p.x*100,movable ? (points[node-1].x+points[node+1].x)*50 : p.x*100);
        output.set(p.y*100,p.x*100);
        gtk_widget_queue_draw(graph);
    }

    bool interior() const { return node>0 && node+1<int(points.size()); }

    void save(dd::Points updated,int id) {
        auto e=settings.state;
        if (channel<4) e.curves[channel]=dd::identity_curve;
        e.points[channel]=std::move(updated);
        settings.edit(std::move(e),id);
    }

    void reset() {
        node=0;
        save({},-1);
        refresh();
    }

    void erase() {
        if (!interior()) return;
        auto changed=points;
        changed.erase(changed.begin()+node);
        --node;
        if (changed.size()==2 && changed.front().y==0 && changed.back().y==1) changed.clear();
        save(std::move(changed),-1);
    }

    void move(float x,float y) {
        auto p=points[node];
        if (interior() && x!=p.x) {
            const auto a=points[node-1].x+gap,b=points[node+1].x-gap;
            if (a<=b) p.x=std::clamp(x,a,b);
        }
        p.y=std::clamp(y,0.f,1.f);
        if (points[node]==p) { refresh(); return; }
        auto updated=points;
        updated[node]=p;
        save(std::move(updated),100+channel*16+node);
    }

    double width() const { return std::max(1,gtk_widget_get_width(graph)-20); }
    double height() const { return std::max(1,gtk_widget_get_height(graph)-20); }
    int nearest(double x,double y) const {
        double best=10;
        int found=-1;
        for (int i=0;i<int(points.size());++i) {
            const auto& p=points[i];
            double d=std::hypot(x-10-width()*p.x,y-10-height()*(1-p.y));
            if (d<=best) { best=d; found=i; }
        }
        return found;
    }

    void begin(double x,double y) {
        gtk_widget_grab_focus(graph);
        dragged=-1;
        int i=nearest(x,y);
        if (i>=0) { node=i; refresh(); }
        else {
            if (points.size()>=16 || x<10 || y<10 || x>width()+10 || y>height()+10) return;
            float u=std::round((x-10)/width()*1000)*.001;
            float v=std::round((1-(y-10)/height())*1000)*.001;
            auto it=std::lower_bound(points.begin(),points.end(),u,
                                      [](dd::Point p,float n){return p.x<n;});
            if (it==points.begin() || it==points.end() || u-(it-1)->x<gap || it->x-u<gap) return;
            node=int(it-points.begin());
            auto changed=points;
            changed.insert(changed.begin()+node,{u,v});
            save(std::move(changed),100+channel*16+node);
            if (node>=int(points.size()) || points[node].x!=u) return;
        }
        origin=points[node];
        dragged=channel*16+node;
    }

    void drag(double dx,double dy) {
        if (dragged!=channel*16+node) return;
        auto q=[](double v){return float(std::round(v*1000)/1000);};
        move(dx?q(origin.x+dx/width()):origin.x,dy?q(origin.y-dy/height()):origin.y);
    }

    void plot(cairo_t* cr,int w,int h) const {
        cairo_translate(cr,10,10); w-=20; h-=20;
        cairo_set_line_width(cr,1);
        cairo_set_source_rgba(cr,1,1,1,.13);
        for (int k=0;k<=4;++k) {
            cairo_move_to(cr,w*k/4.,0); cairo_line_to(cr,w*k/4.,h);
            cairo_move_to(cr,0,h*k/4.); cairo_line_to(cr,w,h*k/4.);
        }
        cairo_move_to(cr,0,h); cairo_line_to(cr,w,0); cairo_stroke(cr);
        const auto& rgb=colors[channel];
        cairo_set_source_rgb(cr,rgb[0],rgb[1],rgb[2]); cairo_set_line_width(cr,2);
        const auto& e=settings.state;
        for (int i=0;i<=w;++i) {
            float x=float(i)/w;
            float y=channel<4 && e.points[channel].empty() ? dd::sample_curve(e.curves[channel],x)
                                                          : dd::sample_points(points,x);
            cairo_line_to(cr,i,(1-y)*h);
        }
        cairo_stroke(cr);
        for (int i=0;i<int(points.size());++i) {
            auto p=points[i];
            cairo_arc(cr,w*p.x,h*(1-p.y),i==node?6:4,0,2*G_PI);
            cairo_set_source_rgb(cr,.12,.14,.15); cairo_fill_preserve(cr);
            cairo_set_source_rgb(cr,rgb[0],rgb[1],rgb[2]);
            if (i==node) cairo_fill(cr); else cairo_stroke(cr);
        }
    }

    GtkWidget* build() {
        auto* page=box(nullptr,9,true);
        gtk_widget_add_css_class(page,"group");
        auto* top=box(page,4);
        heading=label(top,"點曲線","heading",true);
        button(top,nullptr,"重設色版","只重設目前色版",G_CALLBACK(+[](GtkButton*,CurveEditor* c){c->reset();}),this,"number");
        auto* row=segments(page);
        gtk_widget_add_css_class(row,"channels");
        for (int i=0;i<5;++i) {
            auto* b=selector(row,titles[i],channels[0],i,G_CALLBACK(+[](GtkToggleButton* b,CurveEditor* c){
                if (!gtk_toggle_button_get_active(b)) return;
                c->channel=choice(b);
                c->node=0;
                c->dragged=-1;
                c->refresh();
            }),this);
            channels[i]=b;
            color_selector_keys(b);
            gtk_widget_add_css_class(b,("channel"+std::to_string(i)).c_str());
            gtk_widget_set_tooltip_text(b,tips[i]);
            gtk_accessible_update_property(GTK_ACCESSIBLE(b),GTK_ACCESSIBLE_PROPERTY_LABEL,tips[i],-1);
            auto* content=box(nullptr,4);
            gtk_widget_set_halign(content,GTK_ALIGN_CENTER);
            auto* dot=box(content);
            gtk_widget_add_css_class(dot,"channel-dot");
            gtk_widget_set_valign(dot,GTK_ALIGN_CENTER);
            label(content,titles[i],nullptr);
            gtk_button_set_child(GTK_BUTTON(b),content);
        }
        graph=add(page,gtk_drawing_area_new(),"chart");
        gtk_widget_set_size_request(graph,200,220);
        gtk_widget_add_css_class(graph,"color-control");
        gtk_widget_set_focusable(graph,TRUE);
        gtk_widget_set_cursor_from_name(graph,"crosshair");
        gtk_accessible_update_property(GTK_ACCESSIBLE(graph),GTK_ACCESSIBLE_PROPERTY_LABEL,
                                       "曲線，左右鍵選點，上下鍵調整，Delete 刪除",-1);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(graph),[](GtkDrawingArea*,cairo_t* cr,int w,int h,gpointer p){
            static_cast<CurveEditor*>(p)->plot(cr,w,h);
        },this,nullptr);
        auto* d=gtk_gesture_drag_new();
        g_signal_connect(d,"drag-begin",G_CALLBACK(+[](GtkGestureDrag*,double x,double y,CurveEditor* c){c->begin(x,y);}),this);
        g_signal_connect(d,"drag-update",G_CALLBACK(+[](GtkGestureDrag*,double x,double y,CurveEditor* c){c->drag(x,y);}),this);
        g_signal_connect(d,"drag-end",G_CALLBACK(+[](GtkGestureDrag*,double,double,CurveEditor* c){c->dragged=-1;}),this);
        gtk_widget_add_controller(graph,GTK_EVENT_CONTROLLER(d));
        auto* click=gtk_gesture_click_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(click),GTK_PHASE_CAPTURE);
        g_signal_connect(click,"pressed",G_CALLBACK(+[](GtkGestureClick* g,int n,double x,double y,CurveEditor* c) {
            if (n!=2) return;
            gtk_gesture_set_state(GTK_GESTURE(g),GTK_EVENT_SEQUENCE_CLAIMED);
            int i=c->nearest(x,y);
            if (i>0 && i+1<int(c->points.size())) {
                c->dragged=-1;
                c->node=i;
                c->erase();
            }
        }),this);
        gtk_widget_add_controller(graph,GTK_EVENT_CONTROLLER(click));
        auto* right=gtk_gesture_click_new();
        gtk_gesture_single_set_button(GTK_GESTURE_SINGLE(right),GDK_BUTTON_SECONDARY);
        g_signal_connect(right,"pressed",G_CALLBACK(+[](GtkGestureClick*,int,double x,double y,CurveEditor* c) {
            int i=c->nearest(x,y);
            if (i>0 && i+1<int(c->points.size())) { c->node=i; c->erase(); }
        }),this);
        gtk_widget_add_controller(graph,GTK_EVENT_CONTROLLER(right));
        auto* keys=gtk_event_controller_key_new();
        g_signal_connect(keys,"key-pressed",G_CALLBACK(+[](GtkEventControllerKey*,guint k,guint,
                                                         GdkModifierType mods,CurveEditor* c)->gboolean {
            auto p=c->points[c->node];
            float step=(mods&GDK_SHIFT_MASK)?.001f:.01f;
            if (k==GDK_KEY_Delete || k==GDK_KEY_BackSpace) c->erase();
            else if (k==GDK_KEY_Left || k==GDK_KEY_Right) {
                c->node+=k==GDK_KEY_Left?-1:1;
                c->refresh();
            } else if (k==GDK_KEY_Up || k==GDK_KEY_Down) c->move(p.x,p.y+(k==GDK_KEY_Up?step:-step));
            else return FALSE;
            return TRUE;
        }),this);
        gtk_widget_add_controller(graph,keys);
        auto* values=box(page,12);
        gtk_box_set_homogeneous(GTK_BOX(values),TRUE);
        input.build(values,"輸入 %",0,100,.1,nullptr,[this](float x){move(x*.01f,points[node].y);});
        output.build(values,"輸出 %",0,100,.1,nullptr,[this](float y){move(points[node].x,y*.01f);});
        auto* actions=box(page,4);
        label(actions,"點按新增，雙點刪除","muted",true);
        remove=button(actions,nullptr,"刪除節點","刪除選取的內部節點  Delete",
                      G_CALLBACK(+[](GtkButton*,CurveEditor* c){c->erase();}),this,"number");
        refresh();
        return page;
    }
};
