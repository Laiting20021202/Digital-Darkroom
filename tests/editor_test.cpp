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
    gtk_drop_down_set_selected(GTK_DROP_DOWN(ui.profile_choice),1);
    require(ui.photo.edits.look==dd::Look::color,"profile choice");
    ui.step(-1); ui.go(0);
    auto stable=ui.photo.edits;
    ui.auto_adjust();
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
    ui.select(2); finish();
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
    ui.write(dir/"edited.jpg",dd::Format::jpeg); finish();
    auto result=dd::load_jpeg(dir/"edited.jpg");
    require(result.width==result.height && result.width>0,"square export after straightening");
    ui.library.filter(5,1,false);
    ui.start_batch(dir);
    finish();
    require(fs::exists(dir/"0001-a.jpg") && !fs::exists(dir/"0002-b.jpg"),"filtered batch");
    gtk_window_destroy(GTK_WINDOW(ui.window));
    g_object_unref(app);
    fs::remove_all(dir);
}
