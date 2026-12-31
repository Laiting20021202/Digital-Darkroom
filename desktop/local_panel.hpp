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
    const dd::Image* sampling=nullptr;
    using Part=dd::MaskPart;
    size_t component=0;
    int operation=0; // new stroke, add, subtract, erase
    enum class Motion { paint, move, resize, source } motion=Motion::paint;
    dd::Point start{};
    bool append=false;
    float hit_radius=6;
    GtkWidget *operations{},*components{},*component_row{},*rename{},*color{},*pins{},*overlay_mode{},*overlay_color{},*range_row{};
    ColorSlider intensity;
    double alpha=.52;
    std::vector<int> visible;
    GtkWidget *layers{},*hint{},*remove{},*enabled{},*invert{},*overlay{},*count{},*heading{};
    std::array<GtkWidget*,7> tools{};
    std::array<ColorSlider,24> controls;
    static constexpr const char* names[]={"線性漸層","放射狀漸層","筆刷","仿製","修復","顏色範圍","明度範圍"};
    static constexpr const char* help[]={"拖曳建立漸層，拖動兩端可移動或調整範圍","從中心向外拖出橢圓，拖動中心或外框調整",
        "可連續塗抹。選「橡皮擦」擦除，復原只退一筆。","先塗目標，再拖曳虛線圈的取樣位置",
        "先刷瑕疵，再調整虛線圈取樣及羽化","點選相片顏色，再調整範圍與羽化","點選相片明暗，再調整範圍與羽化"};
    using Layer=dd::LocalEdit;
    static constexpr float Layer::*fields[]={&Layer::radius,&Layer::feather,&Layer::opacity,&Layer::exposure,
        &Layer::contrast,&Layer::saturation,&Layer::temperature,&Layer::highlights,&Layer::shadows,&Layer::whites,&Layer::blacks,
        &Layer::tint,&Layer::hue,&Layer::texture,&Layer::clarity,&Layer::dehaze,&Layer::sharpness,&Layer::noise,&Layer::moire,
        &Layer::fringe,&Layer::color_amount,&Layer::flow,&Layer::range,&Layer::angle};

    static bool shape_control(int index) { return index<2 || index>=21; }
    template<class T>
    static auto& shape_value(T& p,int i) {
        if(i==0) return p.radius;
        if(i==1) return p.feather;
        if(i==21) return p.flow;
        if(i==22) return p.range;
        return p.angle;
    }
    static float units(int i) { return i<3 || i==21 || i==22 ? 100.f:1.f; }
    template<class L>
    auto& part(L& item) const {
        if(component && component<=item.parts.size()) return item.parts[component-1];
        using P=std::conditional_t<std::is_const_v<L>,const Part,Part>;
        return static_cast<P&>(item);
    }
    void reset_selection() {
        drawing=false; selected=-1;
        component=0; operation=0;
        draft={}; draft.kind=removal?Kind::heal:Kind::linear;
        if(layers) { rebuild_list(); sync(); repaint(); }
    }

    static bool patch(Kind kind) { return kind==Kind::clone || kind==Kind::heal; }
    const dd::LocalEdit& active() const { return selected<0?draft:state.locals[selected]; }
    void repaint() { if (redraw) redraw(); }

    void set_removal(bool mode) {
        if (removal==mode) return;
        cancel();
        removal=mode;
        if (overlay) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(overlay),FALSE);
        reset_selection();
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
            std::string title=item.name.empty()?names[int(item.kind)]:item.name;
            if(g_utf8_strlen(title.c_str(),-1)>10) {
                title.resize(g_utf8_offset_to_pointer(title.c_str(),10)-title.c_str());
                title+="…";
            }
            title=std::to_string(visible.size())+"  ·  "+title+(item.enabled?"":"（停用）");
            gtk_string_list_append(model,title.c_str());
        }
        gtk_drop_down_set_model(GTK_DROP_DOWN(layers),G_LIST_MODEL(model));
        g_object_unref(model);
        syncing=false;
    }

    void refresh(const dd::Edits& e) {
        bool list_changed=e.locals.size()!=state.locals.size();
        if (!list_changed) for (size_t i=0;i<e.locals.size();++i)
            if (e.locals[i].kind!=state.locals[i].kind || e.locals[i].enabled!=state.locals[i].enabled || e.locals[i].name!=state.locals[i].name)
                list_changed=true;
        if (drawing && e!=state) drawing=false;
        if (e.locals.size()>state.locals.size() && patch(e.locals.back().kind)==removal) {
            selected=int(e.locals.size())-1;
            component=0; operation=0;
        }
        state=e;
        selected=std::min(selected,int(state.locals.size())-1);
        if (selected>=0 && patch(state.locals[selected].kind)!=removal) selected=-1;
        if(selected<0) operation=0;
        component=std::min(component,active().parts.size());
        if (!layers) return;
        if (list_changed) rebuild_list();
        sync();
    }

    void sync() {
        if (!layers) return;
        syncing=true;
        const auto& item=active();
        const auto& shape=operation?static_cast<const Part&>(draft):part(item);
        int k=int(shape.kind);
        // Never obscure a finished repair with an automatic mask preview.
        if (auto_overlay && (selected<0 || patch(item.kind))) {
            auto_overlay=false;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(overlay),FALSE);
        }
        auto index=std::find(visible.begin(),visible.end(),selected);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(layers),index==visible.end()?0:guint(index-visible.begin()+1));
        text(heading,removal?"移除":"遮色片");
        for (int i=0;i<7;++i) gtk_widget_set_visible(tools[i],patch(Kind(i))==removal);
        gtk_widget_set_visible(range_row,!removal);
        gtk_widget_set_visible(operations,!removal && selected>=0);
        gtk_drop_down_set_selected(GTK_DROP_DOWN(operations),operation);
        gtk_widget_set_visible(component_row,!removal && selected>=0 && !item.parts.empty());
        if(!item.parts.empty()) {
            auto* model=gtk_string_list_new(nullptr);
            gtk_string_list_append(model,names[int(item.kind)]);
            for(size_t i=0;i<item.parts.size();++i) {
                const auto& next=item.parts[i];
                auto label=std::to_string(i+2)+(next.subtract?" − ":" ＋ ")+names[int(next.kind)];
                gtk_string_list_append(model,label.c_str());
            }
            gtk_drop_down_set_model(GTK_DROP_DOWN(components),G_LIST_MODEL(model));
            g_object_unref(model);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(components),component);
        }
        gtk_widget_set_sensitive(rename,selected>=0);
        if(!gtk_widget_has_focus(rename)) gtk_editable_set_text(GTK_EDITABLE(rename),item.name.c_str());
        GdkRGBA shade{item.color[0],item.color[1],item.color[2],1};
        gtk_color_chooser_set_rgba(GTK_COLOR_CHOOSER(color),&shade);
        gtk_widget_set_visible(invert,!removal);
        gtk_widget_set_visible(overlay,!removal);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(tools[k]),TRUE);
        text(count,std::to_string(state.locals.size())+" / 32");
        text(hint,(operation || (selected>=0 && k==2)) && item.parts.size()>=Layer::part_limit?"元件已滿，請新增遮色片":
            state.locals.size()>=32 && selected<0?"移除與遮色片總數已滿，請先刪除一項":help[k]);
        gtk_widget_set_sensitive(remove,selected>=0);
        gtk_widget_set_sensitive(enabled,selected>=0);
        gtk_widget_set_sensitive(invert,!patch(item.kind));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(enabled),item.enabled);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(invert),item.invert);
        gtk_widget_set_visible(controls[0].row,shape.kind==Kind::brush || removal);
        gtk_widget_set_visible(controls[21].row,shape.kind==Kind::brush);
        gtk_widget_set_visible(controls[22].row,dd::local::range_tool(shape.kind));
        gtk_widget_set_visible(controls[23].row,shape.kind==Kind::radial || shape.kind==Kind::linear);
        dd::LocalEdit defaults;
        for (int i=0;i<int(controls.size());++i) {
            float value=shape_control(i)?shape_value(shape,i):item.*fields[i];
            controls[i].set(value*units(i),(defaults.*fields[i])*units(i));
        }
        syncing=false;
    }

    void choose(int index) {
        drawing=false;
        selected=index; component=0; operation=0;
        sync();
        repaint();
    }

    void modify(dd::LocalEdit value,int index) {
        if (selected<0) { draft=std::move(value); sync(); return; }
        auto e=state;
        e.locals[selected]=std::move(value);
        edit(std::move(e),index<0?-1:5000+selected*32+index);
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
        overlay=button(top,nullptr,"遮色片覆蓋","以選定顏色顯示遮色片範圍，不會匯出",
            G_CALLBACK(+[](GtkButton*,LocalPanel* p) { p->auto_overlay=false; p->repaint(); }),this,"compact",true);
        auto* group=segments(page);
        gtk_box_set_homogeneous(GTK_BOX(group),FALSE);
        range_row=segments(page);
        for (int i=0;i<7;++i) {
            auto* b=selector(i<5?group:range_row,names[i],tools[0],i,G_CALLBACK(+[](GtkToggleButton* b,LocalPanel* p) {
                if (p->syncing || !gtk_toggle_button_get_active(b)) return;
                auto kind=Kind(choice(b));
                if(p->operation) {
                    if(p->operation==3 && kind!=Kind::brush) p->operation=2;
                    p->draft.kind=kind;
                    p->sync();
                } else {
                    if(p->selected>=0) p->draft={};
                    p->draft.kind=kind;
                    p->choose(-1);
                }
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
        pins=button(switches,nullptr,"圖釘","顯示或隱藏工具位置",G_CALLBACK(+[](GtkButton*,LocalPanel* p){
            p->repaint();
        }),this,"compact",true);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(pins),TRUE);
        const char* ops[]={"編輯所選元件","新增至","減去","橡皮擦",nullptr};
        operations=add(page,gtk_drop_down_new_from_strings(ops),"color-control");
        gtk_accessible_update_property(GTK_ACCESSIBLE(operations),GTK_ACCESSIBLE_PROPERTY_LABEL,"遮色片作業",-1);
        g_signal_connect(operations,"notify::selected",G_CALLBACK(+[](GtkDropDown* w,GParamSpec*,LocalPanel* p){
            if(p->syncing) return;
            p->operation=int(gtk_drop_down_get_selected(w));
            p->draft={};
            p->draft.kind=Kind::brush;
            if(p->operation) {
                const auto& source=p->part(p->active());
                p->draft.radius=source.radius;
                p->draft.flow=source.flow;
                p->draft.feather=source.feather;
            }
            p->sync();
        }),this);
        component_row=box(page,5);
        components=add(component_row,gtk_drop_down_new(nullptr,nullptr),"color-control",true);
        gtk_accessible_update_property(GTK_ACCESSIBLE(components),GTK_ACCESSIBLE_PROPERTY_LABEL,"選取遮色片元件",-1);
        g_signal_connect(components,"notify::selected",G_CALLBACK(+[](GtkDropDown* w,GParamSpec*,LocalPanel* p){
            size_t n=gtk_drop_down_get_selected(w);
            if(p->syncing || n>p->active().parts.size()) return;
            p->operation=0;
            p->component=n;
            p->sync();
            p->repaint();
        }),this);
        button(component_row,"edit-delete-symbolic",nullptr,"刪除所選元件",G_CALLBACK(+[](GtkButton*,LocalPanel* p){
            auto item=p->active();
            if(item.parts.empty()) return;
            if(!p->component) {
                static_cast<Part&>(item)=item.parts[0];
                item.subtract=false;
            }
            item.parts.erase(item.parts.begin()+(p->component?p->component-1:0));
            p->component=0; p->operation=0;
            p->modify(std::move(item),-1);
        }),this,"flat");
        auto* line=box(page,4);
        rename=add(line,gtk_entry_new(),nullptr,true);
        gtk_editable_set_width_chars(GTK_EDITABLE(rename),10);
        gtk_entry_set_max_length(GTK_ENTRY(rename),24);
        gtk_entry_set_placeholder_text(GTK_ENTRY(rename),"遮色片或移除區域名稱");
        g_signal_connect(rename,"activate",G_CALLBACK(+[](GtkEntry*,LocalPanel* p){p->set_name();}),this);
        button(line,nullptr,"重新命名","重新命名所選項目",G_CALLBACK(+[](GtkButton*,LocalPanel* p){p->set_name();}),this,"compact");
        auto* overlay_options=box(page,4);
        const char* modes[]={"顏色覆蓋","黑底白色","白底黑色",nullptr};
        overlay_mode=add(overlay_options,gtk_drop_down_new_from_strings(modes),"color-control",true);
        gtk_accessible_update_property(GTK_ACCESSIBLE(overlay_mode),GTK_ACCESSIBLE_PROPERTY_LABEL,"遮色片覆蓋模式",-1);
        g_signal_connect(overlay_mode,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,LocalPanel* p){p->repaint();}),this);
        GdkRGBA red{1,.14f,.24f,1};
        overlay_color=add(overlay_options,gtk_color_button_new_with_rgba(&red));
        gtk_widget_set_tooltip_text(overlay_color,"遮色片覆蓋顏色");
        g_signal_connect(overlay_color,"color-set",G_CALLBACK(+[](GtkColorButton*,LocalPanel* p){p->repaint();}),this);
        intensity.build(page,"覆蓋不透明度",0,100,1,nullptr,[this](float v){
            alpha=v*.01;
            intensity.set(v,52);
            repaint();
        });
        intensity.set(52,52);
        auto show_overlay=G_CALLBACK(+[](GtkToggleButton* b,GtkWidget* w){
            gtk_widget_set_visible(w,gtk_toggle_button_get_active(b));
        });
        for(auto* w:{overlay_options,intensity.row}) {
            gtk_widget_set_visible(w,FALSE);
            g_signal_connect(overlay,"toggled",show_overlay,w);
        }
        const char* title[]={"大小（半徑 %）","羽化 %","不透明度 %","曝光度","對比","飽和度","色溫","亮部","陰影",
            "白色","黑色","色調","色相 °","紋理","清晰度","去朦朧","銳利度","雜訊","摩爾紋","修飾外緣","顏色總量","流量","範圍","旋轉 °"};
        const char* style[]={nullptr,nullptr,nullptr,"exposure","contrast","saturation","temperature","highlights","shadows","whites","blacks","tint","spectrum"};
        for (int i:{0,1,21,22,23,2,3,4,7,8,9,10,6,11,5,12,20,13,14,15,16,17,18,19}) {
            if(i==3 || i==6 || i==13 || i==16 || i==18)
                label(page,i==3?"光線":i==6?"顏色":i==13?"效果":i==16?"細節":"光學","heading");
            if(i==20) {
                auto* row=box(page,6);
                label(row,"顏色","caption",true);
                color=add(row,gtk_color_button_new());
                gtk_widget_set_tooltip_text(color,"選取局部顏色");
                g_signal_connect(color,"color-set",G_CALLBACK(+[](GtkColorButton* b,LocalPanel* p){
                    GdkRGBA c;
                    gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(b),&c);
                    auto m=p->active();
                    m.color=(std::array{c.red,c.green,c.blue});
                    if(!m.color_amount) m.color_amount=20;
                    p->modify(std::move(m),-1);
                }),this);
            }
            double hi=i==0?50:i==3?5:i==12 || i==23?180:100;
            double lo=i==0?.2:i==22?.1:i<3 || (i>=17 && i<=21)?0:-hi;
            controls[i].build(page,title[i],lo,hi,i==0 || i==22?.1:i==3?.01:1,
                              i<int(std::size(style))?style[i]:nullptr,[this,i](float v) {
                if (syncing) return;
                auto item=active();
                if(shape_control(i)) {
                    if(operation) {
                        shape_value(draft,i)=v/units(i);
                        sync();
                        return;
                    }
                    shape_value(part(item),i)=v/units(i);
                } else item.*fields[i]=v/units(i);
                if (!shape_control(i) && i!=2 && auto_overlay) {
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

    void set_name() {
        if(selected<0) return;
        auto item=active();
        item.name=gtk_editable_get_text(GTK_EDITABLE(rename));
        modify(std::move(item),-1);
    }

    static bool valid(dd::Point p) { return p.x>=0 && p.x<=1 && p.y>=0 && p.y<=1; }
    std::array<float,3> reference(dd::Point p) const {
        if(!sampling || !sampling->width || !sampling->height || sampling->rgb.empty()) return {};
        int x=std::clamp(int(p.x*sampling->width),0,sampling->width-1);
        int y=std::clamp(int(p.y*sampling->height),0,sampling->height-1);
        const auto* rgb=sampling->rgb.data()+3*(y*sampling->width+x);
        return {rgb[0],rgb[1],rgb[2]};
    }

    // Compare the neighborhoods of candidate sources, with all stroke vertices
    // in bounds. The suggested source can be repositioned after the stroke.
    dd::Point suggest(const Part& target) const {
        float radius=target.radius*std::min(width,height);
        dd::Point best=target.a;
        float score=1.e20f;
        constexpr dd::Point directions[]={{1,0},{-1,0},{0,1},{0,-1},{.707f,.707f},{-.707f,.707f},{-.707f,-.707f},{.707f,-.707f}};
        for(float step:{2.4f,3.8f,6.f,1.2f,.6f}) for(auto axis:directions) {
            dd::Point delta{step*radius*axis.x/width,step*radius*axis.y/height};
            auto offset=[&](dd::Point p){return dd::Point{p.x+delta.x,p.y+delta.y};};
            if(!valid(offset(target.a)) || !std::all_of(target.path.begin(),target.path.end(),[&](dd::Point p){return valid(offset(p));})) continue;
            float error=step<2?4.f:step*.0001f;
            for(auto side:directions) {
                dd::Point p{target.a.x+side.x*radius*1.1f/width,target.a.y+side.y*radius*1.1f/height};
                if(!valid(p)) continue;
                if(!valid(offset(p))) {error+=1;continue;}
                auto src=reference(offset(p)),dst=reference(p);
                for(int c=0;c<3;++c) error+=std::abs(src[c]-dst[c]);
            }
            if(error<score) {score=error; best=offset(target.a);}
        }
        return best;
    }

    // Control points are stored before rotation, but hit tested in the same
    // upright coordinates as the painted shape.
    static dd::Point endpoint(const Part& p,int w,int h) {
        if(patch(p.kind)) return p.source;
        float angle=p.angle*.01745329252f;
        float dx=(p.b.x-p.a.x)*w,dy=(p.b.y-p.a.y)*h;
        return {p.a.x+(dx*std::cos(angle)-dy*std::sin(angle))/w,
                p.a.y+(dx*std::sin(angle)+dy*std::cos(angle))/h};
    }
    Part& current_stroke() { return append?stroke.parts.back():motion==Motion::paint?static_cast<Part&>(stroke):part(stroke); }

    bool begin(dd::Point uv,int w,int h) {
        if (w<1 || h<1 || !valid(uv)) return false;
        width=w; height=h;
        auto hit=[&](dd::Point p){return std::hypot((uv.x-p.x)*w,(uv.y-p.y)*h)<=hit_radius;};
        motion=Motion::paint;
        start=uv;
        const auto& shape=operation?static_cast<const Part&>(draft):part(active());
        if(selected>=0 && !operation && shape.kind!=Kind::brush &&
           (!pins || gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pins)))) {
            if(hit(shape.a)) motion=Motion::move;
            else if(!dd::local::range_tool(shape.kind) && hit(endpoint(shape,w,h)))
                motion=patch(shape.kind)?Motion::source:Motion::resize;
        }
        append=motion==Motion::paint && selected>=0 && !removal && (operation || shape.kind==Kind::brush);
        if(append && active().parts.size()>=Layer::part_limit) return false;
        if(!append && motion==Motion::paint && state.locals.size()>=32) return false;
        stroke=active();
        if(motion==Motion::paint) {
            if(append) {
                stroke.parts.push_back(shape);
                stroke.parts.back().subtract=operation ? operation>=2 : shape.subtract;
            } else if(selected>=0) {
                stroke.parts.clear();
                stroke.name.clear();
                static_cast<Part&>(stroke)=shape;
                stroke.subtract=false;
            }
            auto& part=current_stroke();
            part.path.clear();
            part.a=part.b=part.source=uv;
            stroke.enabled=true;
            if (part.kind==Kind::brush || patch(part.kind)) part.path.push_back(uv);
            if (dd::local::range_tool(part.kind)) part.sample=reference(uv);
        }
        drawing=true;
        repaint();
        return true;
    }

    void update(dd::Point uv) {
        if (!drawing || !valid(uv)) return;
        auto& p=current_stroke();
        if(motion==Motion::move) {
            const auto& before=part(active());
            dd::Point d{uv.x-start.x,uv.y-start.y};
            auto shift=[&](dd::Point v){return dd::Point{v.x+d.x,v.y+d.y};};
            if(!valid(shift(before.a)) || !valid(shift(before.b))) return;
            for(auto v:before.path) if(!valid(shift(v))) return;
            p.a=shift(before.a); p.b=shift(before.b);
            for(size_t i=0;i<p.path.size();++i) p.path[i]=shift(before.path[i]);
            if(dd::local::range_tool(p.kind)) p.sample=reference(p.a);
        } else if(motion==Motion::source) p.source=uv;
        else if(motion==Motion::resize) {
            auto test=p;
            test.b=uv;
            test.angle=-p.angle;
            auto b=endpoint(test,width,height);
            if(valid(b)) p.b=b;
        } else if(dd::local::range_tool(p.kind)) {
            p.a=p.b=uv;
            p.sample=reference(uv);
        } else if (p.kind==Kind::brush || patch(p.kind)) {
            auto& path=p.path;
            const auto prev=path.back();
            if (std::hypot((uv.x-prev.x)*width,(uv.y-prev.y)*height)<.5f) return;
            if (path.size()==512) {
                for (size_t i=1;i<=255;++i) path[i]=path[i*2];
                path.resize(256);
                path.push_back(prev);
            }
            path.push_back(uv);
            p.b=uv;
        } else p.b=uv;
        repaint();
    }

    void end() {
        if (!drawing) return;
        drawing=false;
        auto& p=current_stroke();
        float x=std::abs(p.a.x-p.b.x)*width,y=std::abs(p.a.y-p.b.y)*height;
        if((p.kind==Kind::radial && (x<.5f || y<.5f)) ||
           (p.kind==Kind::linear && std::hypot(x,y)<1)) {repaint(); return;}
        if(motion==Motion::paint && patch(p.kind)) p.source=suggest(p);
        auto e=state;
        if (overlay && !patch(p.kind) && !stroke.exposure && !stroke.contrast &&
            !stroke.temperature && !stroke.saturation && !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(overlay))) {
            auto_overlay=true;
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(overlay),TRUE);
        }
        if(append || motion!=Motion::paint) {
            if(append) component=stroke.parts.size();
            e.locals[selected]=std::move(stroke);
        } else {
            e.locals.push_back(std::move(stroke));
            component=0;
        }
        if(operation!=3) operation=0;
        if(e!=state) edit(std::move(e),-1);
        repaint();
    }

    void cancel() {
        if (!drawing) return;
        drawing=false;
        repaint();
    }

    void draw(cairo_t* cr,const Session& s,const View& v) {
        if (!drawing && selected<0) return;
        if (v.cropping || v.width<=0 || v.height<=0 || !s.original.width || !s.original.height) return;
        const auto& item=drawing?stroke:active();
        if (!item.enabled) return;
        const auto& src=s.original;
        const auto& g=s.edits.geometry;
        auto size=dd::output_size(src,g);
        double ow=v.zoom?v.after.width:size.width,oh=v.zoom?v.after.height:size.height;
        if (ow<1 || oh<1) return;
        hit_radius=float(8*ow/v.width);
        auto screen=[&](dd::Point p) {
            auto [x,y]=dd::output_xy(src,g,p.x*src.width-.5,p.y*src.height-.5);
            return std::array<double,2>{v.width*(x+.5-v.origin_x)/ow,v.height*(y+.5-v.origin_y)/oh};
        };
        cairo_save(cr);
        cairo_translate(cr,v.left,v.top);
        if (v.compare) cairo_rectangle(cr,v.split*v.width,0,(1-v.split)*v.width,v.height);
        else cairo_rectangle(cr,0,0,v.width,v.height);
        cairo_clip(cr);
        if (drawing || gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(overlay))) {
            dd::local::Mask mask(item,src.width,src.height);
            mask.index_stroke();
            const double scale=std::min(1.,384./std::max(v.width,v.height));
            int nx=std::max(1,int(std::ceil(v.width*scale))),ny=std::max(1,int(std::ceil(v.height*scale)));
            auto* surface=cairo_image_surface_create(CAIRO_FORMAT_A8,nx,ny);
            if (cairo_surface_status(surface)!=CAIRO_STATUS_SUCCESS) {
                cairo_surface_destroy(surface); cairo_restore(cr); return;
            }
            auto* data=cairo_image_surface_get_data(surface);
            for (int j=0;j<ny;++j) {
                auto* row=data+j*cairo_image_surface_get_stride(surface);
                double y=v.origin_y+(j+.5)/ny*oh-.5;
                for (int i=0;i<nx;++i) {
                    double x=v.origin_x+(i+.5)/nx*ow-.5;
                    auto [sx,sy]=dd::source_xy(src,g,x,y);
                    dd::Point uv{float((sx+.5)/src.width),float((sy+.5)/src.height)};
                    auto weight=mask.weight(uv,mask.needs_sample?reference(uv):std::array<float,3>{});
                    row[i]=static_cast<unsigned char>(std::clamp(weight,0.f,1.f)*255+.5f);
                }
            }
            cairo_surface_mark_dirty(surface);
            cairo_save(cr);
            cairo_scale(cr,v.width/nx,v.height/ny);
            GdkRGBA rgb;
            gtk_color_chooser_get_rgba(GTK_COLOR_CHOOSER(overlay_color),&rgb);
            int mode=removal?0:gtk_drop_down_get_selected(GTK_DROP_DOWN(overlay_mode));
            if(mode) {
                double back=mode==1?0.:1.;
                cairo_set_source_rgb(cr,back,back,back);
                cairo_paint(cr);
                cairo_set_source_rgb(cr,1-back,1-back,1-back);
            } else cairo_set_source_rgba(cr,rgb.red,rgb.green,rgb.blue,alpha);
            cairo_mask_surface(cr,surface,0,0);
            cairo_restore(cr);
            cairo_surface_destroy(surface);
        }
        if(!drawing && !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(pins))) { cairo_restore(cr); return; }
        const auto& p=drawing?current_stroke():part(item);
        auto [ax,ay]=screen(p.a);
        auto [bx,by]=screen(endpoint(p,src.width,src.height));
        auto outline=[&] {
            cairo_set_source_rgba(cr,0,0,0,.8); cairo_set_line_width(cr,3); cairo_stroke_preserve(cr);
            cairo_set_source_rgb(cr,1,1,1); cairo_set_line_width(cr,1.2); cairo_stroke(cr);
        };
        const double r=std::max(1.,p.radius*std::min(src.width,src.height)*v.width/ow);
        if(patch(p.kind)) {
            if(!drawing || motion!=Motion::paint) {
                cairo_move_to(cr,ax,ay); cairo_line_to(cr,bx,by);
                outline();
                double dash[]={5,4};
                cairo_set_dash(cr,dash,2,0);
                cairo_arc(cr,bx,by,r,0,2*G_PI);
                outline();
                cairo_set_dash(cr,nullptr,0,0);
                cairo_arc(cr,bx,by,4,0,2*G_PI);
                outline();
            }
            cairo_arc(cr,ax,ay,r,0,2*G_PI);
            outline();
        } else if(p.kind==Kind::brush) {
            if(drawing) { cairo_arc(cr,bx,by,r,0,2*G_PI); outline(); }
            cairo_restore(cr); return;
        } else if(!dd::local::range_tool(p.kind)) {
            cairo_move_to(cr,ax,ay); cairo_line_to(cr,bx,by);
            cairo_new_sub_path(cr); cairo_arc(cr,bx,by,4,0,2*G_PI);
            outline();
        }
        cairo_arc(cr,ax,ay,5,0,2*G_PI);
        outline();
        cairo_restore(cr);
    }
};
