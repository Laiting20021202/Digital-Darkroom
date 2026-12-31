#pragma once

#include "color_widgets.hpp"
#include "view.hpp"
#include <local.hpp>

struct LocalPanel {
    using Kind=dd::LocalKind;
    std::function<void(dd::Edits,int)> edit;
    std::function<void()> redraw;
    dd::Edits state;
    dd::LocalEdit draft,stroke;
    int selected=-1, width=0,height=0;
    bool drawing=false,syncing=false,auto_overlay=false;
    bool removal=false;
    std::vector<int> visible;
    GtkWidget *layers{},*hint{},*remove{},*enabled{},*invert{},*overlay{},*count{},*heading{};
    std::array<GtkWidget*,5> tools{};
    std::array<ColorSlider,7> controls;
    static constexpr const char* names[]={"線性漸層","放射狀漸層","筆刷","仿製","修復"};
    static constexpr const char* help[]={"從效果最強處拖到效果消失處","從中心向外拖出橢圓範圍",
                                        "在相片上塗抹，放開後新增一層","從取樣位置拖到要覆蓋的位置",
                                        "從取樣位置拖到要修復的位置"};
    static constexpr float dd::LocalEdit::*fields[]={&dd::LocalEdit::radius,&dd::LocalEdit::feather,
        &dd::LocalEdit::opacity,&dd::LocalEdit::exposure,&dd::LocalEdit::contrast,
        &dd::LocalEdit::saturation,&dd::LocalEdit::temperature};

    static bool patch(Kind kind) { return kind==Kind::clone || kind==Kind::heal; }
    const dd::LocalEdit& active() const { return selected<0?draft:state.locals[selected]; }
    void repaint() { if (redraw) redraw(); }

