// Included inside Editor. All adjustments enter its existing undo/recipe path.
std::array<ColorSlider,std::size(detail_tools)> detail_adjust;
std::array<ColorSlider,3> frame_adjust;
static constexpr float dd::Geometry::*frame_fields[]{
    &dd::Geometry::scale,&dd::Geometry::shift_x,&dd::Geometry::shift_y};
GtkWidget *optics_active{},*constrain_frame{},*lens_choice{},*lens_name{},*lens_caption{};
std::vector<LensProfile> calibrations;

void add_tools(GtkWidget* group,int first,int end) {
    for(int i=first;i<end;++i) {
        const auto& c=detail_tools[i];
        detail_adjust[i].build(group,c.label,c.low,c.high,1,nullptr,[this,i](float value){
            if(updating) return;
            auto e=photo.edits;
            e.*detail_tools[i].field=value;
            edit(e,1500+i);
        });
    }
}

void build_detail_tools(GtkWidget* group) {
    add_tools(group,0,5);
}

void build_effect_tools(GtkWidget* group) {
    add_tools(group,5,11);
    label(group,"光暈","heading");
    add_tools(group,11,16);
}

void reload_calibrations() {
    try {calibrations=lens_profiles();}
    catch(const std::exception& error) {notify(error.what(),true);return;}
    auto* list=gtk_string_list_new(nullptr);
    for(const auto& p:calibrations) gtk_string_list_append(list,p.name.c_str());
    gtk_drop_down_set_model(GTK_DROP_DOWN(lens_choice),G_LIST_MODEL(list));
    g_object_unref(list);
}

void build_optics_tools(GtkWidget* group) {
    optics_active=add(group,gtk_check_button_new_with_label("啟用鏡頭校正"));
    g_signal_connect(optics_active,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Editor* s) {
        if(s->updating) return;
        auto e=s->photo.edits; e.geometry.optics=gtk_check_button_get_active(b); s->edit(e);
    }),this);
    button(group,nullptr,"分析並移除色差","從邊緣估計紅、藍通道相對綠色的位移",
        G_CALLBACK(+[](GtkButton*,Editor* s){
            auto e=s->photo.edits;
            if(dd::analyze_aberration(s->photo.small,e)) s->edit(e);
            else s->notify("找不到可信的通道位移，保留目前設定");
        }),this,"flat");
    add_tools(group,16,18);
    lens_caption=label(group,"","muted");
    gtk_label_set_wrap(GTK_LABEL(lens_caption),TRUE);
    gtk_label_set_max_width_chars(GTK_LABEL(lens_caption),22);
    lens_choice=add(group,gtk_drop_down_new(nullptr,nullptr));
    auto* factory=gtk_signal_list_item_factory_new();
    g_signal_connect(factory,"setup",G_CALLBACK(+[](GtkSignalListItemFactory*,GtkListItem* item,gpointer) {
        auto* name=gtk_label_new(nullptr);
        gtk_label_set_ellipsize(GTK_LABEL(name),PANGO_ELLIPSIZE_END);
        gtk_label_set_max_width_chars(GTK_LABEL(name),15);
        gtk_list_item_set_child(item,name);
    }),nullptr);
    g_signal_connect(factory,"bind",G_CALLBACK(+[](GtkSignalListItemFactory*,GtkListItem* item,gpointer) {
        auto* name=gtk_list_item_get_child(item);
        auto* value=gtk_string_object_get_string(GTK_STRING_OBJECT(gtk_list_item_get_item(item)));
        gtk_label_set_text(GTK_LABEL(name),value);
        gtk_widget_set_tooltip_text(name,value);
    }),nullptr);
    gtk_drop_down_set_factory(GTK_DROP_DOWN(lens_choice),factory);
    g_object_unref(factory);
    reload_calibrations();
    auto* actions=box(group,4);
    button(actions,nullptr,"自動配對","比對機身、鏡頭、焦距與光圈",
        G_CALLBACK(+[](GtkButton*,Editor* s) {
            s->reload_calibrations();
            const LensProfile* match=nullptr;
            for(const auto& p:s->calibrations) if(p.matches(s->photo.original.camera)) {
                if(match) {s->notify("多個校正檔符合，請手動選取"); return;}
                match=&p;
            }
            if(!match) {s->notify("無完全相符的本機校正檔，保留目前設定");return;}
            gtk_drop_down_set_selected(GTK_DROP_DOWN(s->lens_choice),guint(match-s->calibrations.data()));
            auto e=s->photo.edits; match->apply(e); s->edit(e);
        }),this,"flat");
    button(actions,nullptr,"套用所選","以選定的校正檔覆蓋鏡頭補償值",
        G_CALLBACK(+[](GtkButton*,Editor* s){
            auto i=gtk_drop_down_get_selected(GTK_DROP_DOWN(s->lens_choice));
            if(i>=s->calibrations.size()) {s->notify("請先儲存本機鏡頭校正檔");return;}
            auto e=s->photo.edits; s->calibrations[i].apply(e); s->edit(e);
        }),this,"flat");
    lens_name=add(group,gtk_entry_new());
    gtk_entry_set_placeholder_text(GTK_ENTRY(lens_name),"校正檔名稱，留空自動編號");
    gtk_entry_set_max_length(GTK_ENTRY(lens_name),28);
    button(group,nullptr,"儲存目前鏡頭校正","儲存手動畸變、邊角亮度與通道位移",
        G_CALLBACK(+[](GtkButton*,Editor* s){
            try {
                std::string name=gtk_editable_get_text(GTK_EDITABLE(s->lens_name));
                if(name.find_first_not_of(' ')==std::string::npos)
                    name=Library::numbered_name("校正檔",lens_profiles(),&LensProfile::name);
                save_lens_profile(name,s->photo.original.camera,s->photo.edits);
                s->reload_calibrations();
                for(size_t i=0;i<s->calibrations.size();++i)
                    if(s->calibrations[i].name==name) gtk_drop_down_set_selected(GTK_DROP_DOWN(s->lens_choice),i);
                gtk_editable_set_text(GTK_EDITABLE(s->lens_name),"");
                s->notify("已儲存校正檔「"+name+"」");
            } catch(const std::exception& error) {s->notify(error.what(),true);}
        }),this,"flat");
}

