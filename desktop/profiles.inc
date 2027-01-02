static constexpr int current_process=11;
GtkWidget *profile_choice{}, *profile_page{}, *camera_status{}, *recover{}, *raw_base{}, *raw_modes{}, *save_default{}, *profile_fav{};
int profile_return=0;
static constexpr const char* rendering_names[]={"標準顯色","中性校正","機內顯色"};
std::array<GtkWidget*,3> renderings{};
ColorSlider look_amount;
GtkWidget *print_section{}, *print_toggle{}, *print_expand{}, *print_controls{}, *print_stock{}, *print_paper{};
struct PrintControl {
    const char* name;
    float dd::Edits::*field;
    double low,high,step;
};
static constexpr PrintControl print_fields[]{
    {"底片曝光（EV）",&dd::Edits::film_ev,-2,2,.05},
    {"相紙曝光（EV）",&dd::Edits::paper_ev,-1,1,.05},
    {"顆粒",&dd::Edits::film_grain,0,100,1},
    {"光暈",&dd::Edits::film_halo,0,100,1}
};
std::array<ColorSlider,std::size(print_fields)> print_sliders;

static bool reprepare(const dd::Edits& a,const dd::Edits& b) {
    return a.v3!=b.v3 || a.process!=b.process || a.recover!=b.recover;
}
bool transition(const dd::Edits& to,dd::Image* recovered=nullptr) {
    if(!reprepare(photo.edits,to)) return true;
    stop_preview();
    try {
        // Recovery changes the pixels but not the user's camera defaults.
        if(photo.original.raw && photo.original.camera.valid && to.process>=11 &&
           to.process==photo.edits.process && to.v3==photo.edits.v3)
            photo.small=recovered?std::move(*recovered):dd::raw_preview(photo.original,1600,to.v3,to.recover);
        else prepare_preview(photo,to);
    }
    catch(const std::exception& x) { notify(x.what(),true); redraw(); return false; }
    return true;
}
#include "film_profiles.inc"

void build_print_controls(GtkWidget* page) {
    print_section=box(page,6,true);
    auto* head=box(print_section,4);
    print_toggle=add(head,gtk_check_button_new_with_label("Film Print · 底片沖印"),nullptr,true);
    print_expand=add(head,gtk_toggle_button_new_with_label("展開"),"compact");
    for(auto* b:{print_toggle,print_expand}) gtk_widget_set_size_request(b,-1,44);
    print_controls=box(print_section,6,true);
    gtk_widget_set_visible(print_controls,FALSE);
    g_signal_connect(print_expand,"toggled",G_CALLBACK(+[](GtkToggleButton* b,Editor* e) {
        bool expanded=gtk_toggle_button_get_active(b);
        gtk_widget_set_visible(e->print_controls,expanded);
        gtk_button_set_label(GTK_BUTTON(b),expanded?"收合":"展開");
    }),this);
    g_signal_connect(print_toggle,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Editor* e) {
        bool on=gtk_check_button_get_active(b);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->print_expand),on);
        if(e->updating || e->photo.edits.process<11) return;
        auto edits=e->photo.edits; edits.film_print=on; e->edit(edits);
    }),this);
    auto menu=[&](const char* title,const char** items) {
        auto* row=box(print_controls,6);
        label(row,title,"caption",true);
        auto* menu=add(row,gtk_drop_down_new_from_strings(items),"color-control");
        gtk_widget_set_size_request(menu,-1,44);
        gtk_accessible_update_property(GTK_ACCESSIBLE(menu),GTK_ACCESSIBLE_PROPERTY_LABEL,title,-1);
        g_signal_connect(menu,"notify::selected",G_CALLBACK(+[](GtkDropDown* d,GParamSpec*,Editor* e) {
            if(e->updating || !e->photo.edits.film_print) return;
            auto edits=e->photo.edits;
            auto index=gtk_drop_down_get_selected(d);
            if(index>1) return;
            (GTK_WIDGET(d)==e->print_stock?edits.film_stock:edits.film_paper)=int(index);
            e->edit(edits);
        }),this);
        return menu;
    };
    const char* stock[]={"柔和日光","暖色日光",nullptr};
    const char* paper[]={"柔調","高反差",nullptr};
    print_stock=menu("負片調性",stock);
    print_paper=menu("相紙",paper);
    for(size_t i=0;i<print_sliders.size();++i) {
        const auto& c=print_fields[i];
        print_sliders[i].build(print_controls,c.name,c.low,c.high,c.step,nullptr,[this,i](float v) {
            if(!photo.edits.film_print) return;
            auto edits=photo.edits; edits.*print_fields[i].field=v;
            edit(edits,902+int(i));
        });
    }
    Presets::note(print_controls,"相紙曝光越多，印出的照片越暗。可搭配描述檔，或選「中性」單獨試印。");
}