    void set_removal(bool mode) {
        if (removal==mode) return;
        cancel();
        removal=mode;
        selected=-1;
        draft={};
        draft.kind=removal?Kind::heal:Kind::linear;
        if (!layers) return;
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(overlay),FALSE);
        rebuild_list();
        sync();
        repaint();
    }

    void rebuild_list() {
        syncing=true;
        visible.clear();
        auto* model=gtk_string_list_new(nullptr);
        gtk_string_list_append(model,removal?"新增移除區域":"新增遮色片");
        for (size_t i=0;i<state.locals.size();++i) {
            const auto& item=state.locals[i];
            if (patch(item.kind)!=removal) continue;
            visible.push_back(int(i));
            auto title=std::to_string(visible.size())+"  ·  "+names[int(item.kind)]+(item.enabled?"":"（停用）");
            gtk_string_list_append(model,title.c_str());
        }
        gtk_drop_down_set_model(GTK_DROP_DOWN(layers),G_LIST_MODEL(model));
        g_object_unref(model);
        syncing=false;
    }

    void refresh(const dd::Edits& e) {
        bool list_changed=e.locals.size()!=state.locals.size();
        if (!list_changed) for (size_t i=0;i<e.locals.size();++i)
            if (e.locals[i].kind!=state.locals[i].kind || e.locals[i].enabled!=state.locals[i].enabled)
                list_changed=true;
        if (drawing && e!=state) drawing=false;
        if (e.locals.size()>state.locals.size() && patch(e.locals.back().kind)==removal)
            selected=int(e.locals.size())-1;
        state=e;
        selected=std::min(selected,int(state.locals.size())-1);
        if (selected>=0 && patch(state.locals[selected].kind)!=removal) selected=-1;
        if (!layers) return;
        if (list_changed) rebuild_list();
        sync();
    }

    void sync() {
        if (!layers) return;
        syncing=true;
        const auto& item=active();
        int k=int(item.kind);
        // Never obscure a finished repair with an automatic mask preview.
        if (auto_overlay && (selected<0 || patch(item.kind))) {
            auto_overlay=false;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(overlay),FALSE);
        }
        auto index=std::find(visible.begin(),visible.end(),selected);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(layers),index==visible.end()?0:guint(index-visible.begin()+1));
        text(heading,removal?"移除":"遮色片");
        for (int i=0;i<5;++i) gtk_widget_set_visible(tools[i],patch(Kind(i))==removal);
        gtk_widget_set_visible(invert,!removal);
        gtk_widget_set_visible(overlay,!removal);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tools[k]),TRUE);
        text(count,std::to_string(state.locals.size())+" / 32");
        text(hint,state.locals.size()>=32?"移除與遮色片總數已滿，請先刪除一項":help[k]);
        gtk_widget_set_sensitive(remove,selected>=0);
        gtk_widget_set_sensitive(enabled,selected>=0);
        gtk_widget_set_sensitive(invert,!patch(item.kind));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(enabled),item.enabled);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(invert),item.invert);
        gtk_widget_set_visible(controls[0].row,item.kind==Kind::brush || patch(item.kind));
        dd::LocalEdit defaults;
        for (int i=0;i<7;++i) {
            float unit=i<3?100.f:1.f;
            controls[i].set((item.*fields[i])*unit,(defaults.*fields[i])*unit);
        }
        syncing=false;
    }

    void choose(int index) {
        drawing=false;
        selected=index;
        sync();
        repaint();
    }

    void modify(dd::LocalEdit value,int index) {
        if (selected<0) { draft=std::move(value); sync(); return; }
        auto e=state;
        e.locals[selected]=std::move(value);
        edit(std::move(e),index<0?-1:500+selected*8+index);
        repaint();
    }

    void erase() {
        if (selected<0) return;
        drawing=false;
        auto e=state;
        e.locals.erase(e.locals.begin()+selected);
        selected=std::min(selected,int(e.locals.size())-1);
        edit(std::move(e),-1);
        repaint();
    }

    GtkWidget* build() {
        auto* page=box(nullptr,7,true);
        gtk_widget_add_css_class(page,"group");
        auto* top=box(page,8);
        heading=label(top,"遮色片","heading");
        count=label(top,"0 / 32","muted",true);
        overlay=button(top,nullptr,"遮色片覆蓋","以紅色顯示遮色片範圍，不會匯出",
            G_CALLBACK(+[](GtkButton*,LocalPanel* p) { p->auto_overlay=false; p->repaint(); }),this,"compact",true);
        auto* group=segments(page);
        gtk_box_set_homogeneous(GTK_BOX(group),FALSE);
        for (int i=0;i<5;++i) {
            auto* b=selector(group,names[i],tools[0],i,G_CALLBACK(+[](GtkToggleButton* b,LocalPanel* p) {
                if (p->syncing || !gtk_toggle_button_get_active(b)) return;
                p->draft={};
                p->draft.kind=Kind(choice(b));
                p->choose(-1);
            }),this);
            tools[i]=b;
            color_selector_keys(b);
            gtk_widget_set_tooltip_text(b,help[i]);
        }
        hint=label(page,help[0],"muted");
        gtk_label_set_wrap(GTK_LABEL(hint),TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(hint),24);
        auto* item=box(page,6);
        const char* start[]={"新增遮色片",nullptr};
        layers=add(item,gtk_drop_down_new_from_strings(start),"color-control",true);
        gtk_accessible_update_property(GTK_ACCESSIBLE(layers),GTK_ACCESSIBLE_PROPERTY_LABEL,"選取遮色片或移除區域",-1);
        g_signal_connect(layers,"notify::selected",G_CALLBACK(+[](GtkDropDown* list,GParamSpec*,LocalPanel* p) {
            auto index=gtk_drop_down_get_selected(list);
            if (p->syncing || index>p->visible.size()) return;
            if (!index) {
                auto k=p->active().kind;
                p->draft={};
                p->draft.kind=k;
            }
            p->choose(index?p->visible[index-1]:-1);
        }),this);
        remove=button(item,"user-trash-symbolic",nullptr,"刪除目前圖層",
            G_CALLBACK(+[](GtkButton*,LocalPanel* p){p->erase();}),this,"flat");
        auto* switches=box(page,6);
        enabled=button(switches,nullptr,"啟用","啟用或停用此圖層",G_CALLBACK(+[](GtkButton* b,LocalPanel* p) {
            if (p->syncing || p->selected<0) return;
            auto value=p->active();
            value.enabled=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b));
            p->modify(std::move(value),-1);
        }),this,"compact",true);
        invert=button(switches,nullptr,"反轉","套用到遮色片之外",G_CALLBACK(+[](GtkButton* b,LocalPanel* p) {
            if (p->syncing) return;
            auto value=p->active();
            value.invert=gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b));
            p->modify(std::move(value),-1);
        }),this,"compact",true);
        label(switches,"每次拖曳新增一層","muted",true);
        const char* title[]={"大小（半徑 %）","羽化 %","不透明度 %","曝光度","對比","飽和度","色溫"};
        const char* style[]={nullptr,nullptr,nullptr,"exposure","contrast","saturation","temperature"};
        for (int i=0;i<7;++i) {
            controls[i].build(page,title[i],i==0?.2:i<3?0:i==3?-5:-100,i==0?50:i==3?5:100,
                              i==0?.1:i==3?.01:1,style[i],[this,i](float v) {
                if (syncing) return;
                auto item=active();
                item.*fields[i]=i<3?v/100.f:v;
                if (i>=3 && auto_overlay) {
                    auto_overlay=false;
                    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(overlay),FALSE);
                }
                modify(std::move(item),i);
            });
        }
        rebuild_list();
        sync();
        return page;
    }

    static bool valid(dd::Point p) { return p.x>=0 && p.x<=1 && p.y>=0 && p.y<=1; }
    bool begin(dd::Point uv,int w,int h) {
        if (w<1 || h<1 || !valid(uv) || state.locals.size()>=32) return false;
        stroke=active();
        stroke.path.clear();
        stroke.a=stroke.b=stroke.source=uv;
        stroke.enabled=true;
        if (stroke.kind==Kind::brush) stroke.path.push_back(uv);
        width=w;
        height=h;
        drawing=true;
        repaint();
        return true;
    }

    void update(dd::Point uv) {
        if (!drawing || !valid(uv)) return;
        if (patch(stroke.kind)) stroke.a=uv;
        else if (stroke.kind==Kind::brush) {
            auto& path=stroke.path;
            const auto prev=path.back();
            if (std::hypot((uv.x-prev.x)*width,(uv.y-prev.y)*height)<.5f) return;
            // Preserve both ends and a continuous stroke at the recipe limit.
            if (path.size()==512) {
                for (size_t i=1;i<=255;++i) path[i]=path[i*2];
                path.resize(256);
                path.push_back(prev);
            }
            path.push_back(uv);
            stroke.b=uv;
        } else stroke.b=uv;
        repaint();
    }

    void end() {
        if (!drawing) return;
        drawing=false;
        auto k=stroke.kind;
        auto p=patch(k)?stroke.source:stroke.b;
        float x=std::abs(stroke.a.x-p.x)*width,y=std::abs(stroke.a.y-p.y)*height;
        if ((k==Kind::radial && (x<.5f || y<.5f)) || (k!=Kind::brush && std::hypot(x,y)<1)) {
            repaint();
            return;
        }
        auto e=state;
        selected=int(e.locals.size());
        if (overlay && !patch(k) && !stroke.exposure && !stroke.contrast &&
            !stroke.temperature && !stroke.saturation && !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(overlay))) {
            auto_overlay=true;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(overlay),TRUE);
        }
        e.locals.push_back(std::move(stroke));
        edit(std::move(e),-1);
        selected=std::min(selected,int(state.locals.size())-1);
        repaint();
    }

    void cancel() {
        if (!drawing) return;
        drawing=false;
        repaint();
    }

    void draw(cairo_t* cr,const Session& s,const View& v) const {
        if (!drawing && (selected<0 || !overlay || !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(overlay)))) return;
        if (v.cropping || v.width<=0 || v.height<=0 || !s.original.width || !s.original.height) return;
        const auto& item=drawing?stroke:active();
        if (!item.enabled) return;
        const auto& src=s.original;
        const auto& g=s.edits.geometry;
        auto size=dd::output_size(src,g);
        double ow=v.zoom?v.after.width:size.width,oh=v.zoom?v.after.height:size.height;
        if (ow<1 || oh<1) return;

        // Use the renderer's transforms even with lens correction active.
        auto screen=[&](dd::Point p) {
            auto [x,y]=dd::output_xy(src,g,p.x*src.width-.5,p.y*src.height-.5);
            return std::array<double,2>{v.width*(x+.5-v.origin_x)/ow,v.height*(y+.5-v.origin_y)/oh};
        };
        dd::local::Mask mask(item,src.width,src.height);
        mask.index_stroke();
        const double scale=std::min(1.,384./std::max(v.width,v.height));
        int nx=std::max(1,int(std::ceil(v.width*scale))),ny=std::max(1,int(std::ceil(v.height*scale)));
        auto* alpha=cairo_image_surface_create(CAIRO_FORMAT_A8,nx,ny);
        if (cairo_surface_status(alpha)!=CAIRO_STATUS_SUCCESS) { cairo_surface_destroy(alpha); return; }
        auto* data=cairo_image_surface_get_data(alpha);
        for (int j=0;j<ny;++j) {
            auto* row=data+j*cairo_image_surface_get_stride(alpha);
            double y=v.origin_y+(j+.5)/ny*oh-.5;
            for (int i=0;i<nx;++i) {
                double x=v.origin_x+(i+.5)/nx*ow-.5;
                auto [sx,sy]=dd::source_xy(src,g,x,y);
                dd::Point uv{float((sx+.5)/src.width),float((sy+.5)/src.height)};
                auto weight=mask.weight(uv);
                if (patch(item.kind)) {
                    dd::Point sample{uv.x+item.source.x-item.a.x,uv.y+item.source.y-item.a.y};
                    if (!valid(sample)) weight=0;
                }
                row[i]=static_cast<unsigned char>(weight*132+.5f);
            }
        }
        cairo_surface_mark_dirty(alpha);
        cairo_save(cr);
        cairo_translate(cr,v.left,v.top);
        if (v.compare) cairo_rectangle(cr,v.split*v.width,0,(1-v.split)*v.width,v.height);
        else cairo_rectangle(cr,0,0,v.width,v.height);
        cairo_clip(cr);
        cairo_save(cr);
        cairo_scale(cr,v.width/nx,v.height/ny);
        cairo_set_source_rgb(cr,1,.14,.24);
        cairo_mask_surface(cr,alpha,0,0);
        cairo_restore(cr);
        cairo_surface_destroy(alpha);

        auto [ax,ay]=screen(item.a);
        auto [bx,by]=screen(patch(item.kind)?item.source:item.b);
        if (item.kind==Kind::brush) {
            if (!drawing) { cairo_restore(cr); return; }
            ax=bx; ay=by;
        } else {
            cairo_move_to(cr,ax,ay); cairo_line_to(cr,bx,by);
            cairo_new_sub_path(cr); cairo_arc(cr,bx,by,4,0,2*G_PI);
        }
        const double r=item.radius*std::min(src.width,src.height)*v.width/ow;
        if (patch(item.kind)) {
            cairo_new_sub_path(cr); cairo_arc(cr,bx,by,r,0,2*G_PI);
        }
        cairo_new_sub_path(cr);
        cairo_arc(cr,ax,ay,(patch(item.kind)||item.kind==Kind::brush)?std::max(1.,r):5.,0,2*G_PI);
        cairo_set_source_rgba(cr,0,0,0,.8); cairo_set_line_width(cr,3); cairo_stroke_preserve(cr);
        cairo_set_source_rgb(cr,1,1,1); cairo_set_line_width(cr,1.2); cairo_stroke(cr);
        cairo_restore(cr);
    }
};
