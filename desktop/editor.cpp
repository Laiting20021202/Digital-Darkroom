#include "style.hpp"
#include "view.hpp"

#include <array>
#include <cstdio>
#include <future>
#include <optional>
#include <utility>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {
GtkWidget* box(GtkWidget* parent, int spacing=0, bool vertical=false) {
    GtkWidget* w=gtk_box_new(vertical ? GTK_ORIENTATION_VERTICAL : GTK_ORIENTATION_HORIZONTAL,spacing);
    if(parent) gtk_box_append(GTK_BOX(parent),w);
    return w;
}
GtkWidget* add(GtkWidget* parent, GtkWidget* child, const char* style=nullptr, bool expand=false) {
    if (style) gtk_widget_add_css_class(child,style);
    gtk_widget_set_hexpand(child,expand);
    gtk_box_append(GTK_BOX(parent),child);
    return child;
}
GtkWidget* label(GtkWidget* parent, const char* text,const char* style,bool expand=false) {
    auto* w=add(parent,gtk_label_new(text),style,expand);
    gtk_label_set_xalign(GTK_LABEL(w),0);
    return w;
}
void text(GtkWidget* w, const std::string& s) { gtk_label_set_text(GTK_LABEL(w),s.c_str()); }
GtkWidget* button(GtkWidget* parent, const char* icon, const char* title, const char* tip,
                  GCallback callback, gpointer data, const char* css=nullptr, bool toggle=false) {
    auto* b=add(parent,toggle?gtk_toggle_button_new():gtk_button_new(),css);
    auto* line=box(nullptr,7);
    if (icon) add(line,gtk_image_new_from_icon_name(icon));
    if (title) label(line,title,nullptr);
    gtk_button_set_child(GTK_BUTTON(b),line);
    gtk_widget_set_tooltip_text(b,tip);
    gtk_accessible_update_property(GTK_ACCESSIBLE(b),GTK_ACCESSIBLE_PROPERTY_LABEL,tip,-1);
    g_signal_connect(b,"clicked",callback,data);
    return b;
}
void logo(GtkDrawingArea*, cairo_t* cr, int w, int h, gpointer) {
    cairo_translate(cr,w*.5,h*.5);
    cairo_scale(cr, std::min(w,h)/32.,std::min(w,h)/32.);
    cairo_set_source_rgb(cr,.65,.93,.83);
    for(int i=0;i<6;++i) {
        cairo_move_to(cr,-6.7,-13.4);
        cairo_line_to(cr,6.8,-13.4);
        cairo_line_to(cr,3,-6.8);
        cairo_line_to(cr,-10.5,-6.8);
        cairo_close_path(cr); cairo_fill(cr);
        cairo_rotate(cr,G_PI/3);
    }
}

struct Editor {
    GtkWidget *window{}, *panel{}, *canvas{}, *chart{}, *file{}, *info{}, *status{}, *welcome{};
    GtkWidget *open{}, *export_btn{}, *compare{}, *fit{}, *zoom{}, *undo{}, *redo{}, *reset{};
    GtkWidget *overlay{}, *message{}, *spinner{}, *hist_label{};
    std::array<GtkWidget*,std::size(controls)> sliders{}, values{};
    Session photo;
    View view;
    std::vector<dd::Edits> history;
    size_t pos=0;
    bool busy=false, updating=false, unsaved=false;
    int changing=-1;
    guint save_timer=0, message_timer=0;
    double dragx=0,dragy=0;
    std::future<Session> loading;
    std::future<void> writing;
    fs::path start_path, destination;
    std::optional<dd::Format> format;