void profiles(GtkWidget* parent,GtkWidget* light) {
    profile_page=box(nullptr,0,true);
    auto* head=box(profile_page,5,true);
    gtk_widget_add_css_class(head,"film-head");
    gtk_widget_set_margin_start(head,12);gtk_widget_set_margin_end(head,12);
    gtk_widget_set_margin_top(head,8);
    auto* title=box(head,5);
    label(title,"底片描述檔","film-title",true);
    profile_reset=button(title,nullptr,"移除底片","移除底片與沖印，保留基本調整",G_CALLBACK(+[](GtkButton*,Editor* e){
        auto base=e->photo.edits;
        remove_film(base);
        e->edit(base);
    }),this,"compact");
    profile_done=button(title,nullptr,"完成","返回基本調整",G_CALLBACK(+[](GtkButton*,Editor* e){
        e->go(e->profile_return);
        gtk_widget_grab_focus(e->nav[e->profile_return]);
    }),this,"primary");
    for(auto* b:{profile_reset,profile_done}) gtk_widget_set_size_request(b,-1,44);
    auto* row=box(head,5);
    auto* names=gtk_string_list_new(nullptr);
    for(int id=0;id<=22;++id) gtk_string_list_append(names,profile_name(id));
    profile_choice=add(row,gtk_drop_down_new(G_LIST_MODEL(names),nullptr),"color-control",true);
    gtk_accessible_update_property(GTK_ACCESSIBLE(profile_choice),GTK_ACCESSIBLE_PROPERTY_LABEL,"目前描述檔",-1);
    g_signal_connect(profile_choice,"notify::selected",G_CALLBACK(+[](GtkDropDown* list,GParamSpec*,Editor* e){
        e->choose_profile(int(gtk_drop_down_get_selected(list)));
    }),this);
    profile_fav=button(row,"non-starred-symbolic","最愛","選取或移除最愛描述檔",G_CALLBACK(+[](GtkButton* b,Editor* e){
        e->set_favorite(int(e->photo.edits.look),gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(b)));
    }),this,"compact",true);
    g_signal_connect(profile_fav,"toggled",G_CALLBACK(+[](GtkToggleButton* b,gpointer) {
        auto* icon=gtk_widget_get_first_child(gtk_button_get_child(GTK_BUTTON(b)));
        gtk_image_set_from_icon_name(GTK_IMAGE(icon),gtk_toggle_button_get_active(b)?"starred-symbolic":"non-starred-symbolic");
    }),nullptr);
    look_amount.build(head,"總量",0,200,1,nullptr,[this](float v){
        auto edits=photo.edits; edits.look_amount=v; edit(edits,901);
    });
    auto* filters=box(head,6);
    label(filters,"底片","film-subtitle",true);
    const char* groups[]={"全部底片","人像","日常","風景","電影","黑白","最愛",nullptr};
    film_filter=add(filters,gtk_drop_down_new_from_strings(groups),"color-control");
    gtk_accessible_update_property(GTK_ACCESSIBLE(film_filter),GTK_ACCESSIBLE_PROPERTY_LABEL,"底片分類",-1);
    g_signal_connect(film_filter,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,Editor* e){
        e->filter_films();
        gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e->profile_scroll)),0);
    }),this);
    film_upgrade=label(head,"請返回光線並升級顯影，即可使用底片。","muted");
    profile_scroll=add(profile_page,gtk_scrolled_window_new());
    gtk_widget_set_vexpand(profile_scroll,TRUE);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(profile_scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    auto* page=box(nullptr,8,true);
    gtk_widget_add_css_class(page,"film-collection");
    gtk_widget_set_margin_start(page,12);gtk_widget_set_margin_end(page,12);
    gtk_widget_set_margin_bottom(page,12);
    gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(profile_scroll),page);
    build_print_controls(page);
    build_film_grid(page);
    raw_base=add(parent,gtk_check_button_new_with_label("RAW 自然顯色"));
    g_signal_connect(raw_base,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Editor* e){
        if(e->updating) return;
        auto edits=e->photo.edits; edits.raw_base=gtk_check_button_get_active(b); e->edit(edits);
    }),this);
    raw_modes=segments(parent);
    auto set_rendering=G_CALLBACK(+[](GtkToggleButton* b,Editor* e){
        if(e->updating || !gtk_toggle_button_get_active(b)) return;
        auto edits=e->photo.edits;
        edits.raw_standard=choice(b)==0;
        edits.camera_match=choice(b)==2;
        e->edit(edits);
    });
    for(size_t i=0;i<renderings.size();++i) {
        renderings[i]=selector(raw_modes,rendering_names[i],renderings[0],int(i),set_rendering,this);
        gtk_widget_set_size_request(renderings[i],-1,44);
    }
    recover=add(parent,gtk_check_button_new_with_label("RAW 亮部復原"));
    for(auto* b:{raw_base,recover}) gtk_widget_set_size_request(b,-1,44);
    gtk_widget_set_tooltip_text(recover,"亮部重建只估算仍留有可用訊號的區域");
    g_signal_connect(recover,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Editor* e){
        if(e->updating) return;
        auto edits=e->photo.edits; edits.recover=gtk_check_button_get_active(b); e->edit(edits);
    }),this);
    camera_status=label(parent,"","muted");
    gtk_label_set_wrap(GTK_LABEL(camera_status),TRUE);
    gtk_label_set_wrap_mode(GTK_LABEL(camera_status),PANGO_WRAP_WORD_CHAR);
    gtk_label_set_max_width_chars(GTK_LABEL(camera_status),24);
    save_default=button(parent,nullptr,"設為此相機的 RAW 預設設定","儲存顯色、描述檔與沖印，僅套用至新相片",
        G_CALLBACK(+[](GtkButton*,Editor* e) {
            if(save_camera_default(e->photo)) e->notify("已儲存此機型的描述檔、總量與底片沖印");
            else e->notify("無法儲存此機型的預設設定",true);
        }),this);
    profile_entry=add(light,gtk_button_new(),"film-entry");
    auto* line=box(nullptr,7);
    gtk_button_set_child(GTK_BUTTON(profile_entry),line);
    add(line,gtk_image_new_from_icon_name("view-grid-symbolic"));
    label(line,"底片",nullptr,true);
    profile_caption=label(line,"中性","accent");
    gtk_label_set_ellipsize(GTK_LABEL(profile_caption),PANGO_ELLIPSIZE_MIDDLE);
    add(line,gtk_image_new_from_icon_name("go-next-symbolic"));
    gtk_accessible_update_property(GTK_ACCESSIBLE(profile_entry),GTK_ACCESSIBLE_PROPERTY_LABEL,"選擇描述檔  Shift+B",-1);
    g_signal_connect(profile_entry,"clicked",G_CALLBACK(+[](GtkButton*,Editor* e){e->go(12);}),this);
    mount_profiles();
}
void refresh_profiles() {
    auto& e=photo.edits;
    auto& cam=photo.original.camera;
    gtk_widget_set_sensitive(profile_choice,e.process>=10);
    bool styled=e.look!=dd::Look::neutral || e.film_print;
    gtk_widget_set_sensitive(profile_reset,e.process>=10 && styled);
    gtk_widget_set_visible(profile_entry,styled);
    if(styled) gtk_widget_add_css_class(nav[12],"adjusted");
    else gtk_widget_remove_css_class(nav[12],"adjusted");
    gtk_widget_set_sensitive(profile_fav,e.process>=10);
    gtk_widget_set_visible(film_upgrade,e.process<11);
    gtk_widget_set_sensitive(print_section,e.process>=11);
    gtk_widget_set_sensitive(print_expand,e.film_print);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(print_toggle),e.film_print);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(print_stock),e.film_stock);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(print_paper),e.film_paper);
    for(size_t i=0;i<print_sliders.size();++i) {
        auto field=print_fields[i].field;
        print_sliders[i].set(e.*field,dd::Edits{}.*field);
    }
    gtk_drop_down_set_selected(GTK_DROP_DOWN(profile_choice),guint(e.look));
    text(profile_caption,std::string(profile_name(int(e.look)))+(e.film_print?" · 沖印":""));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(profile_fav),is_favorite(int(e.look)));
    for(int i=0;i<3;++i) {
        gtk_widget_set_sensitive(basic_favorites[i],e.process>=10);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(basic_favorites[i]),int(e.look)==i);
    }
    for(size_t i=0;i<film_cards.size();++i) {
        gtk_widget_set_sensitive(film_cards[i],e.process>=11);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(film_cards[i]),int(e.look)==int(i)+3);
    }
    gtk_check_button_set_active(GTK_CHECK_BUTTON(recover),e.recover);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(raw_base),e.raw_base);
    const bool raw=photo.original.raw && cam.valid && e.process>=11;
    gtk_widget_set_visible(raw_base,raw);
    gtk_widget_set_visible(raw_modes,raw && e.raw_base && !e.hdr);
    gtk_widget_set_visible(renderings[2],cam.reference.valid);
    int mode=e.camera_match ? (cam.reference.valid?2:1) : (e.raw_standard?0:1);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(renderings[mode]),TRUE);
    gtk_widget_set_visible(recover,bool(photo.original.raw));
    gtk_widget_set_sensitive(recover,e.process>=10);
    gtk_widget_set_sensitive(save_default,e.process>=10);
    gtk_widget_set_visible(save_default,photo.original.raw && !cam.model.empty());
    look_amount.set(e.look_amount,100);
    gtk_widget_set_sensitive(look_amount.row,e.process>=10 && (e.look==dd::Look::color || int(e.look)>=3));
    const char* source=cam.dng_profile==2?"DNG 雙光源矩陣":cam.dng_profile==1?"DNG 單光源矩陣":"相機矩陣";
    std::string base=!e.raw_base?"":e.hdr?"HDR · ":std::string(rendering_names[mode])+" · ";
    gtk_widget_set_visible(camera_status,bool(photo.original.raw));
    text(camera_status,std::string(raw?"按「自動」會開啟亮部復原。\n":"")+cam.model+"  ·  "+base+source+" · "+
        (cam.wb_applied?"已套用白平衡":cam.valid && cam.as_shot?"拍攝白平衡":"估算白平衡"));
}
