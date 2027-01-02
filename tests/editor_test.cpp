#include "editor.hpp"
#include <stdexcept>

static void require(bool ok, const char* message) {
    if(!ok) throw std::runtime_error(message);
}

int main() {
    char* tmp=g_dir_make_tmp("dd-editor-XXXXXX",nullptr);
    if(!tmp) return 1;
    fs::path dir=tmp;
    g_setenv("XDG_DATA_HOME",tmp,TRUE);
    g_free(tmp);
    gtk_init();
    auto* app=gtk_application_new("local.dd.integration",G_APPLICATION_NON_UNIQUE);
    require(g_application_register(G_APPLICATION(app),nullptr,nullptr),"GTK registration");
    Editor ui;
    ui.activate(app);
    auto a=dir/"a.jpg", b=dir/"b.jpg";
    dd::Image image{128,96,std::vector<float>(128*96*3,.32f)};
    dd::export_image(image,{},a,dd::Format::jpeg);
    dd::Edits darker;
    darker.exposure=-1;
    dd::export_image(image,darker,b,dd::Format::jpeg);
    auto finish=[&]{while(ui.busy) g_main_context_iteration(nullptr,TRUE);};
    ui.import({dir/"bad.jpg",a,b,a,dir/"missing.jpg"});
    finish();
    require(!ui.photo.original.width && gtk_widget_get_sensitive(ui.next),"skip unreadable first photo");
    g_signal_emit_by_name(ui.next,"clicked");
    finish();
    require(ui.photo.source==a && ui.film.paths.size()==4,"filmstrip import");
    while(ui.view.dirty) g_main_context_iteration(nullptr,TRUE);
    const auto original_edits=ui.photo.edits;
    const auto preview_pixels=ui.view.after.pixels;
    require(ui.output.settings(dd::Format::jpeg).space==dd::Space::srgb,"sRGB default");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.output.color_buttons[2]),TRUE);
    require(ui.output.settings(dd::Format::tiff16).space==dd::Space::adobe &&
            Editor::saved_space()==2 && ui.full_info.find("輸出 Adobe RGB (1998)")!=std::string::npos,
            "select and persist Adobe RGB");
    require(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui.output.output_buttons[2])),"color to export");
    gtk_menu_button_popup(GTK_MENU_BUTTON(ui.export_btn));
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.output.output_buttons[1]),TRUE);
    g_signal_emit_by_name(ui.output.close_sheet,"clicked");
    require(!gtk_widget_get_visible(GTK_WIDGET(gtk_menu_button_get_popover(GTK_MENU_BUTTON(ui.export_btn)))),
            "close export from fixed header");
    require(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui.output.color_buttons[1])) && Editor::saved_space()==1,
            "sync export choice to color page");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.output.output_buttons[0]),TRUE);
    require(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui.output.color_buttons[0])) && Editor::saved_space()==0 &&
            ui.photo.edits==original_edits && ui.view.after.pixels==preview_pixels,
            "changing output space altered edits or preview");
    ui.picker=1; ui.picked=4;
    ui.sample(-1,-1);
    require(ui.picked==-1,"stale HSL sample outside image");
    ui.picker=-1;
    const int canvas_width=gtk_widget_get_width(ui.canvas);
    save_preset(std::string(90,'W'),ui.photo.edits);
    ui.presets.reload();
    for(int tab:{6,7,1,2,3,4,5,9,10,11,12,0}) {
        ui.tab=tab;
        ui.show_page();
        for(int i=0;i<40;++i) {
            while(g_main_context_iteration(nullptr,FALSE)) {}
            g_usleep(1000);
        }
        if(gtk_widget_get_width(ui.canvas)!=canvas_width || gtk_widget_get_width(ui.panel)>gtk_widget_get_width(ui.scroll))
            g_printerr("tab %d canvas %d -> %d panel %d scroll %d\n",tab,canvas_width,gtk_widget_get_width(ui.canvas),gtk_widget_get_width(ui.panel),gtk_widget_get_width(ui.scroll));
        require(gtk_widget_get_width(ui.canvas)==canvas_width,"switching tools shifted photo");
        require(gtk_widget_get_width(ui.panel)<=gtk_widget_get_width(ui.scroll),"sidebar clipped");
    }
    auto key=[&](guint k,int mods=0) {
        gboolean done=false;
        gtk_widget_grab_focus(ui.canvas);
        g_signal_emit_by_name(ui.keys,"key-pressed",k,0,mods,&done);
        return bool(done);
    };
    auto settle_layout=[] {
        for(int i=0;i<95;++i) {
            while(g_main_context_iteration(nullptr,FALSE)) {}
            g_usleep(1500);
        }
    };
    auto resize=[&](int w,int h) {
        gtk_window_set_default_size(GTK_WINDOW(ui.window),w,h);
        settle_layout();
    };
    require(gtk_widget_is_ancestor(ui.tools,ui.footer),"crop controls cover image");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.output.color_buttons[2]),TRUE);
    resize(850,520);
    require(std::string(gtk_label_get_text(GTK_LABEL(ui.info))).find("Adobe RGB")!=std::string::npos &&
            !pango_layout_is_ellipsized(gtk_label_get_layout(GTK_LABEL(ui.info))),"compact color label");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.output.color_buttons[0]),TRUE);
    require(ui.compact_width && ui.compact_height && !gtk_widget_get_visible(ui.chart),"narrow layout");
    require(gtk_widget_get_mapped(ui.automatic) && !gtk_widget_get_mapped(ui.natural_button) &&
            !gtk_widget_get_mapped(ui.hdr),"light should start with only one automatic action");
    for(int i:{0,1,2,3,8,9}) require(gtk_widget_get_mapped(ui.sliders[i].row),"basic light control hidden");
    auto* advanced=GTK_EXPANDER(ui.advanced_light);
    require(gtk_widget_grab_focus(ui.advanced_light) && gtk_widget_activate(ui.advanced_light),"advanced keyboard access");
    settle_layout();
    require(gtk_widget_get_mapped(ui.natural_button) && gtk_widget_get_mapped(ui.hdr) &&
            gtk_widget_get_width(ui.panel)<=gtk_widget_get_width(ui.scroll),"compact advanced controls");
    gtk_expander_set_expanded(advanced,FALSE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.touch_gap),TRUE);
    require(gtk_widget_has_css_class(ui.window,"touch-gap") && fs::exists(Editor::preference("touch-gap")),
            "larger touch spacing");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.touch_gap),FALSE);
    require(!fs::exists(Editor::preference("touch-gap")),"restore normal touch spacing");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.histogram_expand),TRUE);
    require(gtk_widget_get_visible(ui.chart),"expand small histogram");
    g_signal_emit_by_name(ui.show_graph,"clicked");
    require(!gtk_widget_get_visible(ui.histogram),"touch hide histogram");
    resize(1360,860);
    require(!ui.compact_width && !ui.compact_height && !gtk_widget_get_visible(ui.histogram),"manual visibility survives resizing");
    g_signal_emit_by_name(ui.show_graph,"clicked");
    g_signal_emit_by_name(ui.show_info,"clicked");
    require(gtk_widget_get_visible(ui.info_overlay),"touch show info");
    ui.cycle_info(); ui.cycle_info(); ui.cycle_info();
    g_signal_emit_by_name(ui.review_action,"clicked");
    require(ui.reviewing,"touch review");
    ui.rate_mode(false);
    ui.grid_mode(true);
    g_signal_emit_by_name(ui.select_toggle,"clicked");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.range_mode),TRUE);
    for(int index:{0,2}) {
        auto* child=gtk_flow_box_get_child_at_index(GTK_FLOW_BOX(ui.flow),index);
        g_signal_emit_by_name(gtk_flow_box_child_get_child(child),"clicked");
    }
    require(ui.chosen.size()==3,"touch range select");
    g_signal_emit_by_name(ui.select_toggle,"clicked");
    require(ui.chosen.empty() && !gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui.range_mode)),"range selection ended");
    ui.grid_mode(false);
    key(GDK_KEY_1);
    require(ui.library.mark(a).stars==1 && !ui.view.zoom,"iOS 1 means rate");
    key(GDK_KEY_2,GDK_CONTROL_MASK);
    require(ui.tab==9 && ui.library.mark(a).stars==1,"Ctrl+2 opens Color");
    key(GDK_KEY_p,GDK_SHIFT_MASK);
    require(ui.tab==7 && !ui.library.mark(a).flag,"Shift+P must not mark Pick");
    key(GDK_KEY_h);
    require(ui.tab==11 && ui.local.removal,"separate Remove");
    key(GDK_KEY_m);
    require(ui.tab==5 && !ui.local.removal,"separate Masks");
    key(GDK_KEY_r);
    require(ui.reviewing && !ui.view.cropping,"R reviews");
    key(GDK_KEY_g);
    require(gtk_widget_get_visible(ui.grid),"grid opens");
    ui.grid_mode(false);
    key(GDK_KEY_e);
    ui.temporary(-1);
    require(ui.view.temporary && ui.pos==0,"before preview");
    ui.clear_hold();
    require(!ui.view.temporary && ui.pos==0,"temporary does not write");
    key(GDK_KEY_b,GDK_SHIFT_MASK);
    require(ui.tab==12 && ui.photo.edits.process==Editor::current_process,"profile shortcut");
    require(!gtk_widget_get_visible(ui.raw_modes),"JPEG should not offer RAW rendering");
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.profile_choice),1);
    require(ui.photo.edits.look==dd::Look::color,"profile choice");
    ui.step(-1); ui.go(0);
    auto stable=ui.photo.edits;
    auto graded=stable; graded.temperature=15; graded.contrast=-12; graded.exposure=-.5f; graded.clarity=11;
    graded.hsl[3].saturation=21; graded.geometry.flip_x=true;
    ui.edit(graded);
    require(!gtk_widget_get_visible(ui.profile_entry),"unused film summary in light controls");
    for(int tab:{9,6,0}) {
        g_signal_emit_by_name(ui.nav[tab],"clicked");
        require(ui.tab==tab && gtk_widget_get_mapped(ui.nav[12]),"film tab hidden in basic tools");
        g_signal_emit_by_name(ui.nav[12],"clicked");
        require(ui.tab==12 && !gtk_widget_get_sensitive(ui.profile_reset),"film page without style");
        g_signal_emit_by_name(ui.profile_done,"clicked");
        require(ui.tab==tab && gtk_widget_has_focus(ui.nav[tab]) && ui.photo.edits==graded,
                "film done did not return to the previous basic tool");
    }
    g_signal_emit_by_name(ui.nav[12],"clicked");
    require(ui.tab==12 && gtk_widget_get_mapped(ui.profile_page),"open profile gallery");
    for(int i=0;i<20;++i) {
        g_signal_emit_by_name(ui.film_cards[i],"clicked");
        auto expected=graded; expected.look=dd::Look(i+3);
        require(ui.photo.edits==expected,"profile overwrote manual edits");
    }
    gtk_range_set_value(GTK_RANGE(ui.look_amount.scale),0);
    ui.choose_profile(22);
    require(ui.photo.edits.look_amount==0,"reselecting the same film changed zero amount");
    g_signal_emit_by_name(ui.film_cards[18],"clicked");
    require(ui.photo.edits.look_amount==100,"new stock inherited an invisible zero amount");
    gtk_range_set_value(GTK_RANGE(ui.look_amount.scale),155);
    g_signal_emit_by_name(ui.film_cards[19],"clicked");
    require(ui.photo.edits.look_amount==155 && ui.photo.edits.look==dd::Look(22),"film amount");
    ui.temporary(-1);
    require(ui.view.temporary==graded,"hold compares profile alone");
    ui.clear_hold();
    g_signal_emit_by_name(ui.film_stars[2],"clicked");
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.film_filter),6);
    require(gtk_widget_get_visible(ui.film_tiles[2]) && !gtk_widget_get_visible(ui.film_tiles[1]),"profile favorites");
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.film_filter),0);
    g_signal_emit_by_name(ui.profile_reset,"clicked");
    require(ui.photo.edits==graded,"reset only profile");
    g_signal_emit_by_name(ui.profile_fav,"clicked");
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.film_filter),6);
    require(gtk_widget_get_visible(ui.basic_row) && gtk_widget_get_visible(ui.basic_favorites[0]) &&
            !gtk_widget_get_visible(ui.basic_favorites[1]),"basic profiles missing from favorites");
    g_signal_emit_by_name(ui.profile_fav,"clicked");
    require(!gtk_widget_get_visible(ui.basic_row),"basic profile still shown after unstar");
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.film_filter),0);
    g_signal_emit_by_name(ui.profile_done,"clicked");
    require(ui.tab==0,"done from gallery");
    ui.step(-1);
    require(ui.photo.edits.look_amount==155 && int(ui.photo.edits.look)==22,"profile undo");
    ui.edit(stable);
    ui.history={stable}; ui.pos=0;
    ui.persist();
    g_signal_emit_by_name(ui.automatic,"clicked");
    require(ui.photo.edits!=stable,"automatic tone and color");
    ui.step(-1);
    require(ui.photo.edits==stable,"auto undo");
    ui.go(1);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.zone_tab),true);
    ui.zones[0].change(-25);
    require(ui.photo.edits.parametric[0]==-25,"parametric curve");
    ui.zones[4].change(98);
    require(ui.photo.edits.splits[0]==49,"split crossing prevented");
    ui.step(-1); ui.step(-1); ui.go(0);
    require(ui.photo.edits==stable,"parametric undo");
    auto settle=[&]{while(ui.view.dirty) g_main_context_iteration(nullptr,TRUE);};
    ui.go(12);
    // Enter the compact toolbar layout before requesting the test size.
    // GTK 4.14 otherwise clamps the first resize to the wide toolbar minimum.
    resize(1000,520);
    resize(850,520); settle();
    GtkAllocation before{},after{};
    gtk_widget_get_allocation(ui.canvas,&before);
    int before_w=gtk_widget_get_width(ui.window), before_h=gtk_widget_get_height(ui.window);
    auto unprinted=ui.view.after.pixels;
    require(!gtk_widget_get_visible(ui.print_controls) && !ui.photo.edits.film_print,"print off by default");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.print_toggle),TRUE);
    settle_layout(); settle();
    gtk_widget_get_allocation(ui.canvas,&after);
    const bool print_fits=gtk_widget_get_mapped(ui.print_controls) &&
        gtk_widget_get_width(ui.window)==before_w && gtk_widget_get_height(ui.window)==before_h &&
        gdk_rectangle_equal(&before,&after) &&
        gtk_widget_get_width(ui.print_controls)<=gtk_widget_get_width(ui.profile_scroll) &&
        gtk_widget_get_height(ui.profile_scroll)>=44;
    if(!print_fits) g_printerr("GTK %u.%u.%u print layout: window %dx%d -> %dx%d, mapped %d, "
                              "canvas (%d,%d %dx%d) -> (%d,%d %dx%d), controls %dx%d, viewport %dx%d\n",
        gtk_get_major_version(),gtk_get_minor_version(),gtk_get_micro_version(),
        before_w,before_h,gtk_widget_get_width(ui.window),gtk_widget_get_height(ui.window),gtk_widget_get_mapped(ui.print_controls),
        before.x,before.y,before.width,before.height,after.x,after.y,after.width,after.height,
        gtk_widget_get_width(ui.print_controls),gtk_widget_get_height(ui.print_controls),
        gtk_widget_get_width(ui.profile_scroll),gtk_widget_get_height(ui.profile_scroll));
    require(print_fits,"compact print panel clipped or shifted image");
    require(ui.view.after.pixels!=unprinted,"print did not change the image");
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.print_stock),1);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.print_paper),0);
    const float trial[]={.75f,-.25f,36,42};
    for(size_t i=0;i<ui.print_sliders.size();i++)
        gtk_range_set_value(GTK_RANGE(ui.print_sliders[i].scale),trial[i]);
    g_signal_emit_by_name(ui.film_cards[1],"clicked");
    auto printed=stable;
    printed.look=dd::Look::portra400;
    printed.film_print=true; printed.film_stock=1; printed.film_paper=0;
    printed.film_ev=.75f; printed.paper_ev=-.25f; printed.film_grain=36; printed.film_halo=42;
    require(ui.photo.edits==printed,"film print settings lost when selecting stock");
    require(std::string(gtk_label_get_text(GTK_LABEL(ui.profile_caption)))=="暖調人像 400 · 沖印",
            "print missing from profile summary");
    g_signal_emit_by_name(ui.profile_done,"clicked");
    require(gtk_widget_get_visible(ui.profile_entry) && gtk_widget_has_css_class(ui.nav[12],"adjusted"),
            "active film not indicated");
    ui.temporary(12);
    auto base=printed; base.look=dd::Look::neutral; base.film_print=false;
    require(ui.view.temporary==base && ui.photo.edits==printed,"film tab compare touched recipe");
    ui.clear_hold();
    g_signal_emit_by_name(ui.profile_entry,"clicked");
    g_signal_emit_by_name(ui.profile_reset,"clicked");
    require(ui.photo.edits==base && !gtk_widget_get_visible(ui.profile_entry) &&
            !gtk_widget_has_css_class(ui.nav[12],"adjusted"),"remove film and print in one step");
    ui.step(-1);
    require(ui.photo.edits==printed,"undo did not restore film and print");
    ui.temporary(-1);
    require(ui.view.temporary && !ui.view.temporary->film_print && ui.view.temporary->look==dd::Look::neutral,
            "hold must bypass print and profile");
    ui.clear_hold();
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.print_expand),FALSE);
    require(!gtk_widget_get_visible(ui.print_controls) && ui.photo.edits==printed,"collapse disabled print");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.print_toggle),FALSE);
    ui.step(-1);
    require(ui.photo.edits==printed && gtk_widget_get_visible(ui.print_controls) &&
            gtk_check_button_get_active(GTK_CHECK_BUTTON(ui.print_toggle)),"undo print bypass");
    while(ui.pos) ui.step(-1);
    settle();
    require(ui.photo.edits==stable && ui.view.after.pixels==unprinted &&
            ui.print_sliders[1].current==stable.paper_ev && !gtk_widget_get_visible(ui.print_controls),
            "print undo changed original pixels or left stale controls");
    ui.go(0); resize(1360,860);
    settle();
    auto before_looks=ui.view.after.pixels;
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.day_mode),TRUE);
    resize(1360,860);
    require(ui.daylight && gtk_widget_has_css_class(ui.window,"light") && fs::exists(ui.appearance_path()),"save light theme");
    require(ui.photo.edits==stable && ui.view.after.pixels==before_looks && !ui.pos,"theme changed photo");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.night_mode),TRUE);
    require(!ui.daylight && !fs::exists(ui.appearance_path()),"restore dark theme");
    auto& ev=ui.sliders[0];
    gtk_widget_grab_focus(ev.number);
    gtk_editable_set_text(GTK_EDITABLE(ev.number),"2.5");
    g_signal_emit_by_name(ev.cancel_number,"clicked");
    require(ui.photo.edits==stable && !ui.pos && ev.current==stable.exposure,"tap cancel entry committed edit");
    gtk_widget_grab_focus(ev.number);
    gtk_editable_set_text(GTK_EDITABLE(ev.number),"1.5");
    g_signal_emit_by_name(ev.confirm_number,"clicked");
    require(ui.photo.edits.exposure==1.5 && ui.pos==1,"tap confirm entry");
    ui.step(-1); settle();
    ui.go(9);
    g_signal_emit_by_name(ui.wb,"clicked");
    ui.sample(ui.view.left+ui.view.width*.5,ui.view.top+ui.view.height*.5);
    require(ui.wb_draft && gtk_widget_get_visible(gtk_widget_get_parent(ui.wb_done)),"white balance actions visible");
    g_signal_emit_by_name(gtk_widget_get_prev_sibling(ui.wb_done),"clicked");
    require(!ui.wb_draft && ui.picker==-1 && ui.photo.edits==stable && !ui.pos,"touch cancel WB");
    ui.go(0);
    auto toggle_natural=[&]{g_signal_emit_by_name(ui.natural_button,"clicked");};
    gtk_expander_set_expanded(advanced,TRUE);
    toggle_natural();
    gtk_expander_set_expanded(advanced,FALSE);
    require(!ui.natural_goal && !ui.audition_edits && ui.photo.edits==stable && !ui.pos &&
            gtk_widget_get_sensitive(ui.automatic),"collapsed preview should not lock auto or commit edits");
    gtk_expander_set_expanded(advanced,TRUE);
    toggle_natural();
    require(ui.natural_goal && ui.natural_strength.current==60 && gtk_widget_get_visible(ui.natural_panel),"natural start");
    auto goal=*ui.natural_goal;
    for(float amount:{25,75,100,0,50,75,50}) {
        ui.natural_strength.change(amount);
        settle();
        require(ui.photo.edits==stable && !ui.pos && ui.audition_edits==dd::natural_amount(stable,goal,amount),
                "natural edits must not accumulate or save");
        require(ui.sliders[9].current==ui.audition_edits->blacks && !gtk_widget_get_sensitive(ui.sliders[9].row),
                "black point follows natural preview");
        if(!amount) require(ui.view.after.pixels==before_looks && !gtk_widget_get_sensitive(ui.natural_apply),"natural at zero");
    }
    auto half=ui.view.after.pixels;
    require(half!=before_looks && !gtk_widget_get_sensitive(ui.export_btn),"natural visible on canvas");
    ui.temporary(-1); settle();
    require(ui.view.after.pixels==before_looks,"hold before natural");
    ui.clear_hold(); settle();
    require(ui.view.after.pixels==half,"release restores preview");
    require(key(GDK_KEY_Escape) && !ui.natural_goal && !ui.audition_edits && !ui.pos,"cancel natural without save");
    toggle_natural(); ui.natural_strength.change(50);
    require(key(GDK_KEY_Return) && !ui.natural_goal && ui.pos==1 && gtk_widget_get_sensitive(ui.automatic),"apply natural once");
    settle();
    require(ui.view.after.pixels==half && ui.photo.edits==dd::natural_amount(stable,goal,50),"natural apply matches preview");
    ui.step(-1);
    toggle_natural(); ui.go(7);
    require(!ui.natural_goal && !ui.audition_edits && ui.photo.edits==stable && !ui.pos,"natural canceled by tool switch");
    auto& p=ui.presets;
    for(auto* image:p.look_images) require(gtk_picture_get_paintable(GTK_PICTURE(image)),"missing look sample");
    auto pick=[&](int i){gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.look_cards[i]),TRUE);};
    pick(1); pick(2); p.look_amount.change(50);
    settle();
    require(ui.audition_edits==dd::styled(stable,2,50) && ui.photo.edits==stable && !ui.pos,"look must use original baseline");
    require(ui.view.after.pixels!=before_looks && !gtk_widget_get_sensitive(ui.export_btn),"canvas should preview without exporting");
    ui.temporary(-1); settle();
    require(ui.view.after.pixels==before_looks,"hold compares to pre-look edit");
    ui.clear_hold();
    p.look_amount.change(0); settle();
    require(ui.view.after.pixels==before_looks,"zero look amount");
    require(key(GDK_KEY_Escape) && !ui.audition_edits && ui.photo.edits==stable,"cancel without history");
    pick(4); p.look_amount.change(33); settle();
    auto previewed=ui.view.after.pixels;
    require(key(GDK_KEY_Return) && !p.auditioning() && ui.pos==1,"one entry per look");
    settle();
    require(ui.photo.edits==dd::styled(stable,4,33) && ui.view.after.pixels==previewed,"commit matches canvas");
    ui.step(-1);
    pick(3); ui.go(0); settle();
    require(ui.photo.edits==stable && !ui.audition_edits && ui.view.after.pixels==before_looks,"leaving presets restores edit");
    ui.go(7);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.user_tab),TRUE);
    auto contrast=stable; contrast.contrast=30;
    save_preset("B Cool",contrast);
    p.reload("B Cool"); p.amount.change(50);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(p.user_audition),TRUE);
    require(ui.audition_edits && ui.audition_edits->contrast==15,"custom look amount");
    g_signal_emit_by_name(p.apply,"clicked");
    g_signal_emit_by_name(p.apply,"clicked");
    require(!ui.audition_edits && ui.pos==1 && ui.photo.edits.contrast==15,"double-apply must not compound partial looks");
    ui.step(-1);
    require(gtk_widget_get_sensitive(p.apply),"undo enables applying again");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(p.featured_tab),TRUE);
    ui.go(0); settle();
    ui.library.rate(5); ui.library.flag(1);
    ui.library.filter(4,1,false);
    require(ui.film.visible==std::vector<size_t>{1},"filter filmstrip");
    ui.library.clear_filters();
    require(ui.film.visible.size()==4,"reset filmstrip filter");
    auto original=ui.view.after.pixels;
    auto change=ui.photo.edits; change.exposure=2;
    ui.edit(change,0);
    ui.edit(ui.photo.baseline,0);
    while(ui.pending.valid()) {
        g_main_context_iteration(nullptr,TRUE);
        require(ui.view.after.pixels==original,"superseded preview flashed");
    }
    ui.history={ui.photo.edits}; ui.pos=0;
    auto edits=ui.photo.edits;
    edits.saturation=71;
    edits.hsl[4].hue=40;
    edits.curves[3][2]=.6f;
    edits.geometry={1,0,.2,.1,.9,.9};
    ui.edit(edits);
    ui.transfer.select(1);
    ui.copy_color(false);
    ui.transfer.select(3);
    require(!ui.transfer.capture(),"empty selection");
    ui.transfer.select(2);
    ui.go(7); pick(5);
    ui.select(2); finish();
    require(!ui.audition_edits && !p.auditioning() && !ui.photo.edits.monochrome,"draft leaked across files");
    ui.go(0);
    auto target=ui.photo.edits;
    target.geometry={2,2,.11,.11,.6,.8};
    ui.edit(target);
    ui.copy_color(true);
    edits.geometry=target.geometry;
    require(ui.photo.edits==edits && ui.pos==2,"paste color without transferring geometry");
    ui.select(3); finish();
    require(ui.current==2 && ui.photo.edits==edits && ui.photo.source==b,"failed import recovery");
    ui.step(-1);
    require(ui.photo.edits==target,"undo paste");
    ui.select(1); finish();
    require(ui.pos==1 && ui.photo.edits.saturation==71 && ui.photo.edits.geometry.turns==1,"restore A");
    ui.toggle_crop(true);
    ui.rotate(1);
    gboolean prevented=FALSE;
    g_signal_emit_by_name(ui.window,"close-request",&prevented);
    require(prevented && ui.view.cropping,"protect pending crop");
    ui.toggle_crop(false);
    require(ui.photo.edits.geometry.turns==1,"cancel crop");
    ui.step(-1);
    require(ui.photo.edits==ui.photo.baseline,"undo applies to A");
    ui.step(1);
    auto before_tools=ui.photo.edits;
    ui.detail_adjust[11].change(24);
    require(ui.photo.edits.glow==24,"glow adjustment");
    ui.step(-1);
    ui.toggle_crop(true);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(ui.guide_toggle),TRUE);
    ui.guides={{{.2f,.1f},{.12f,.9f}},{{.8f,.1f},{.88f,.9f}}};
    ui.guide_status();
    g_signal_emit_by_name(ui.guide_apply,"clicked");
    require(!ui.guiding() && ui.view.crop.bounds.horizontal!=0,"guided upright after quarter turn");
    ui.frame_adjust[0].change(130);
    require(ui.view.crop.bounds.scale==130,"geometry scale");
    ui.toggle_crop(false);
    require(ui.photo.edits==before_tools,"geometry cancel");
    ui.toggle_crop(true);
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.ratio),2);
    gtk_range_set_value(GTK_RANGE(ui.angle),3.);
    gtk_range_set_value(GTK_RANGE(ui.perspective[0].scale),25);
    gtk_range_set_value(GTK_RANGE(ui.perspective[1].scale),-19);
    ui.toggle_crop(true);
    require(ui.photo.edits.geometry.vertical==25 && ui.photo.edits.geometry.horizontal==-19,"apply perspective");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.hdr),TRUE);
    gtk_range_set_value(GTK_RANGE(ui.headroom.scale),3.);
    require(ui.photo.edits.hdr && ui.photo.edits.headroom==3,"HDR headroom");
    while(ui.view.dirty) g_main_context_iteration(nullptr,TRUE);
    require(ui.hdr_levels.pixels && ui.hdr_levels.peak>0,"HDR extended histogram");
    auto hdr_settings=ui.photo.edits;
    auto hdr_pixels=ui.view.after.pixels;
    gtk_expander_set_expanded(advanced,TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.sdr_preview),TRUE);
    while(ui.view.dirty) g_main_context_iteration(nullptr,TRUE);
    require(ui.hdr_levels.pixels && hdr_settings==ui.photo.edits,"SDR preview does not edit HDR");
    gtk_expander_set_expanded(advanced,FALSE);
    while(ui.view.dirty) g_main_context_iteration(nullptr,TRUE);
    require(!gtk_check_button_get_active(GTK_CHECK_BUTTON(ui.sdr_preview)) &&
            ui.view.after.pixels==hdr_pixels && ui.photo.edits==hdr_settings,"collapsed SDR preview must restore HDR");
    const auto initial=ui.photo.edits;
    ui.local.draft.kind=dd::LocalKind::brush;
    ui.local.draft.exposure=.5f;
    require(ui.local.begin({.3f,.3f},128,96),"brush begins");
    ui.local.update({.5f,.6f}); ui.cancel_mask(); ui.local.end();
    require(ui.photo.edits==initial,"cancel stroke");
    require(ui.local.begin({.2f,.2f},128,96),"second stroke");
    ui.local.update({.35f,.5f}); ui.local.end();
    auto brushed=ui.photo.edits;
    require(brushed.locals.size()==1 && brushed.locals[0].path.size()==2,"brush layer");
    ui.step(-1);
    require(ui.photo.edits==initial,"undo one stroke");
    ui.step(1);
    require(ui.photo.edits==brushed && ui.persist(),"redo stroke");
    require(open_photo(a,&ui.photo).edits==brushed,"reopen local adjustments");
    require(ui.local.begin({.55f,.5f},128,96),"append brush");
    ui.local.update({.7f,.8f}); ui.local.end();
    require(ui.photo.edits.locals.size()==1 && ui.photo.edits.locals[0].parts.size()==1,"same mask on second stroke");
    ui.step(-1);
    require(ui.photo.edits==brushed,"undo only added part");
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.local.operations),3);
    require(ui.local.begin({.2f,.2f},128,96),"eraser");
    ui.local.end();
    require(ui.photo.edits.locals[0].parts.at(0).subtract,"eraser subtracts");
    ui.step(-1);
    ui.local.set_removal(true);
    require(ui.local.begin({.1f,.2f},128,96),"paint repair target first");
    ui.local.update({.2f,.4f});ui.local.end();
    auto patch=ui.photo.edits.locals.back();
    require(patch.kind==dd::LocalKind::heal && patch.a==dd::Point{.1f,.2f} && patch.source!=patch.a,"suggest source");
    require(ui.local.begin(patch.source,128,96),"drag suggested source");
    ui.local.update({.72f,.44f});ui.local.cancel();
    require(ui.photo.edits.locals.back()==patch,"cancel source positioning");
    require(ui.local.begin(patch.source,128,96),"reposition source");
    ui.local.update({.72f,.44f});ui.local.end();
    require(ui.photo.edits.locals.back().source==dd::Point{.72f,.44f},"move source without repainting");
    ui.step(-1); ui.step(-1);
    require(ui.photo.edits==brushed,"undo repair");
    ui.local.set_removal(false);
    ui.write(dir/"edited.jpg",dd::Format::jpeg); finish();
    auto result=dd::load_jpeg(dir/"edited.jpg");
    require(result.width==result.height && result.width>0,"square export after straightening");
    ui.library.filter(5,1,false);
    ui.start_batch(dir);
    finish();
    require(fs::exists(dir/"0001-a.jpg") && !fs::exists(dir/"0002-b.jpg"),"filtered batch");
    ui.library.clear_filters();
    auto c=dir/"c.jpg",d=dir/"d.jpg";
    darker.exposure=-2;
    dd::export_image(image,darker,c,dd::Format::jpeg);
    darker.exposure=-3;
    dd::export_image(image,darker,d,dd::Format::jpeg);
    ui.import({a,c,d}); finish();
    auto old_b=open_photo(b).edits;
    auto old_c=open_photo(c).edits;
    ui.transfer.select(2); ui.copy_color(false);
    ui.grid_mode(true); ui.toggle_pick(2,false); ui.toggle_pick(5,false);
    require(ui.targets()==std::vector<fs::path>({b,d}),"select B and D only");
    key(GDK_KEY_e,GDK_SHIFT_MASK);
    ui.output.update_summary();
    require(gtk_widget_get_visible(ui.grid) && ui.delivery_count()==2 &&
        std::string(gtk_label_get_text(GTK_LABEL(ui.output.summary))).find("各張裁切後原尺寸")!=std::string::npos,
        "Shift+E stays in grid and reports selected sizes independently");
    gtk_menu_button_popdown(GTK_MENU_BUTTON(ui.export_btn));
    ui.confirm_paste();
    gtk_dialog_response(GTK_DIALOG(ui.inspector),GTK_RESPONSE_ACCEPT);
    finish();
    gtk_dialog_response(GTK_DIALOG(ui.inspector),GTK_RESPONSE_CLOSE);
    auto next_b=open_photo(b).edits;
    require(next_b.saturation==71 && next_b.geometry==old_b.geometry,"selective paste preserves crop");
    require(open_photo(c).edits==old_c && open_photo(d).edits.saturation==71,"C unchanged D selected");
    require(ui.photo.edits==brushed,"source untouched");
    ui.select_visible(false); ui.toggle_pick(4,false); ui.toggle_pick(5,true);
    require(ui.targets()==std::vector<fs::path>({c,d}),"range selection");
    ui.grid_mode(false);
    ui.select(2); finish(); key(GDK_KEY_v);
    require(gtk_widget_get_visible(ui.inspector) && !ui.saved_versions.empty(),"version history after paste");
    gtk_dialog_response(GTK_DIALOG(ui.inspector),GTK_RESPONSE_CLOSE);
    key(GDK_KEY_k);
    require(gtk_widget_get_visible(ui.inspector),"information dialog");
    gtk_dialog_response(GTK_DIALOG(ui.inspector),GTK_RESPONSE_CLOSE);
    auto metadata=ui.library.metadata(b);
    metadata.latitude="24.25"; metadata.longitude="120.75"; metadata.rights="Test photographer";
    require(ui.library.describe(b,metadata),"local metadata update");
    require(!ui.output.settings(dd::Format::tiff16).include_gps,"location off by default");
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.output.gps),TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.output.copyright_info),TRUE);
    ui.write(dir/"tagged.tif",dd::Format::tiff16);finish();
    auto tagged=dd::load_image(dir/"tagged.tif");
    require(tagged.input==dd::Input::tiff && tagged.metadata.gps && tagged.metadata.copyright==metadata.rights &&
        std::abs(tagged.metadata.latitude-24.25)<.0001,"include only chosen metadata");
    ui.write_original(dir/"original.jpg"); finish();
    require(file_identity(dir/"original.jpg")==file_identity(b),"original copy identical");
    ui.go(0);
    gtk_expander_set_expanded(advanced,TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.hdr),TRUE);
    gtk_check_button_set_active(GTK_CHECK_BUTTON(ui.sdr_preview),TRUE);
    ui.go(9); ui.go(12); settle_layout();
    auto* gallery=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(ui.profile_scroll));
    auto* sidebar=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(ui.scroll));
    gtk_adjustment_set_value(gallery,1500);
    auto offset=gtk_adjustment_get_value(gallery);
    ui.import({dir/"unreadable.jpg"}); finish(); settle_layout();
    require(offset>0 && ui.tab==12 && ui.photo.source==b && gtk_adjustment_get_value(gallery)==offset,
            "failed import moved the film browser");
    ui.select(1); finish();
    require(ui.tab==12 && ui.photo.source==a,"switching thumbnails reset the active tool");
    require(ui.photo.edits.hdr && !gtk_check_button_get_active(GTK_CHECK_BUTTON(ui.sdr_preview)),
            "temporary SDR preview leaked to another HDR photo");
    ui.import({dir/"edited.jpg"}); finish(); settle_layout();
    require(ui.photo.source==dir/"edited.jpg" && ui.tab==0 && ui.profile_return==0 &&
            !gtk_expander_get_expanded(advanced) &&
            gtk_adjustment_get_value(sidebar)==0 && gtk_adjustment_get_value(gallery)==0 &&
            gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(ui.nav[0])),"new import retained film browser state");
    gtk_window_destroy(GTK_WINDOW(ui.window));
    g_object_unref(app);
    fs::remove_all(dir);
}