    void notify(const std::string& s, bool error=false) {
        if(message_timer) g_source_remove(std::exchange(message_timer,0));
        if(error) gtk_widget_add_css_class(message,"error");
        else gtk_widget_remove_css_class(message,"error");
        text(message,s);
        gtk_widget_set_visible(message,!s.empty());
        if(!s.empty() && !busy) message_timer=g_timeout_add(error?6500:3200,[](gpointer p)->gboolean {
            auto& e=*static_cast<Editor*>(p);
            gtk_widget_set_visible(e.message,false);
            e.message_timer=0;
            return G_SOURCE_REMOVE;
        },this);
    }

    void sync_buttons() {
        bool has=photo.original.width>0, ready=has&&!busy;
        gtk_widget_set_sensitive(open,!busy);
        for (auto* w: {panel,compare,fit,zoom,export_btn}) gtk_widget_set_sensitive(w,ready);
        gtk_widget_set_sensitive(undo,ready && pos>0);
        gtk_widget_set_sensitive(redo,ready && pos+1<history.size());
        gtk_widget_set_sensitive(reset,ready && photo.edits!=dd::Edits{});
        gtk_widget_set_visible(welcome,!has&&!busy);
        gtk_widget_set_visible(spinner,busy);
        if(busy) gtk_spinner_start(GTK_SPINNER(spinner));
        else gtk_spinner_stop(GTK_SPINNER(spinner));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(fit),!view.zoom);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(zoom),view.zoom);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(compare),view.compare);
        gtk_widget_set_cursor_from_name(canvas,view.compare?"col-resize":view.zoom?"grab":"default");
        text(hist_label,view.zoom?"目前範圍":"RGB");
    }

    void refresh() {
        updating=true;
        for(size_t i=0;i<sliders.size();++i) {
            float v=photo.edits.*controls[i].field;
            gtk_range_set_value(GTK_RANGE(sliders[i]),v);
            char buf[24];
            std::snprintf(buf,sizeof(buf),i==0?(v?"%+.2f":"%.2f"):(v?"%+.0f":"%.0f"),v);
            gtk_button_set_label(GTK_BUTTON(values[i]),buf);
            if(v) gtk_widget_add_css_class(values[i],"changed");
            else gtk_widget_remove_css_class(values[i],"changed");
        }
        updating=false;
        view.dirty=true;
        gtk_widget_queue_draw(canvas);
        sync_buttons();
    }

    bool persist() {
        if(save_timer) g_source_remove(std::exchange(save_timer,0));
        changing=-1;
        if(unsaved) {
            unsaved=!save_edits(photo);
            if(unsaved) notify("無法儲存編輯紀錄，請檢查磁碟空間與權限",true);
        }
        text(status,unsaved?"編輯尚未儲存":photo.original.width?"本機編輯":"");
        return !unsaved;
    }

    void edit(dd::Edits edits, int index=-1) {
        if (busy || !photo.original.width || updating || edits==photo.edits) return;
        history.resize(pos+1);
        if(index<0 || changing!=index) {
            if(history.size()>=200) history.erase(history.begin());
            history.push_back(edits);
            pos=history.size()-1;
        } else history[pos]=edits;
        photo.edits=edits;
        changing=index;
        unsaved=true;
        if(save_timer) g_source_remove(save_timer);
        save_timer=g_timeout_add(400,[](gpointer p)->gboolean {
            auto& e=*static_cast<Editor*>(p);
            e.save_timer=0; e.persist();
            return G_SOURCE_REMOVE;
        },this);
        text(status,"儲存中…");
        refresh();
    }

    void step(int direction) {
        if(busy || history.empty() || (direction<0?pos==0:pos+1>=history.size())) return;
        if(direction<0) --pos; else ++pos;
        photo.edits=history[pos];
        unsaved=true; persist(); refresh();
    }

    void set_zoom(bool value) {
        view.zoom=value; view.cx=view.cy=.5; refresh();
    }

    void toggle_compare() {
        view.compare=!view.compare;
        view.split=.5;
        refresh();
        notify(view.compare?"左側原圖　  右側調整後　 ·　 拖曳分隔線比較":"");
    }

    void start(bool reading) {
        busy=true;
        sync_buttons();
        notify(reading?"正在讀取相片…":"正在匯出全尺寸相片…");
        g_timeout_add(32,[](gpointer p)->gboolean {
            auto& e=*static_cast<Editor*>(p);
            return e.finish();
        },this);
    }

    void load(const fs::path& path) {
        if(busy || !persist()) return;
        loading=std::async(std::launch::async,[this,path]{ return open_photo(path,&photo); });
        start(true);
    }

    void write(const fs::path& path, dd::Format f) {
        if(busy || !photo.original.width) return;
        destination=path;
        writing=std::async(std::launch::async,[this,path,f,edits=photo.edits] {
            dd::export_image(photo.original,edits,path,f);
        });
        start(false);
    }

    gboolean finish() {
        bool reading=loading.valid();
        if((reading ? loading.wait_for(0s) : writing.wait_for(0s))!=std::future_status::ready)
            return G_SOURCE_CONTINUE;
        busy=false;
        try {
            if(reading) {
                photo=loading.get();
                view=View{};
                pos=0; history={photo.edits};
                auto* name=g_filename_display_basename(photo.source.c_str());
                text(file,name);
                gtk_widget_set_tooltip_text(file,name);
                g_free(name);
                text(info,std::string(photo.jpeg?"JPEG":"RAW")+"    "+std::to_string(photo.original.width)+
                          " × "+std::to_string(photo.original.height)+"    ·    sRGB");
                persist(); refresh(); notify("");
            } else {
                writing.get();
                auto* name=g_filename_display_name(destination.c_str());
                notify(std::string("已匯出至　")+name); g_free(name);
            }
        } catch(const std::exception& e) {
            notify(e.what(),true);
        }
        sync_buttons();
        return G_SOURCE_REMOVE;
    }

    void choose(std::optional<dd::Format> out={}) {
        if(busy || (out && !photo.original.width)) return;
        format=out;
        const bool jpeg=out==dd::Format::jpeg;
        auto* chooser=gtk_file_chooser_native_new(!out?"開啟 RAW 或 JPEG 相片":jpeg?"匯出 JPEG · sRGB":"匯出 16 位元 TIFF · sRGB",
            GTK_WINDOW(window),out?GTK_FILE_CHOOSER_ACTION_SAVE:GTK_FILE_CHOOSER_ACTION_OPEN,
            out?"匯出":"開啟","取消");
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser),TRUE);
        if(out) {
            std::string filename=photo.source.stem().string()+"-edited"+(jpeg?".jpg":".tif");
            gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(chooser),filename.c_str());
        } else {
            auto* filter=gtk_file_filter_new();
            gtk_file_filter_set_name(filter,"RAW 與 JPEG 相片");
            for(const char* ext: {"jpg","jpeg","arw","nef","nrw","cr2","cr3","dng","orf","rw2","raf","pef","srw","raw","rwl"})
                gtk_file_filter_add_suffix(filter,ext);
            gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser),filter);
            auto* all=gtk_file_filter_new();
            gtk_file_filter_set_name(all,"全部檔案");
            gtk_file_filter_add_pattern(all,"*");
            gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser),all);
        }
        g_signal_connect(chooser,"response",G_CALLBACK(+[](GtkNativeDialog* d,int result,Editor* e){
            if(result==GTK_RESPONSE_ACCEPT) {
                auto* f=gtk_file_chooser_get_file(GTK_FILE_CHOOSER(d));
                auto* path=f?g_file_get_path(f):nullptr;
                if(!path) e->notify("請選擇本機檔案",true);
                else if(!e->format) e->load(path);
                else {
                    fs::path target=path;
                    bool jpeg=e->format==dd::Format::jpeg;
                    auto ext=target.extension().string();
                    for(auto& c:ext) c=g_ascii_tolower(c);
                    if(jpeg?(ext!=".jpg"&&ext!=".jpeg"):(ext!=".tif"&&ext!=".tiff"))
                        target+=jpeg?".jpg":".tif";
                    e->write(target,*e->format);
                }
                g_free(path);
                if(f) g_object_unref(f);
            }
            g_object_unref(d);
        }),this);
        gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
    }

    void header() {
        auto* handle=gtk_window_handle_new();
        auto* bar=box(nullptr,9);
        gtk_widget_add_css_class(bar,"bar");
        gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle),bar);
        gtk_window_set_titlebar(GTK_WINDOW(window),handle);
        auto* mark=add(bar,gtk_drawing_area_new());
        gtk_widget_set_size_request(mark,31,31);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(mark),logo,nullptr,nullptr);
        auto* brand=label(bar,"數位暗房","brand");
        gtk_widget_set_tooltip_text(brand,"Digital Darkroom " DD_VERSION);
        gtk_widget_set_margin_end(brand,13);
        open=button(bar,"document-open-symbolic","開啟相片","開啟相片  Ctrl+O",
                    G_CALLBACK(+[](GtkButton*,Editor* e){e->choose();}),this);
        file=label(bar,"","file",true);
        gtk_label_set_ellipsize(GTK_LABEL(file),PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_xalign(GTK_LABEL(file),.5);
        undo=button(bar,"edit-undo-symbolic",nullptr,"復原  Ctrl+Z",
                    G_CALLBACK(+[](GtkButton*,Editor* e){e->step(-1);}),this,"flat");
        redo=button(bar,"edit-redo-symbolic",nullptr,"重做  Ctrl+Shift+Z",
                    G_CALLBACK(+[](GtkButton*,Editor* e){e->step(1);}),this,"flat");
        compare=button(bar,"view-dual-symbolic","比較","分隔比較原圖與調整結果  \\",
                       G_CALLBACK(+[](GtkButton*,Editor* e){e->toggle_compare();}),this,nullptr,true);
        export_btn=add(bar,gtk_menu_button_new(),"export");
        auto* line=box(nullptr,8);
        add(line,gtk_image_new_from_icon_name("document-save-symbolic"));
        label(line,"匯出",nullptr);
        add(line,gtk_image_new_from_icon_name("pan-down-symbolic"));
        gtk_menu_button_set_child(GTK_MENU_BUTTON(export_btn),line);
        gtk_widget_set_tooltip_text(export_btn,"匯出全尺寸相片  Ctrl+E");
        auto* pop=gtk_popover_new();
        auto* choices=box(nullptr,5,true);
        gtk_popover_set_child(GTK_POPOVER(pop),choices);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(export_btn),pop);
        button(choices,nullptr,"JPEG    ·    sRGB  95%","匯出 JPEG",
               G_CALLBACK(+[](GtkButton*,Editor* e){
                   gtk_menu_button_popdown(GTK_MENU_BUTTON(e->export_btn));
                   e->choose(dd::Format::jpeg);
               }),this,"flat");
        button(choices,nullptr,"TIFF    ·    16 位元","匯出 TIFF",
               G_CALLBACK(+[](GtkButton*,Editor* e){
                   gtk_menu_button_popdown(GTK_MENU_BUTTON(e->export_btn));
                   e->choose(dd::Format::tiff16);
               }),this,"flat");
        add(bar,gtk_window_controls_new(GTK_PACK_END));
    }

    void sidebar(GtkWidget* parent) {
        auto* scroll=add(parent,gtk_scrolled_window_new(),"side");
        gtk_widget_set_size_request(scroll,312,-1);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
        panel=box(nullptr,0,true);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),panel);
        auto* section=box(panel,11,true);
        gtk_widget_add_css_class(section,"group");
        auto* top=box(section,6);
        label(top,"直方圖","heading",true);
        hist_label=label(top,"RGB","smallcaps");
        chart=add(section,gtk_drawing_area_new(),"chart");
        gtk_widget_set_size_request(chart,-1,92);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(chart),
            [](GtkDrawingArea*,cairo_t* cr,int w,int h,gpointer p){
                static_cast<Editor*>(p)->view.after.chart(cr,w,h);
            },this,nullptr);
        for(int i=0;i<8;++i) {
            if (i%4==0) {
                section=box(panel,3,true);
                gtk_widget_add_css_class(section,"group");
                auto* row=box(section,8);
                gtk_widget_set_margin_bottom(row,8);
                add(row,gtk_image_new_from_icon_name(i?"color-select-symbolic":"display-brightness-symbolic"),"accent");
                label(row,i?"色彩":"光線","heading",true);
            }
            auto* row=box(section,0);
            label(row,controls[i].label,"caption",true);
            values[i]=button(row,nullptr,"0","點一下回復預設值",
                G_CALLBACK(+[](GtkButton* b,Editor* e){
                    for(size_t k=0;k<e->values.size();++k)
                        if(e->values[k]==GTK_WIDGET(b)) gtk_range_set_value(GTK_RANGE(e->sliders[k]),0);
                }),this,"number");
            auto* slider=add(section,gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,
                            i?-100:-5,i?100:5,i?1.:.05),"slider");
            sliders[i]=slider;
            gtk_widget_add_css_class(slider,controls[i].key);
            gtk_scale_set_draw_value(GTK_SCALE(slider),FALSE);
            gtk_scale_set_has_origin(GTK_SCALE(slider),FALSE);
            gtk_range_set_round_digits(GTK_RANGE(slider),i?0:2);
            gtk_accessible_update_property(GTK_ACCESSIBLE(slider),GTK_ACCESSIBLE_PROPERTY_LABEL,controls[i].label,-1);
            g_signal_connect(slider,"value-changed",G_CALLBACK(+[](GtkRange* range,Editor* e){
                if(e->updating) return;
                for(size_t k=0;k<e->sliders.size();++k)
                    if(e->sliders[k]==GTK_WIDGET(range)) {
                        auto edits=e->photo.edits;
                        edits.*controls[k].field=float(gtk_range_get_value(range));
                        e->edit(edits,int(k));
                    }
            }),this);
        }
        reset=button(panel,"edit-undo-symbolic","重設所有調整","重設此相片的調整",
                     G_CALLBACK(+[](GtkButton*,Editor* e){e->edit({});}),this,"flat");
        gtk_widget_set_halign(reset,GTK_ALIGN_CENTER);
        gtk_widget_set_margin_top(reset,10);
        gtk_widget_set_margin_bottom(reset,10);
    }

    void stage(GtkWidget* parent) {
        auto* column=box(parent,0,true);
        gtk_widget_set_hexpand(column,TRUE);
        overlay=add(column,gtk_overlay_new());
        gtk_widget_set_vexpand(overlay,TRUE);
        canvas=gtk_drawing_area_new();
        gtk_overlay_set_child(GTK_OVERLAY(overlay),canvas);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(canvas),
            [](GtkDrawingArea*,cairo_t* cr,int w,int h,gpointer p){
                auto& e=*static_cast<Editor*>(p);
                e.view.draw(cr,w,h,e.photo,e.chart,gtk_widget_get_scale_factor(e.canvas));
            },this,nullptr);
        welcome=box(nullptr,13,true);
        gtk_widget_set_halign(welcome,GTK_ALIGN_CENTER);
        gtk_widget_set_valign(welcome,GTK_ALIGN_CENTER);
        auto* mark=add(welcome,gtk_drawing_area_new());
        gtk_widget_set_size_request(mark,58,58);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(mark),logo,nullptr,nullptr);
        auto* intro=label(welcome,"拖入相片開始編輯","welcome");
        gtk_label_set_xalign(GTK_LABEL(intro),.5);
        label(welcome,"JPEG  ·  Bayer RAW  ·  DNG","muted");
        auto* get=button(welcome,"document-open-symbolic","選擇相片","開啟相片",
                         G_CALLBACK(+[](GtkButton*,Editor* e){e->choose();}),this,"primary");
        gtk_widget_set_halign(get,GTK_ALIGN_CENTER);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay),welcome);
        message=gtk_label_new("");
        gtk_widget_add_css_class(message,"notice");
        gtk_label_set_wrap(GTK_LABEL(message),TRUE);
        gtk_label_set_wrap_mode(GTK_LABEL(message),PANGO_WRAP_WORD_CHAR);
        gtk_label_set_max_width_chars(GTK_LABEL(message),60);
        gtk_widget_set_halign(message,GTK_ALIGN_CENTER);
        gtk_widget_set_valign(message,GTK_ALIGN_END);
        gtk_widget_set_visible(message,FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay),message);

        auto* bar=box(column,5);
        gtk_widget_add_css_class(bar,"foot");
        info=label(bar,"","muted");
        spinner=add(bar,gtk_spinner_new());
        status=label(bar,"","muted",true);
        gtk_widget_set_margin_start(status,7);
        gtk_label_set_ellipsize(GTK_LABEL(status),PANGO_ELLIPSIZE_END);
        fit=button(bar,"zoom-fit-best-symbolic","符合視窗","顯示完整相片",
                   G_CALLBACK(+[](GtkButton*,Editor* e){e->set_zoom(false);}),this,"flat",true);
        zoom=button(bar,nullptr,"100%","檢視原始像素，拖曳平移",
                   G_CALLBACK(+[](GtkButton*,Editor* e){e->set_zoom(true);}),this,"flat",true);
        auto* drag=gtk_gesture_drag_new();
        g_signal_connect(drag,"drag-begin",G_CALLBACK(+[](GtkGestureDrag*,double x,double,Editor* e){
            e->dragx=e->view.compare?x:e->view.cx;
            e->dragy=e->view.cy;
        }),this);
        g_signal_connect(drag,"drag-update",G_CALLBACK(+[](GtkGestureDrag*,double dx,double dy,Editor* e){
            auto& v=e->view;
            if(e->busy || !v.width) return;
            if(v.compare) v.split=std::clamp((e->dragx+dx-v.left)/v.width,.02,.98);
            else if(v.zoom) {
                v.cx=std::clamp(e->dragx-dx*v.density/e->photo.original.width,0.,1.);
                v.cy=std::clamp(e->dragy-dy*v.density/e->photo.original.height,0.,1.);
                v.dirty=true;
            }
            gtk_widget_queue_draw(e->canvas);
        }),this);
        gtk_widget_add_controller(canvas,GTK_EVENT_CONTROLLER(drag));
        auto* drop=gtk_drop_target_new(G_TYPE_FILE,GDK_ACTION_COPY);
        g_signal_connect(drop,"drop",G_CALLBACK(+[](GtkDropTarget*,const GValue* val,double,double,Editor* e)->gboolean {
            if(e->busy) return FALSE;
            char* p=g_file_get_path(G_FILE(g_value_get_object(val)));
            if(!p) return FALSE;
            e->load(p); g_free(p); return TRUE;
        }),this);
        gtk_widget_add_controller(column,GTK_EVENT_CONTROLLER(drop));
    }

    void activate(GtkApplication* app) {
        g_object_set(gtk_settings_get_default(),"gtk-application-prefer-dark-theme",TRUE,nullptr);
        window=gtk_application_window_new(app);
        gtk_window_set_title(GTK_WINDOW(window),"數位暗房 · Digital Darkroom");
        gtk_window_set_default_size(GTK_WINDOW(window),1360,860);
        gtk_widget_set_size_request(window,850,520);
        gtk_widget_add_css_class(window,"darkroom");
        auto* css=gtk_css_provider_new();
        gtk_css_provider_load_from_data(css,theme,-1);
        gtk_style_context_add_provider_for_display(gtk_widget_get_display(window),GTK_STYLE_PROVIDER(css),
                                                  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        g_object_unref(css);
        header();
        auto* body=box(nullptr);
        gtk_window_set_child(GTK_WINDOW(window),body);
        stage(body);
        sidebar(body);
        auto* keys=gtk_event_controller_key_new();
        g_signal_connect(keys,"key-pressed",G_CALLBACK(+[](GtkEventControllerKey*,guint key,guint,
                                                           GdkModifierType mods,Editor* e)->gboolean {
            if(e->busy) return FALSE;
            bool ctrl=mods&GDK_CONTROL_MASK;
            key=gdk_keyval_to_lower(key);
            if(ctrl && key==GDK_KEY_o) e->choose();
            else if(!e->photo.original.width) return FALSE;
            else if(ctrl && key==GDK_KEY_e) e->choose(dd::Format::jpeg);
            else if(ctrl && key==GDK_KEY_z) e->step((mods&GDK_SHIFT_MASK)?1:-1);
            else if(ctrl && key==GDK_KEY_y) e->step(1);
            else if(key==GDK_KEY_backslash) e->toggle_compare();
            else if(key==GDK_KEY_Escape && e->view.compare) e->toggle_compare();
            else if(key==GDK_KEY_1 || key==GDK_KEY_0) e->set_zoom(key==GDK_KEY_1);
            else return FALSE;
            return TRUE;
        }),this);
        gtk_widget_add_controller(window,keys);
        g_signal_connect(window,"close-request",G_CALLBACK(+[](GtkWindow*,Editor* e)->gboolean {
            if(e->busy) { e->notify("正在處理相片，完成後即可關閉"); return TRUE; }
            if (e->persist()) return FALSE;
            auto* dialog=gtk_message_dialog_new(GTK_WINDOW(e->window),GTK_DIALOG_MODAL,
                GTK_MESSAGE_WARNING,GTK_BUTTONS_NONE,"編輯紀錄尚未儲存");
            gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(dialog),
                "原始相片未變更。請檢查儲存空間或權限，重試儲存，或放棄未儲存的調整。");
            gtk_dialog_add_buttons(GTK_DIALOG(dialog),"取消",GTK_RESPONSE_CANCEL,
                                  "放棄並關閉",GTK_RESPONSE_REJECT,"重試儲存",GTK_RESPONSE_ACCEPT,nullptr);
            gtk_dialog_set_default_response(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT);
            g_signal_connect(dialog,"response",G_CALLBACK(+[](GtkDialog* d,int choice,Editor* ed){
                gtk_window_destroy(GTK_WINDOW(d));
                if(choice==GTK_RESPONSE_REJECT || (choice==GTK_RESPONSE_ACCEPT && ed->persist()))
                    gtk_window_destroy(GTK_WINDOW(ed->window));
            }),e);
            gtk_window_present(GTK_WINDOW(dialog));
            return TRUE;
        }),this);
        refresh();
        gtk_window_present(GTK_WINDOW(window));
        if(!start_path.empty()) load(start_path);
    }
};
} // namespace

int main(int argc,char** argv) {
    if(argc>2) { std::fprintf(stderr,"Usage: digital-darkroom [photo]\n"); return 2; }
    if(argc==2 && std::string_view(argv[1])=="--version") { std::puts(DD_VERSION); return 0; }
    Editor editor;
    if(argc==2) editor.start_path=argv[1];
    g_set_application_name("數位暗房");
    auto* app=gtk_application_new("io.github.Laiting20021202.DigitalDarkroom",G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app,"activate",G_CALLBACK(+[](GtkApplication* a,Editor* e){e->activate(a);}),&editor);
    int result=g_application_run(G_APPLICATION(app),1,argv);
    g_object_unref(app);
    return result;
}