const dd::Geometry& frame_geometry() const {
    return view.cropping ? view.crop.bounds:photo.edits.geometry;
}
void set_frame_geometry(const dd::Geometry& g,int index=-1) {
    if(updating) return;
    if(view.cropping) {
        view.crop.bounds=g;
        crop_refresh();
    } else {
        auto e=photo.edits;
        e.geometry=g;
        edit(e,index);
    }
}
void refresh_frame_tools() {
    const auto& g=frame_geometry();
    for(int i=0;i<3;++i) frame_adjust[i].set(g.*frame_fields[i],i?0:100);
    if(constrain_frame) gtk_check_button_set_active(GTK_CHECK_BUTTON(constrain_frame),g.constrain);
}

void build_geometry_tools(GtkWidget* group) {
    auto* row=box(group,3);
    for(int i=0;i<4;++i) {
        const char* modes[]{"自動","調平","垂直","完整"};
        auto* b=button(row,nullptr,modes[i],modes[i],G_CALLBACK(+[](GtkButton* b,Editor* s){
            auto g=s->frame_geometry();
            auto mode=dd::Upright(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"upright")));
            if(dd::upright(s->photo.small,g,mode)) s->set_frame_geometry(g);
            else s->notify("找不到足夠的直線，請改用引導線");
        }),this,"flat");
        g_object_set_data(G_OBJECT(b),"upright",GINT_TO_POINTER(i));
    }
    auto* flips=box(group,3);
    button(flips,nullptr,"水平翻轉","水平鏡像",G_CALLBACK(+[](GtkButton*,Editor* s){
        auto g=s->frame_geometry(); g.flip_x=!g.flip_x; s->set_frame_geometry(g);
    }),this,"flat");
    button(flips,nullptr,"垂直翻轉","垂直鏡像",G_CALLBACK(+[](GtkButton*,Editor* s){
        auto g=s->frame_geometry(); g.flip_y=!g.flip_y; s->set_frame_geometry(g);
    }),this,"flat");
    constrain_frame=add(group,gtk_check_button_new_with_label("限制裁切，避開空白邊緣"));
    g_signal_connect(constrain_frame,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Editor* s){
        if(s->updating) return;
        auto g=s->frame_geometry(); g.constrain=gtk_check_button_get_active(b); s->set_frame_geometry(g);
    }),this);
    const char* titles[]{"縮放","水平位移","垂直位移"};
    for(int i=0;i<3;++i) frame_adjust[i].build(group,titles[i],i?-100:50,i?100:200,1,nullptr,
        [this,i](float v){
            auto g=frame_geometry(); g.*frame_fields[i]=v; set_frame_geometry(g,1520+i);
        });
}

void refresh_detail_tools() {
    const auto& e=photo.edits;
    for(int i=0;i<int(detail_adjust.size());++i) {
        auto& s=detail_adjust[i];
        if(!s.row) continue;
        auto f=detail_tools[i].field;
        s.set(e.*f,photo.baseline.*f);
        bool enabled=i==0 ? e.sharpening!=0 : i<3 ? e.denoise!=0 : i<5 ? e.color_noise!=0 :
            i<9 ? e.vignette!=0 : i<11 ? e.grain!=0 : i==11 || (i<16 ? e.glow!=0:e.geometry.optics);
        gtk_widget_set_sensitive(s.row,enabled);
    }
    refresh_frame_tools();
    if(optics_active) gtk_check_button_set_active(GTK_CHECK_BUTTON(optics_active),e.geometry.optics);
    if(lens_caption) {
        const auto& cam=photo.original.camera;
        text(lens_caption,cam.lens.empty() || !g_utf8_validate(cam.lens.c_str(),-1,nullptr)
            ? "鏡頭資訊不足，可手動選擇本機校正檔":cam.lens);
    }
}
