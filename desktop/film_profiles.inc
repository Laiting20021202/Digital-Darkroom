#include "film_profiles.hpp"

GtkWidget *profile_host{}, *profile_scroll{}, *profile_entry{}, *profile_caption{}, *profile_reset{}, *profile_done{};
GtkWidget *film_filter{}, *film_empty{}, *film_upgrade{};
std::array<GtkWidget*,20> film_cards{},film_stars{},film_tiles{};
std::array<GtkWidget*,5> film_sections{},film_spacers{};
GtkWidget* basic_row{};
std::array<GtkWidget*,3> basic_favorites{};
bool syncing_films=false;
static constexpr const char* film_groups[]={"人像","日常","風景","電影","黑白"};

static const char* profile_name(int id) {
    static constexpr const char* basic[]={"中性","彩色","單色"};
    return id>=3 && id<=22?FilmArt::sleeves[id-3].name:basic[id>=0 && id<3?id:0];
}
fs::path favorite_path(int id) const {
    return fs::path(g_get_user_data_dir())/"digital-darkroom"/("favorite-"+std::to_string(id));
}
bool is_favorite(int id) const {
    std::error_code ec;
    return fs::is_regular_file(favorite_path(id),ec);
}
void filter_films() {
    int group=int(gtk_drop_down_get_selected(GTK_DROP_DOWN(film_filter)));
    int total=0;
    for(int i=0;i<3;++i) {
        bool show=group==6 && is_favorite(i);
        gtk_widget_set_visible(basic_favorites[i],show);
        total+=show;
    }
    gtk_widget_set_visible(basic_row,total!=0);
    for(int k=0;k<5;++k) {
        int shown=0;
        for(int i=4*k;i<4*k+4;++i) {
            bool show=group==0 || group==k+1 ||
                (group==6 && gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(film_stars[i])));
            gtk_widget_set_visible(film_tiles[i],show);
            if(!show) continue;
            auto* grid=gtk_widget_get_parent(film_tiles[i]);
            auto* layout=gtk_widget_get_layout_manager(grid);
            auto* cell=GTK_GRID_LAYOUT_CHILD(gtk_layout_manager_get_layout_child(layout,film_tiles[i]));
            gtk_grid_layout_child_set_column(cell,shown%2);
            gtk_grid_layout_child_set_row(cell,shown/2);
            ++shown;
        }
        gtk_widget_set_visible(film_spacers[k],shown==1);
        gtk_widget_set_visible(film_sections[k],shown!=0);
        total+=shown;
    }
    gtk_widget_set_visible(film_empty,!total);
}
void refresh_favorites() {
    syncing_films=true;
    for(size_t i=0;i<film_stars.size();++i) {
        bool saved=is_favorite(int(i)+3);
        auto* star=GTK_TOGGLE_BUTTON(film_stars[i]);
        gtk_toggle_button_set_active(star,saved);
    }
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(profile_fav),is_favorite(int(photo.edits.look)));
    syncing_films=false;
    filter_films();
}
void set_favorite(int id,bool enabled) {
    if(updating || syncing_films) return;
    auto path=favorite_path(id);
    std::error_code ec;
    if(enabled) {
        if(g_mkdir_with_parents(path.parent_path().c_str(),0700) || !g_file_set_contents(path.c_str(),"1",1,nullptr))
            notify("無法儲存最愛",true);
    } else if(!fs::remove(path,ec) && ec) notify("無法移除最愛",true);
    refresh_favorites();
}
void choose_profile(int id) {
    if(updating || id<0 || id>22 || busy || !photo.original.width) return;
    auto e=photo.edits;
    if(e.process<(id>=3?11:10)) {
        notify("請先升級顯影，再選擇描述檔");
        refresh();
        return;
    }
    if(!id || (id>=3 && id!=int(e.look) && !e.look_amount)) e.look_amount=100;
    e.look=dd::Look(id);
    edit(e);
}
void build_film_grid(GtkWidget* parent) {
    basic_row=box(parent,6);
    gtk_box_set_homogeneous(GTK_BOX(basic_row),TRUE);
    for(int i=0;i<3;++i) {
        auto* item=basic_favorites[i]=add(basic_row,gtk_toggle_button_new_with_label(profile_name(i)),"film-tile",true);
        gtk_widget_set_size_request(item,-1,44);
        if(i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(item),GTK_TOGGLE_BUTTON(basic_favorites[0]));
        g_object_set_data(G_OBJECT(item),"choice",GINT_TO_POINTER(i));
        g_signal_connect(item,"toggled",G_CALLBACK(+[](GtkToggleButton* b,Editor* e) {
            if(gtk_toggle_button_get_active(b)) e->choose_profile(choice(b));
        }),this);
    }
    for(int k=0;k<5;++k) {
        auto* section=film_sections[k]=box(parent,4,true);
        auto* series=box(section,10);
        gtk_widget_add_css_class(series,"film-series");
        label(series,film_groups[k],nullptr);
        auto* line=add(series,gtk_separator_new(GTK_ORIENTATION_HORIZONTAL),nullptr,true);
        gtk_widget_set_valign(line,GTK_ALIGN_CENTER);
        auto* grid=GTK_GRID(add(section,gtk_grid_new()));
        gtk_grid_set_column_homogeneous(grid,TRUE);
        // Preserve the two-column size when only one favorite remains.
        film_spacers[k]=gtk_box_new(GTK_ORIENTATION_VERTICAL,0);
        gtk_grid_attach(grid,film_spacers[k],1,0,1,1);
        gtk_widget_set_visible(film_spacers[k],FALSE);
        gtk_grid_set_column_spacing(grid,8);gtk_grid_set_row_spacing(grid,8);
        for(int i=4*k;i<4*k+4;++i) {
            auto* tile=film_tiles[i]=gtk_overlay_new();
            gtk_grid_attach(grid,tile,i%2,(i%4)/2,1,1);
            auto* card=film_cards[i]=gtk_toggle_button_new();
            if(i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(card),GTK_TOGGLE_BUTTON(film_cards[0]));
            gtk_widget_add_css_class(card,"film-tile");
            gtk_overlay_set_child(GTK_OVERLAY(tile),card);
            auto* group=box(nullptr,4,true);
            gtk_button_set_child(GTK_BUTTON(card),group);
            auto* frame=add(group,gtk_overlay_new());
            auto* art=gtk_drawing_area_new();
            gtk_widget_set_size_request(art,100,146);
            gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(art),FilmArt::draw,GINT_TO_POINTER(i),nullptr);
            gtk_overlay_set_child(GTK_OVERLAY(frame),art);
            auto* check=gtk_image_new_from_icon_name("object-select-symbolic");
            gtk_widget_add_css_class(check,"film-check");
            gtk_widget_set_halign(check,GTK_ALIGN_START);gtk_widget_set_valign(check,GTK_ALIGN_START);
            gtk_overlay_add_overlay(GTK_OVERLAY(frame),check);
            auto* name=label(group,profile_name(3+i),nullptr);
            gtk_label_set_xalign(GTK_LABEL(name),.5);
            gtk_accessible_update_property(GTK_ACCESSIBLE(card),GTK_ACCESSIBLE_PROPERTY_LABEL,profile_name(3+i),-1);
            g_object_set_data(G_OBJECT(card),"choice",GINT_TO_POINTER(3+i));
            g_signal_connect(card,"toggled",G_CALLBACK(+[](GtkToggleButton* b,Editor* e) {
                if(gtk_toggle_button_get_active(b)) e->choose_profile(choice(b));
            }),this);
            auto* star=film_stars[i]=gtk_toggle_button_new();
            gtk_button_set_icon_name(GTK_BUTTON(star),"non-starred-symbolic");
            gtk_widget_add_css_class(star,"film-star");
            gtk_widget_set_halign(star,GTK_ALIGN_END);gtk_widget_set_valign(star,GTK_ALIGN_START);
            gtk_overlay_add_overlay(GTK_OVERLAY(tile),star);
            auto tip=std::string("最愛 · ")+profile_name(i+3);
            gtk_accessible_update_property(GTK_ACCESSIBLE(star),GTK_ACCESSIBLE_PROPERTY_LABEL,tip.c_str(),-1);
            g_object_set_data(G_OBJECT(star),"choice",GINT_TO_POINTER(3+i));
            g_signal_connect(star,"toggled",G_CALLBACK(+[](GtkToggleButton* b,Editor* e) {
                bool active=gtk_toggle_button_get_active(b);
                gtk_button_set_icon_name(GTK_BUTTON(b),active?"starred-symbolic":"non-starred-symbolic");
                e->set_favorite(choice(b),active);
            }),this);
        }
    }
    film_empty=label(parent,"點選描述檔旁的星號，加入最愛。","muted");
}
void mount_profiles() {
    // Keep the existing sidebar and its left/right docking point. Only its
    // viewport changes pages, leaving the film controls above the scrolling list.
    auto* viewport=GTK_VIEWPORT(gtk_widget_get_parent(panel));
    g_object_ref(panel);
    gtk_viewport_set_child(viewport,nullptr);
    profile_host=gtk_stack_new();
    gtk_stack_set_hhomogeneous(GTK_STACK(profile_host),FALSE);
    gtk_stack_set_vhomogeneous(GTK_STACK(profile_host),FALSE);
    gtk_stack_add_named(GTK_STACK(profile_host),panel,"adjustments");
    g_object_unref(panel);
    gtk_stack_add_named(GTK_STACK(profile_host),profile_page,"browser");
    gtk_viewport_set_child(viewport,profile_host);
    g_object_bind_property(panel,"sensitive",profile_page,"sensitive",G_BINDING_SYNC_CREATE);
    gtk_stack_add_named(GTK_STACK(pages),gtk_box_new(GTK_ORIENTATION_VERTICAL,0),"profiles");
    g_signal_connect(pages,"notify::visible-child",G_CALLBACK(+[](GtkStack* stack,GParamSpec*,Editor* e){
        bool open=g_strcmp0(gtk_stack_get_visible_child_name(stack),"profiles")==0;
        gtk_stack_set_visible_child_name(GTK_STACK(e->profile_host),open?"browser":"adjustments");
        if(open) {
            e->refresh_favorites();
            gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e->profile_scroll)),0);
        }
    }),this);
}
