#pragma once

#include "style.hpp"
#include "light.hpp"
#include "glass.hpp"
#include "film_style.hpp"
#include "preview.hpp"
#include "view.hpp"
#include "color.hpp"
#include "adjust.hpp"
#include "local_panel.hpp"
#include "filmstrip.hpp"
#include "library.hpp"
#include "batch.hpp"
#include "selection.hpp"
#include "presets.hpp"
#include "export_panel.hpp"

#include <array>
#include <cstdio>
#include <deque>
#include <future>
#include <optional>
#include <utility>

namespace fs = std::filesystem;
using namespace std::chrono_literals;

namespace {
void brand_ink(GtkDrawingArea* area,cairo_t* cr) {
    auto* root=gtk_widget_get_root(GTK_WIDGET(area));
    if(root && gtk_widget_has_css_class(GTK_WIDGET(root),"light")) cairo_set_source_rgb(cr,.09,.09,.10);
    else cairo_set_source_rgb(cr,.96,.96,.95);
}

void wordmark(GtkDrawingArea* area,cairo_t* cr,int w,int h,gpointer) {
    // A fixed vector logo keeps the signature intact on machines without the font.
    static constexpr int16_t path[]={
        #include "lettering.inc"
    };
    const double scale=std::min((w-4)/9000.,(h-4)/1558.);
    if(scale<=0) return;
    cairo_translate(cr,(w-9000*scale)/2,(h-1558*scale)/2);
    cairo_scale(cr,scale,scale);
    for(auto* p=path;p<std::end(path);) {
        switch(*p++) {
            case CAIRO_PATH_MOVE_TO: cairo_move_to(cr,p[0],p[1]); p+=2; break;
            case CAIRO_PATH_LINE_TO: cairo_line_to(cr,p[0],p[1]); p+=2; break;
            case CAIRO_PATH_CURVE_TO: cairo_curve_to(cr,p[0],p[1],p[2],p[3],p[4],p[5]); p+=6; break;
            case CAIRO_PATH_CLOSE_PATH: cairo_close_path(cr); break;
        }
    }
    brand_ink(area,cr);
    cairo_set_line_join(cr,CAIRO_LINE_JOIN_ROUND);
    cairo_set_line_width(cr,34);
    cairo_stroke_preserve(cr);
    cairo_fill(cr);
}

void logo(GtkDrawingArea* icon, cairo_t* cr, int w, int h, gpointer) {
    cairo_translate(cr,w*.5,h*.5);
    cairo_scale(cr, std::min(w,h)/32.,std::min(w,h)/32.);
    brand_ink(icon,cr);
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
    std::array<ColorSlider,15> sliders;
    GtkWidget *upgrade{}, *clip{}, *transfer_button{}, *wb{};
    Transfer transfer;
    std::array<ColorSlider,8> effects;
    int picker=-1, picked=-1;
    float pick_start=0;
    Preview pending;
    bool dragging=false, sampling=false;
    GtkWidget *tabs{}, *pages{}, *tools{}, *crop_button{}, *ratio{}, *angle{}, *angle_value{};
    GtkWidget *previous{}, *next{}, *count{}, *film_button{}, *scroll{};
    int tab=0;
    ColorPanel color;
    LocalPanel local;
    double start_x=0,start_y=0;
    bool painting=false;
    bool local_active() const {
        return (tab==5 || tab==11) && !reviewing && !view.cropping && !view.compare && photo.original.width && picker<0;
    }
    dd::Point local_point(double x,double y) const {
        const auto& im=photo.original;
        auto dims=dd::output_size(im,photo.edits.geometry);
        auto [a,b]=dd::source_xy(im,photo.edits.geometry,
            view.origin_x+(x-view.left)/view.width*(view.zoom?view.after.width:dims.width)-.5,
            view.origin_y+(y-view.top)/view.height*(view.zoom?view.after.height:dims.height)-.5);
        return {float((a+.5)/im.width),float((b+.5)/im.height)};
    }
    void cancel_mask() {
        if(cancel_stroke) gtk_widget_set_visible(cancel_stroke,FALSE);
        painting=false;
        local.cancel();
    }
    Filmstrip film;
    Library library;
    Presets presets;
    std::optional<dd::Edits> audition_edits;

    void show_audition(std::optional<dd::Edits> next) {
        if(!photo.original.width || !canvas || busy || view.cropping) return;
        clear_hold();
        audition_edits=std::move(next);
        redraw();
        sync_buttons();
    }
    void cancel_draft() {
        if(natural_goal) end_natural(false);
        if(presets.auditioning()) presets.cancel_look();
    }
    bool pending_draft() {
        if(!audition_edits) return false;
        notify("請先套用或取消預覽");
        return true;
    }
    GtkWidget *catalog{}, *stop_batch{};
    Batch queue;
    size_t batch_total=0;
    ExportPanel output;
    dd::ExportOptions batch_settings;
    std::array<ColorSlider,3> perspective;
    static constexpr float dd::Geometry::*transform_fields[]={&dd::Geometry::vertical,
        &dd::Geometry::horizontal,&dd::Geometry::aspect};
    ColorSlider headroom;
    GtkWidget *hdr{}, *advanced_light{};
    bool batch_match=false;
    size_t current=size_t(-1), requested=0;
    Session photo;
    View view;
    std::vector<dd::Edits> history;
    size_t pos=0;
    struct Recent {
        fs::path recipe;
        std::vector<dd::Edits> history;
        size_t pos;
    };
    std::deque<Recent> recent;
    std::optional<dd::Edits> copied;
    bool busy=false, updating=false, unsaved=false, new_import=false;
    int changing=-1;
    guint save_timer=0, message_timer=0, preview_timer=0;
    double dragx=0,dragy=0;
    std::future<Session> loading;
    std::future<void> writing;
    std::future<Batch::Result> batch_job;
    std::vector<fs::path> start_paths;
    fs::path destination;
    std::optional<dd::Format> format;

    #include "appearance.inc"
    #include "compact.inc"
    #include "workspace.inc"
    #include "organize.inc"
    #include "multiselect.inc"
    #include "delivery.inc"
    #include "profiles.inc"
    #include "natural.inc"
    #include "parametric.inc"
    #include "detail_tools.inc"
    #include "guides.inc"

    ~Editor() {
        if(hold_timer) g_source_remove(hold_timer);
        stop_preview();
        if(save_timer) g_source_remove(save_timer);
        if(message_timer) g_source_remove(message_timer);
    }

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
        bool has=photo.original.width>0, ready=has&&!busy&&!view.cropping&&!gtk_widget_get_visible(grid);
        gtk_widget_set_sensitive(open,!busy&&!view.cropping);
        gtk_widget_set_sensitive(view_actions,ready);
        for(auto* action:{prev_light,prev_all})
            gtk_widget_set_sensitive(action,previous_settings.has_value() && !audition_edits);
        gtk_widget_set_sensitive(catalog,!busy&&!view.cropping);
        gtk_widget_set_visible(stop_batch,batch_job.valid() || selection_job.valid());
        gtk_widget_set_sensitive(grid,!busy);
        gtk_widget_set_sensitive(panel,has&&!busy);
        gtk_widget_set_sensitive(transfer.paste,copied.has_value());
        gtk_widget_set_visible(upgrade,has&&photo.edits.process<current_process&&!view.cropping);
        gtk_widget_set_visible(transfer_button,!view.cropping);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(clip),view.clipping);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(wb),picker==3);
        color.set_target(picker==3?-1:picker);
        gtk_widget_set_visible(tabs,!view.cropping);
        gtk_widget_set_visible(tools,has && !reviewing && !gtk_widget_get_visible(stop_batch));
        gtk_widget_set_visible(gtk_widget_get_parent(wb_done),picker==3);
        gtk_widget_set_sensitive(wb_done,wb_draft.has_value());
        gtk_widget_set_sensitive(rating_bar,ready);
        gtk_widget_set_sensitive(tools,!busy);
        gtk_widget_set_sensitive(film.widget,!busy&&!view.cropping);
        gtk_widget_set_sensitive(previous,!busy && !view.cropping && film.neighbor(requested,-1)!=size_t(-1));
        gtk_widget_set_sensitive(next,!busy && !view.cropping && film.neighbor(requested,1)!=size_t(-1));
        gtk_widget_set_sensitive(film_button,!film.paths.empty());
        auto pos_in_strip=std::find(film.visible.begin(),film.visible.end(),current);
        auto number=has && film.included(current)?std::to_string(pos_in_strip-film.visible.begin()+1):"–";
        text(count,number+" / "+std::to_string(film.visible.size())+(library.filtered()?" · 篩選":""));
        for (auto* w: {compare,fit,zoom}) gtk_widget_set_sensitive(w,ready);
        gtk_widget_set_sensitive(export_btn,ready&&!audition_edits);
        gtk_widget_set_sensitive(transfer_button,!audition_edits);
        gtk_widget_set_sensitive(undo,ready && pos>0);
        gtk_widget_set_sensitive(redo,ready && pos+1<history.size());
        gtk_widget_set_visible(reset,!view.cropping);
        gtk_widget_set_sensitive(reset,ready && photo.edits!=photo.baseline);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(crop_button),view.cropping);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(film_button),gtk_widget_get_visible(film.widget));
        if(has) { dimensions(); refresh_info(); }
        gtk_widget_set_visible(welcome,!has&&!busy);
        gtk_widget_set_visible(spinner,busy);
        if(busy) gtk_spinner_start(GTK_SPINNER(spinner));
        else gtk_spinner_stop(GTK_SPINNER(spinner));
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(fit),!view.zoom);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(zoom),view.zoom);
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(compare),view.compare);
        gtk_widget_set_cursor_from_name(canvas,(picker>=0 || view.cropping || local_active())?"crosshair":view.compare?"col-resize":view.zoom?"grab":"default");
        text(hist_label,photo.edits.hdr?"HDR":view.zoom?"目前範圍":"RGB");
    }

    dd::Geometry crop_result() const {
        return view.crop.result(photo.original,gtk_drop_down_get_selected(GTK_DROP_DOWN(ratio)));
    }

    void dimensions() {
        const auto& geometry=view.cropping ? crop_result():photo.edits.geometry;
        auto size=dd::output_size(photo.original,geometry);
        static constexpr const char* kinds[]={"RAW","JPEG","PNG","TIFF"};
        auto pixels=std::to_string(size.width)+" × "+std::to_string(size.height);
        full_info=std::string(kinds[int(photo.original.input)])+"    "+pixels+
                  (photo.edits.hdr?"   ·   HDR → SDR":"")+"   ·   輸出 "+output.space_name();
        auto compact=std::to_string(size.width)+"×"+std::to_string(size.height)+" · "+output.space_name(true);
        text(info,compact_width?compact:full_info);
        gtk_widget_set_tooltip_text(info,full_info.c_str());
    }

    void stop_preview() {
        if(preview_timer) g_source_remove(std::exchange(preview_timer,0));
        pending.drain();
    }

    void redraw(bool =false) {
        if(!photo.original.width || !canvas) return;
        auto& v=view;
        int w=gtk_widget_get_width(canvas),h=gtk_widget_get_height(canvas);
        if(w<1 || h<1) { v.dirty=true; gtk_widget_queue_draw(canvas); return; }
        v.density=gtk_widget_get_scale_factor(canvas);
        auto edits=v.temporary ? *v.temporary : audition_edits ? *audition_edits : photo.edits;
        if(v.cropping) edits.geometry=v.crop.frame();
        auto full=dd::output_size(photo.original,edits.geometry);
        auto& im=v.zoom || std::max(full.width,full.height)<=1600 ? photo.original : photo.small;
        auto size=dd::output_size(im,edits.geometry);
        int x=0,y=0;
        if(v.zoom) {
            size.width=std::min(size.width,w*v.density);
            size.height=std::min(size.height,h*v.density);
            x=std::clamp(int(full.width*v.cx)-size.width/2,0,full.width-size.width);
            y=std::clamp(int(full.height*v.cy)-size.height/2,0,full.height-size.height);
            v.cx=(x+size.width*.5)/full.width; v.cy=(y+size.height*.5)/full.height;
        }
        v.origin_x=x; v.origin_y=y; v.previous_w=w; v.previous_h=h; v.dirty=true;
        auto b=audition_edits ? photo.edits : photo.baseline; b.geometry=edits.geometry;
        auto* meter=edits.hdr?&photo.small:nullptr;
        bool preview_sdr=meter && gtk_check_button_get_active(GTK_CHECK_BUTTON(sdr_preview));
        pending.submit({&im,std::move(edits),std::move(b),x,y,size.width,size.height,v.clipping,v.compare,meter,preview_sdr});
        if(!preview_timer) preview_timer=g_timeout_add(4,[](gpointer p)->gboolean {
            auto& e=*static_cast<Editor*>(p);
            auto r=e.pending.take();
            if(!r) return G_SOURCE_CONTINUE;
            e.preview_timer=0; e.view.dirty=false;
            try {
                if(r->error) std::rethrow_exception(r->error);
                e.output.monitor.convert(r->after.pixels);
                if(r->before.width) e.output.monitor.convert(r->before.pixels);
                e.hdr_levels=r->levels;
                if(r->levels.pixels) {
                    char buf[200];
                    std::snprintf(buf,sizeof buf,"全圖縮圖估計 · 超過參考白 %.2f%% · 達亮度上限 %.2f%% · 峰值 %.2f ×",
                        100.*r->levels.above_white/r->levels.pixels,100.*r->levels.clipped/r->levels.pixels,r->levels.peak);
                    gtk_widget_set_tooltip_text(e.chart,buf);
                } else gtk_widget_set_tooltip_text(e.chart,nullptr);
                e.view.after=std::move(r->after);
                gtk_widget_queue_draw(e.reflection);
                e.view.before=std::move(r->before);
                gtk_widget_queue_draw(e.chart);
                gtk_widget_queue_draw(e.canvas);
            } catch(const std::exception& err) { e.notify(err.what(),true); }
            return G_SOURCE_REMOVE;
        },this);
    }

    void refresh(bool fast=false) {
        updating=true;
        for(size_t i=0;i<sliders.size();++i) {
            auto f=i<8?controls[i].field:extra_controls[i-8].field;
            sliders[i].set(photo.edits.*f,photo.baseline.*f);
        }
        for(int i=0;i<7;++i) effects[i].set(photo.edits.*effect_controls[i].field);
        effects[7].set(photo.edits.geometry.distortion);
        gtk_check_button_set_active(GTK_CHECK_BUTTON(hdr),photo.edits.hdr);
        headroom.set(photo.edits.headroom,2);
        gtk_widget_set_sensitive(headroom.row,photo.edits.hdr);
        gtk_widget_set_sensitive(sdr_preview,photo.edits.hdr);
        if(!photo.edits.hdr) gtk_check_button_set_active(GTK_CHECK_BUTTON(sdr_preview),FALSE);
        refresh_profiles(); refresh_zones(); refresh_detail_tools();
        color.refresh(photo.edits);
        local.refresh(photo.edits);
        updating=false;
        redraw(fast);
        sync_buttons();
    }

    bool persist() {
        if(save_timer) g_source_remove(std::exchange(save_timer,0));
        if(!dragging) changing=-1;
        if(unsaved) {
            unsaved=!save_edits(photo);
            if(!unsaved) save_thumbnail(photo);
            if(unsaved) notify("無法儲存編輯紀錄，請檢查磁碟空間與權限",true);
        }
        if(photo.original.width) film.mark(current,photo);
        refresh_status();
        return !unsaved;
    }

    void edit(dd::Edits edits, int index=-1, dd::Image* recovered=nullptr) {
        if (busy || view.cropping || !photo.original.width || updating) return;
        cancel_draft();
        if(edits==photo.edits) return;
        clear_hold();
        if(wb_draft) { wb_draft.reset(); view.temporary.reset(); picker=-1; }
        if(index!=-1400 && !edits.v3 && (edits.hdr || (index>=800 && index<=808) || (index>=8 && index<15) || edits.points!=photo.edits.points || edits.grades!=photo.edits.grades ||
             edits.locals!=photo.edits.locals || edits.monochrome!=photo.edits.monochrome)) {
            notify("保留舊版顯影中。請先選「升級顯影」，可復原。");
            refresh(); return;
        }
        if(!transition(edits,recovered)) { refresh(); return; }
        history.resize(pos+1);
        if(index<0 || changing!=index) {
            if(history.size()>=200) history.erase(history.begin());
            history.push_back(edits);
            pos=history.size()-1;
        } else history[pos]=edits;
        while(pos>1 && history_bytes(history)>8*1024*1024) {
            history.erase(history.begin());
            --pos;
        }
        photo.edits=edits;
        changing=index;
        unsaved=true;
        if(save_timer) g_source_remove(save_timer);
        save_timer=g_timeout_add(400,[](gpointer p)->gboolean {
            auto& e=*static_cast<Editor*>(p);
            e.save_timer=0; e.persist();
            return G_SOURCE_REMOVE;
        },this);
        refresh_status();
        refresh(index>=0);
        if(tab==7) presets.enter_looks();
    }

    // Brush paths have variable size. Bound their aggregate undo cost as
    // well as the number of operations and previously visited photos.
    static size_t history_bytes(const std::vector<dd::Edits>& states) {
        size_t total=states.capacity()*sizeof(dd::Edits);
        for(const auto& s:states) {
            total+=s.locals.capacity()*sizeof(dd::LocalEdit);
            for(const auto& m:s.locals) total+=m.dynamic_bytes();
            for(const auto& points:s.points) total+=points.capacity()*sizeof(dd::Point);
        }
        return total;
    }

    void step(int direction) {
        if(audition_edits) { cancel_draft(); return; }
        if(busy || view.cropping || history.empty() || (direction<0?pos==0:pos+1>=history.size())) return;
        size_t target=direction<0?pos-1:pos+1;
        if(!transition(history[target])) return;
        pos=target;
        photo.edits=history[pos];
        unsaved=true; persist(); refresh();
        if(tab==7) presets.enter_looks();
    }

    void switch_photo(Session incoming) {
        finish_session();
        if(photo.lock) { previous_path=photo.source; previous_settings=photo.edits; }
        // Reuse undo only when the file on disk still matches our last edit.
        // Old photos retain settings, never pixel buffers or locks.
        if(history.size()>1) recent.push_front({photo.recipe,std::move(history),pos});
        clear_hold(); wb_draft.reset(); stop_preview(); cancel_mask(); picker=picked=-1;
        photo=std::move(incoming); local.reset_selection();
        library.select(photo.source);
        pos=0; history={photo.edits};
        auto it=std::find_if(recent.begin(),recent.end(),[&](const Recent& r){ return r.recipe==photo.recipe; });
        if(it!=recent.end()) {
            if(it->history[it->pos]==photo.edits) {
                pos=it->pos;
                history=std::move(it->history);
            }
            recent.erase(it);
        }
        size_t bytes=0,keep=0;
        for(const auto& entry:recent) {
            bytes+=history_bytes(entry.history);
            if(bytes>16*1024*1024 || keep==15) break;
            ++keep;
        }
        recent.resize(keep);
        current=requested;
        view=View{}; hdr_levels={};
        view.monitor=&output.monitor;
        begin_session();
    }

    void copy_color(bool paste) {
        if(pending_draft()) return;
        gtk_menu_button_popdown(GTK_MENU_BUTTON(transfer_button));
        if(!paste) {
            if(!transfer.capture()) { notify("請先選擇要複製的設定"); return; }
            copied=photo.edits; copied_recipe=photo.recipe;
            gtk_widget_set_sensitive(transfer.paste,TRUE);
            notify("已複製設定，可在其他相片貼上");
            return;
        }
        if(!copied) { notify("請先選取要複製的設定"); return; }
        if(copied->process!=photo.edits.process || copied->v3!=photo.edits.v3 || copied->modern!=photo.edits.modern) {
            notify("顯影版本不同，請先將兩張升級後再貼上",true); return;
        }
        auto edits=transfer.apply(*copied,photo.edits);
        edit(edits);
        notify("已貼上調色設定，保留此相片的取景");
    }

    void target(int mode) {
        cancel_draft();
        clear_hold(); wb_draft.reset(); view.temporary.reset();
        picker=mode; picked=-1;
        view.compare=false;
        if(mode<0) notify("");
        else notify(mode==3?"在相片上拖曳選取中性灰，點完成或取消":"在相片上拖曳調整，再點一次所選項目離開");
        refresh();
    }

    void auto_adjust() {
        if(busy || view.cropping || !photo.original.width || updating) return;
        auto x=photo.edits;
        try {
            if(x.process<11) { x.exposure=dd::auto_exposure(photo.small); edit(x); return; }
            // Meter the same recovered pixels we'll display. Avoid decoding twice on large RAWs.
            dd::Image recovered;
            if(photo.original.raw && photo.original.camera.valid && !x.recover)
                recovered=dd::raw_preview(photo.original,1600,x.v3,true);
            if(!dd::auto_light_color(recovered.width?recovered:photo.small,x)) {
                notify("找不到合適的調整"); return;
            }
            edit(x,-1,recovered.width?&recovered:nullptr);
        } catch(const std::exception& ex) { notify(ex.what(),true); }
    }
    void sample(double x,double y) {
        if(busy || picker<0) return;
        picked=-1;
        auto rgb=pick_linear(photo,view,x,y,picker==3);
        if(!rgb) {
            if(picker==3) notify("請改選未剪裁、亮度均勻的灰色區域",true);
            return;
        }
        auto e=photo.edits;
        if(picker==3) {
            if(!dd::white_balance(photo.original,*rgb,e)) { notify("請改選亮度適中的中性灰區域",true); return; }
            wb_draft=e; view.temporary=e; redraw(); sync_buttons(); return;
        }
        if(e.process>=11) {
            pick_weights=dd::hue_weights(photo.original,*rgb,e);
            auto best=std::max_element(pick_weights.begin(),pick_weights.end());
            picked=*best>0 ? int(best-pick_weights.begin()) : -1;
            for(int i=0;i<8;++i) pick_values[i]=e.hsl[i].*ColorPanel::fields[picker];
        } else picked=dd::hue_band(*rgb,e);
        if(picked<0) { notify("此區域缺少可辨識的顏色"); return; }
        color.color=picked;
        auto& h=e.hsl[picked];
        pick_start=picker==0?h.hue:picker==1?h.saturation:h.luminance;
        color.refresh(e);
    }

    void set_zoom(bool value) {
        cancel_mask();
        view.zoom=value; view.cx=view.cy=.5; refresh();
    }

    void toggle_compare() {
        cancel_mask();
        picker=-1; view.compare=!view.compare;
        view.split=.5;
        refresh();
        notify(view.compare?"左側原圖　  右側調整後　 ·　 拖曳分隔線比較":"");
    }

    void start(bool reading) {
        busy=true;
        sync_buttons();
        notify(reading?"正在讀取相片…":"正在匯出相片…");
        g_timeout_add(32,[](gpointer p)->gboolean {
            auto& e=*static_cast<Editor*>(p);
            return e.finish();
        },this);
    }

    void update_filter() {
        if(!film.widget || !panel) return;
        film.filter(library);
        if(grid && gtk_widget_get_visible(grid)) fill_grid();
        presets.count(film.visible.size());
        sync_buttons();
    }

    void choose_batch(dd::Format out,bool match,bool original=false) {
        if(pending_draft()) return;
        if(busy || film.visible.empty() || view.cropping || !persist()) return;
        if(!original) if(auto issue=output.validation_error(); !issue.empty()) {
            export_selection.clear(); notify(issue,true);return;
        }
        batch_settings=output.settings(out); batch_match=match;
        queue.naming={output.prefix(),output.start(),original};
        auto* chooser=gtk_file_chooser_native_new("批次匯出至資料夾",GTK_WINDOW(window),
            GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,"匯出","取消");
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser),TRUE);
        g_signal_connect(chooser,"response",G_CALLBACK(+[](GtkNativeDialog* d,int result,Editor* e){
            if(result==GTK_RESPONSE_ACCEPT) {
                auto* f=gtk_file_chooser_get_file(GTK_FILE_CHOOSER(d));
                auto* path=f?g_file_get_path(f):nullptr;
                if(path) e->start_batch(path);
                else e->notify("請選擇本機資料夾",true);
                g_free(path);
                if(f) g_object_unref(f);
            }
            e->export_selection.clear();
            g_object_unref(d);
        }),this);
        gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
    }

    void start_batch(const fs::path& dir) {
        if(busy || film.visible.empty() || view.cropping || !photo.original.width) return;
        auto files=std::exchange(export_selection,{});
        if(files.empty()) for(size_t i:film.visible) files.push_back(film.paths[i]);
        batch_total=files.size();
        if(!batch_total) return;
        if(!queue.naming.original) {
            if(auto issue=output.validation_error(); !issue.empty()) {notify(issue,true);return;}
            std::map<fs::path,PhotoInfo> info;
            for(auto& path:files) info.emplace(path,library.metadata(path));
            queue.enrich=[info=std::move(info)](const fs::path& path,dd::Metadata& metadata){
                merge_metadata(info.at(path),metadata);
            };
        } else queue.enrich={};
        queue.cancel=false;
        queue.completed=0;
        busy=true;
        stop_preview();
        batch_job=std::async(std::launch::async,[this,files=std::move(files),dir]{
            return queue.run(files,photo,dir,batch_settings,batch_match);
        });
        sync_buttons();
        notify("批次匯出準備中…");
        g_timeout_add(80,[](gpointer p)->gboolean {
            auto& e=*static_cast<Editor*>(p);
            if(e.batch_job.wait_for(0s)!=std::future_status::ready) {
                e.notify(e.queue.cancel?"處理完這張後停止…":"批次匯出　"+std::to_string(e.queue.completed.load())+
                    " / "+std::to_string(e.batch_total));
                return G_SOURCE_CONTINUE;
            }
            e.busy=false;
            try {
                auto r=e.batch_job.get();
                e.queue.enrich={}; e.queue.naming={};
                std::string outcome="已匯出 "+std::to_string(r.done)+" 張";
                if(r.failed) outcome+="　失敗 "+std::to_string(r.failed)+" 張";
                if(r.done+r.failed<e.batch_total) outcome+="　其餘已取消";
                e.notify(outcome,r.failed>0);
                if(r.failed || gtk_widget_get_visible(e.grid)) e.batch_report(outcome,r.failures);
            } catch(const std::exception& err) { e.notify(err.what(),true); }
            e.sync_buttons();
            e.redraw();
            return G_SOURCE_REMOVE;
        },this);
    }

    void import(const std::vector<fs::path>& files,bool album=false) {
        if(busy || view.cropping || files.empty()) return;
        if(!album && library.filtered()) library.clear_filters();
        if(gtk_widget_get_visible(grid)) grid_mode(false);
        library.remember(files);
        const auto previous_count=film.paths.size();
        auto index=film.append(files);
        update_filter();
        gtk_widget_set_visible(film.widget,film.paths.size()>1);
        select(index,!album && index>=previous_count);
        sync_buttons();
    }

    void select(size_t index,bool importing=false) {
        if(busy || view.cropping || index>=film.paths.size() || !persist()) return;
        cancel_draft();
        // Navigation continues from a rejected file, while the actual selection
        // remains on the last successfully decoded photo.
        if(picker>=0) target(-1);
        clear_hold(); requested=index;
        if(index==current) { notify(""); sync_buttons(); return; }
        cancel_mask();
        auto path=film.paths[index];
        new_import=importing;
        loading=std::async(std::launch::async,[this,path]{ return open_photo(path,&photo); });
        start(true);
    }

    void write(const fs::path& path, dd::Format f) {
        if(busy || !photo.original.width) return;
        destination=path;
        if(auto issue=output.validation_error(); !issue.empty()) {notify(issue,true);return;}
        auto settings=output.settings(f);
        settings.metadata=photo.original.metadata;
        merge_metadata(library.metadata(photo.source),*settings.metadata);
        writing=std::async(std::launch::async,[this,path,settings,edits=photo.edits] {
            dd::export_image(photo.original,edits,path,settings);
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
                switch_photo(loading.get());
                gtk_check_button_set_active(GTK_CHECK_BUTTON(sdr_preview),FALSE);
                if(new_import) {
                    profile_return=0;
                    gtk_expander_set_expanded(GTK_EXPANDER(advanced_light),FALSE);
                    go(0);
                    gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(profile_scroll)),0);
                }
                gtk_widget_grab_focus(canvas);
                auto* name=g_filename_display_basename(photo.source.c_str());
                text(file,name);
                gtk_widget_set_tooltip_text(file,name);
                g_free(name);
                persist(); refresh(); notify("");
            } else {
                writing.get();
                auto* name=g_filename_display_name(destination.c_str());
                notify(std::string("已匯出至　")+name); g_free(name);
            }
        } catch(const std::exception& e) {
            if(reading && film.paths.size()>1)
                notify("第 "+std::to_string(requested+1)+" 張讀取失敗　·　"+e.what()+"　·　用方向鍵跳過",true);
            else notify(e.what(),true);
        }
        sync_buttons();
        return G_SOURCE_REMOVE;
    }

    void choose_monitor() {
        auto* chooser=gtk_file_chooser_native_new("選擇 RGB 顯示器 ICC",GTK_WINDOW(window),
            GTK_FILE_CHOOSER_ACTION_OPEN,"套用","取消");
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser),TRUE);
        auto* filter=gtk_file_filter_new();
        gtk_file_filter_set_name(filter,"顯示器 ICC / ICM");
        gtk_file_filter_add_suffix(filter,"icc");
        gtk_file_filter_add_suffix(filter,"icm");
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser),filter);
        g_signal_connect(chooser,"response",G_CALLBACK(+[](GtkNativeDialog* d,int result,Editor* e){
            if(result==GTK_RESPONSE_ACCEPT) {
                auto* f=gtk_file_chooser_get_file(GTK_FILE_CHOOSER(d));
                auto* path=f?g_file_get_path(f):nullptr;
                try {
                    if(!path) throw std::runtime_error("請選擇本機 ICC 描述檔");
                    e->output.monitor.load(path);
                    e->output.profile_label(); e->redraw();
                    e->notify("已轉換螢幕預覽，輸出色域另行設定");
                } catch(const std::exception& err) { e->notify(err.what(),true); }
                g_free(path); if(f) g_object_unref(f);
            }
            g_object_unref(d);
        }),this);
        gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
    }

    void choose(std::optional<dd::Format> out={}) {
        if(out && pending_draft()) return;
        if(busy || view.cropping || (out && !photo.original.width)) return;
        if(out==dd::Format::tiff32 && !photo.edits.v3) {
            notify("請先升級顯影，再匯出 HDR",true); return;
        }
        format=out;
        const bool jpeg=out==dd::Format::jpeg;
        auto* chooser=gtk_file_chooser_native_new(!out?"開啟 RAW、JPEG、PNG 或 TIFF 相片":jpeg?"匯出 JPEG":out==dd::Format::tiff32?"匯出 HDR 浮點 TIFF":"匯出 16 位元 TIFF",
            GTK_WINDOW(window),out?GTK_FILE_CHOOSER_ACTION_SAVE:GTK_FILE_CHOOSER_ACTION_OPEN,
            out?"匯出":"開啟","取消");
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser),TRUE);
        if(out) {
            std::string filename=photo.source.stem().string()+(out==dd::Format::tiff32?"-hdr":"-edited")+(jpeg?".jpg":".tif");
            gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(chooser),filename.c_str());
        } else {
            gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(chooser),TRUE);
            auto* filter=gtk_file_filter_new();
            gtk_file_filter_set_name(filter,"RAW、JPEG、PNG 與 TIFF 相片");
            for(const char* ext: {"jpg","jpeg","png","tif","tiff","arw","nef","nrw","cr2","cr3","dng","orf","rw2","raf","pef","srw","raw","rwl"})
                gtk_file_filter_add_suffix(filter,ext);
            gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser),filter);
            auto* all=gtk_file_filter_new();
            gtk_file_filter_set_name(all,"全部檔案");
            gtk_file_filter_add_pattern(all,"*");
            gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(chooser),all);
        }
        g_signal_connect(chooser,"response",G_CALLBACK(+[](GtkNativeDialog* d,int result,Editor* e){
            if(result==GTK_RESPONSE_ACCEPT && !e->format) {
                auto* files=gtk_file_chooser_get_files(GTK_FILE_CHOOSER(d));
                std::vector<fs::path> paths;
                for(guint i=0;i<g_list_model_get_n_items(files);++i) {
                    auto* f=G_FILE(g_list_model_get_item(files,i));
                    if(auto* path=g_file_get_path(f)) { paths.emplace_back(path); g_free(path); }
                    g_object_unref(f);
                }
                g_object_unref(files);
                if(paths.empty()) e->notify("請選擇本機檔案",true);
                else e->import(paths);
            } else if(result==GTK_RESPONSE_ACCEPT) {
                auto* f=gtk_file_chooser_get_file(GTK_FILE_CHOOSER(d));
                auto* path=f?g_file_get_path(f):nullptr;
                if(!path) e->notify("請選擇本機檔案",true);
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
        auto* bar=box(nullptr,5);
        gtk_widget_add_css_class(bar,"bar");
        gtk_window_handle_set_child(GTK_WINDOW_HANDLE(handle),header_glass(bar));
        gtk_window_set_titlebar(GTK_WINDOW(window),handle);
        brand=add(bar,gtk_drawing_area_new());
        gtk_widget_set_size_request(brand,184,36);
        gtk_widget_set_margin_start(brand,6);
        gtk_widget_set_margin_end(brand,12);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(brand),wordmark,nullptr,nullptr);
        gtk_widget_set_tooltip_text(brand,"Digital Darkroom " DD_VERSION);
        gtk_accessible_update_property(GTK_ACCESSIBLE(brand),GTK_ACCESSIBLE_PROPERTY_LABEL,"Digital Darkroom",-1);
        open=button(bar,"document-open-symbolic","開啟相片","開啟相片  Ctrl+O",
                    G_CALLBACK(+[](GtkButton*,Editor* e){e->choose();}),this);
        catalog=add(bar,gtk_menu_button_new());
        gtk_menu_button_set_label(GTK_MENU_BUTTON(catalog),"相簿");
        auto* albums=gtk_popover_new();
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(catalog),albums);
        library.open=[this](std::vector<fs::path> paths){import(paths,true);};
        library.photos=[this]{return film.paths;};
        library.changed=[this]{update_filter();};
        library.error=[this](std::string msg){if(message) notify(msg,true);};
        gtk_popover_set_child(GTK_POPOVER(albums),library.build());
        organize_controls(albums);
        file=label(bar,"","file",true);
        gtk_label_set_ellipsize(GTK_LABEL(file),PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_xalign(GTK_LABEL(file),.5);
        undo=button(bar,"edit-undo-symbolic",nullptr,"復原  Ctrl+Z",
                    G_CALLBACK(+[](GtkButton*,Editor* e){e->step(-1);}),this,"flat");
        redo=button(bar,"edit-redo-symbolic",nullptr,"重做  Ctrl+Shift+Z",
                    G_CALLBACK(+[](GtkButton*,Editor* e){e->step(1);}),this,"flat");
        compare=button(bar,"view-dual-symbolic",nullptr,"分隔比較原圖與調整結果  \\",
                       G_CALLBACK(+[](GtkButton*,Editor* e){e->toggle_compare();}),this,nullptr,true);
        export_btn=add(bar,gtk_menu_button_new(),"export");
        auto* line=box(nullptr,8);
        add(line,gtk_image_new_from_icon_name("document-save-symbolic"));
        export_title=label(line,"匯出為",nullptr);
        add(line,gtk_image_new_from_icon_name("pan-down-symbolic"));
        gtk_menu_button_set_child(GTK_MENU_BUTTON(export_btn),line);
        gtk_widget_set_tooltip_text(export_btn,"匯出為  Shift+E");
        output.current=[this]() -> const Session& {return photo;};
        output.count=[this]{return delivery_count();};
        output.in_grid=[this]{return grid && gtk_widget_get_visible(grid);};
        output.original=[this]{deliver(dd::Format::jpeg,true);};
        output.choose=[this](dd::Format f){deliver(f);};
        output.reset_display=[this]{output.monitor.reset(); output.profile_label(); redraw();};
        output.load_display=[this]{choose_monitor();};
        output.build(export_btn);
        shortcut_menu(bar);
        add(bar,gtk_window_controls_new(GTK_PACK_END));
    }

    void toggle_film() {
        gtk_widget_set_visible(film.widget,!gtk_widget_get_visible(film.widget));
        sync_buttons();
    }

    void show_page() {
        cancel_draft();
        cancel_mask();
        if(picker>=0) target(-1);
        const char* names[]={"basic","curve","hsl","grading","detail","local","effects","presets","crop","color","optics","local","profiles"};
        if(tab==7 && !view.cropping) presets.enter_looks();
        if(tab==5 || tab==11) local.set_removal(tab==11);
        gtk_widget_set_visible(subtools,!view.cropping && (tab==1 || tab==2 || tab==3));
        gtk_widget_set_visible(pages,true);
        gtk_stack_set_visible_child_name(GTK_STACK(pages),names[view.cropping?8:tab]);
        gtk_widget_queue_draw(canvas);
        sync_buttons();
        gtk_adjustment_set_value(gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(scroll)),0);
    }

    void toggle_crop(bool apply) {
        cancel_draft();
        cancel_mask();
        if(!view.cropping) {
            if(picker>=0) target(-1);
            rate_mode(false);
            view.cropping=true;
            view.compare=view.zoom=false;
            view.crop=Crop{};
            view.crop.bounds=photo.edits.geometry;
            updating=true;
            gtk_drop_down_set_selected(GTK_DROP_DOWN(ratio),0);
            updating=false;
            notify("");
        } else {
            clear_guides(); view.cropping=false;
            if(apply) {
                auto edits=photo.edits;
                edits.geometry=crop_result();
                edit(edits);
            }
        }
        show_page();
        gtk_widget_grab_focus(canvas);
        crop_refresh();
        sync_buttons();
    }

    bool geometry_key(guint key,bool flip) {
        bool left=key==GDK_KEY_bracketleft || key==GDK_KEY_braceleft || key==GDK_KEY_odiaeresis;
        bool right=key==GDK_KEY_bracketright || key==GDK_KEY_braceright || key==GDK_KEY_adiaeresis;
        if(!left && !right) return false;
        if(flip) {
            auto g=frame_geometry();
            if(left) g.flip_x=!g.flip_x; else g.flip_y=!g.flip_y;
            set_frame_geometry(g);
        } else rotate(left?-1:1);
        return true;
    }

    void rotate(int direction) {
        cancel_mask();
        if(view.cropping) {
            view.crop.bounds=dd::rotate(view.crop.bounds,direction);
            if(view.crop.ratio) view.crop.ratio=1/view.crop.ratio;
            // An exact preset would invert its displayed orientation as well.
            auto selected=gtk_drop_down_get_selected(GTK_DROP_DOWN(ratio));
            if(selected>=3) {
                updating=true;
                gtk_drop_down_set_selected(GTK_DROP_DOWN(ratio),selected%2?selected+1:selected-1);
                updating=false;
            }
            crop_refresh();
        } else {
            auto edits=photo.edits;
            edits.geometry=dd::rotate(edits.geometry,direction);
            view.cx=view.cy=.5;
            edit(edits);
        }
    }

    void crop_refresh(bool fast=false) {
        updating=true;
        for(int i=0;i<3;++i) perspective[i].set(view.crop.bounds.*transform_fields[i]);
        refresh_frame_tools();
        auto degrees=view.crop.bounds.angle;
        gtk_range_set_value(GTK_RANGE(angle),degrees);
        char buf[32]; std::snprintf(buf,sizeof(buf),"%.1f°",degrees);
        gtk_button_set_label(GTK_BUTTON(angle_value),buf);
        updating=false;
        dimensions();
        redraw(fast);
    }

    GtkWidget* crop_page() {
        auto* page=box(nullptr,10,true);
        gtk_widget_add_css_class(page,"group");
        label(page,"裁切、旋轉和幾何","heading");
        label(page,"外觀比例","caption");
        const char* ratios[]={"自由","原始比例","1 ∶ 1","3 ∶ 2","2 ∶ 3","4 ∶ 5","5 ∶ 4","16 ∶ 9","9 ∶ 16",nullptr};
        ratio=add(page,gtk_drop_down_new_from_strings(ratios));
        g_signal_connect(ratio,"notify::selected",G_CALLBACK(+[](GtkDropDown* w,GParamSpec*,Editor* e){
            if(e->updating || !e->view.cropping) return;
            e->view.crop.constrain(e->photo.original,gtk_drop_down_get_selected(w));
            e->dimensions(); gtk_widget_queue_draw(e->canvas);
        }),this);
        button(page,nullptr,"切換外觀比例方向","直向或橫向",G_CALLBACK(+[](GtkButton*,Editor* e){
            auto* list=GTK_DROP_DOWN(e->ratio);
            unsigned i=gtk_drop_down_get_selected(list);
            if(i>=3 && i<=8) gtk_drop_down_set_selected(list,i%2?i+1:i-1);
            else if(i!=2) {
                auto& g=e->view.crop.bounds;
                auto dims=dd::output_size(e->photo.original,e->view.crop.frame());
                double r=double(dims.width)/dims.height;
                double a=(g.right-g.left)*r/(g.bottom-g.top);
                double w=std::min(1.,1/(a*r)); double h=std::min(1.,w*a*r);
                double x=std::clamp((g.left+g.right)/2,w/2,1-w/2);
                double y=std::clamp((g.top+g.bottom)/2,h/2,1-h/2);
                gtk_drop_down_set_selected(list,0);
                g.left=x-w/2;g.right=x+w/2;g.top=y-h/2;g.bottom=y+h/2;
                e->view.crop.ratio=w/h; e->crop_refresh();
            }
        }),this,"compact");
        auto* row=box(page,4);
        label(row,"水平校正","caption",true);
        angle_value=button(row,nullptr,"0°","水平校正歸零",G_CALLBACK(+[](GtkButton*,Editor* e){
            gtk_range_set_value(GTK_RANGE(e->angle),0);
        }),this,"number");
        angle=add(page,gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,-45,45,.1),"slider");
        gtk_range_set_round_digits(GTK_RANGE(angle),1);
        gtk_scale_set_has_origin(GTK_SCALE(angle),FALSE);
        ColorSlider::install_steps(angle);
        gtk_accessible_update_property(GTK_ACCESSIBLE(angle),GTK_ACCESSIBLE_PROPERTY_LABEL,"水平校正",-1);
        g_signal_connect(angle,"value-changed",G_CALLBACK(+[](GtkRange* range,Editor* e){
            if(e->updating || !e->view.cropping) return;
            e->view.crop.bounds.angle=float(gtk_range_get_value(range));
            e->crop_refresh(true);
        }),this);
        label(page,"幾何 · Upright","heading");
        build_geometry_tools(page); build_guides(page);
        const char* names[]={"垂直","水平","長寬伸縮"};
        for(int i=0;i<3;++i) perspective[i].build(page,names[i],-100,100,1,nullptr,[this,i](float v){
            if(updating || !view.cropping) return;
            view.crop.bounds.*transform_fields[i]=v;
            crop_refresh();
        });
        auto* actions=box(page,10);
        gtk_box_set_homogeneous(GTK_BOX(actions),TRUE);
        button(actions,nullptr,"取消","取消  Esc",G_CALLBACK(+[](GtkButton*,Editor* e){e->toggle_crop(false);}),this);
        button(actions,nullptr,"完成","套用裁切  Enter",G_CALLBACK(+[](GtkButton*,Editor* e){e->toggle_crop(true);}),this,"primary");
        button(page,nullptr,"重設裁切與旋轉","清除取景調整",G_CALLBACK(+[](GtkButton*,Editor* e){
            auto lens=e->view.crop.bounds.distortion;
            auto enabled=e->view.crop.bounds.optics; e->clear_guides();
            e->view.crop=Crop{};
            e->view.crop.bounds.distortion=lens; e->view.crop.bounds.optics=enabled;
            gtk_drop_down_set_selected(GTK_DROP_DOWN(e->ratio),0);
            e->crop_refresh();
        }),this,"flat");
        label(page,"拖曳邊角調整範圍，拖曳框內移動","muted");
        return page;
    }

    void sidebar(GtkWidget* parent) {
        scroll=add(parent,gtk_scrolled_window_new(),"side");
        // Page content must never resize the canvas, including at 100%.
        gtk_widget_set_size_request(scroll,344,-1);
        gtk_widget_set_hexpand(scroll,FALSE);
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
        // Prevent GTK scales under the pointer from changing while scrolling.
        auto* wheel=gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_VERTICAL);
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(wheel),GTK_PHASE_CAPTURE);
        g_signal_connect(wheel,"scroll",G_CALLBACK(+[](GtkEventControllerScroll*,double,double dy,Editor* e)->gboolean {
            if(e->tab==12 && !e->view.cropping) return FALSE;
            auto* a=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e->scroll));
            gtk_adjustment_set_value(a,gtk_adjustment_get_value(a)+dy*54);
            return TRUE;
        }),this);
        gtk_widget_add_controller(scroll,wheel);
        auto* swipe=gtk_gesture_swipe_new();
        gtk_gesture_single_set_touch_only(GTK_GESTURE_SINGLE(swipe),TRUE);
        g_signal_connect(swipe,"swipe",G_CALLBACK(+[](GtkGestureSwipe*,double vx,double vy,Editor* e){
            if(e->tab==12) return;
            auto* adj=gtk_scrolled_window_get_vadjustment(GTK_SCROLLED_WINDOW(e->scroll));
            if(e->busy || e->view.cropping || std::abs(vy)<500 || std::abs(vx)>std::abs(vy) ||
               gtk_adjustment_get_value(adj)>0) return;
            gtk_widget_set_visible(e->pages,vy<0);
        }),this);
        gtk_widget_add_controller(scroll,GTK_EVENT_CONTROLLER(swipe));
        panel=box(nullptr,0,true);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),panel);
        auto* section=histogram=box(panel,11,true);
        gtk_widget_add_css_class(section,"group");
        auto* top=box(section,6);
        histogram_expand=add(top,gtk_toggle_button_new(),"compact");
        gtk_accessible_update_property(GTK_ACCESSIBLE(histogram_expand),GTK_ACCESSIBLE_PROPERTY_LABEL,"色階分佈圖",-1);
        g_signal_connect(histogram_expand,"toggled",G_CALLBACK(+[](GtkToggleButton*,Editor* e){
            e->refresh_histogram();
        }),this);
        label(top,"色階分佈圖","heading",true);
        hist_label=label(top,"RGB","smallcaps");
        chart=add(section,gtk_drawing_area_new(),"chart");
        gtk_widget_set_size_request(chart,-1,92);
        refresh_histogram();
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(chart),
            [](GtkDrawingArea*,cairo_t* cr,int w,int h,gpointer p){
                static_cast<Editor*>(p)->draw_histogram(cr,w,h);
            },this,nullptr);
        clip=button(top,nullptr,"剪裁警示","J　標記暗部藍、亮部紅、同時達界紫",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->view.clipping=!e->view.clipping; e->refresh();
        }),this,"number",true);
        upgrade=button(panel,nullptr,"升級顯影","套用新版顯影，保留舊設定備份，可復原",G_CALLBACK(+[](GtkButton*,Editor* e){
            auto param=e->photo.edits; param.modern=param.v3=true; param.process=current_process; e->edit(param);
        }),this,"primary");
        tabs=box(panel,5,true);
        gtk_widget_set_margin_top(tabs,12); gtk_widget_set_margin_bottom(tabs,3);
        gtk_widget_set_margin_start(tabs,16); gtk_widget_set_margin_end(tabs,16);
        GtkWidget* first=nullptr;
        auto* line=segments(tabs);
        auto entry=[&](int i,const char* title) {
            auto* w=nav[i]=selector(line,title,first,i,G_CALLBACK(+[](GtkToggleButton* w,Editor* e){
                if(gtk_toggle_button_get_active(w)) {
                    if(choice(w)==12) e->profile_return=e->tab==9 || e->tab==6?e->tab:0;
                    e->rate_mode(false); e->tab=choice(w); e->show_page();
                    if(e->tab==12) gtk_widget_grab_focus(e->profile_choice);
                }
            }),this);
            if(!first) first=w;
            gtk_widget_set_size_request(w,-1,44);
            auto* hold=gtk_gesture_long_press_new();
            gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(hold),GTK_PHASE_CAPTURE);
            g_signal_connect(hold,"pressed",G_CALLBACK(+[](GtkGestureLongPress* g,double,double,Editor* e){
                auto* w=gtk_event_controller_get_widget(GTK_EVENT_CONTROLLER(g));
                e->temporary(choice(GTK_TOGGLE_BUTTON(w)));
                if(e->held) gtk_gesture_set_state(GTK_GESTURE(g),GTK_EVENT_SEQUENCE_CLAIMED);
            }),this);
            gtk_widget_add_controller(w,GTK_EVENT_CONTROLLER(hold));
        };
        entry(0,"光線"); entry(9,"顏色"); entry(6,"效果"); entry(12,"底片");
        line=segments(tabs);
        entry(4,"細節"); entry(10,"光學"); entry(7,"預設集"); entry(5,"遮色片"); entry(11,"移除");
        subtools=box(panel,2);
        button(subtools,"go-previous-symbolic","完成","返回上層",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->go(e->tab==1?0:9);
        }),this,"flat");
        gtk_widget_set_visible(subtools,false);
        auto child=[&](GtkWidget* parent,const char* title,int page) {
            auto* w=button(parent,nullptr,title,title,G_CALLBACK(+[](GtkButton* b,Editor* e){
                e->go(choice(GTK_TOGGLE_BUTTON(b)));
            }),this,"compact",true);
            g_object_set_data(G_OBJECT(w),"choice",GINT_TO_POINTER(page));
            g_signal_connect(w,"clicked",G_CALLBACK(+[](GtkButton* w,gpointer){
                gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(w),false);
            }),nullptr);
        };
        pages=add(panel,gtk_stack_new());
        gtk_stack_set_hhomogeneous(GTK_STACK(pages),FALSE);
        gtk_stack_set_vhomogeneous(GTK_STACK(pages),FALSE);
        auto* basic=box(nullptr,0,true);
        gtk_stack_add_named(GTK_STACK(pages),basic,"basic");
        color.edit=[this](const dd::Edits& e,int index){edit(e,index);};
        gtk_stack_add_named(GTK_STACK(pages),curves_page(),"curve");
        gtk_stack_add_named(GTK_STACK(pages),color.mixer(),"hsl");
        gtk_stack_add_named(GTK_STACK(pages),crop_page(),"crop");
        color.target=[this](int mode){target(mode);};
        gtk_stack_add_named(GTK_STACK(pages),color.grading(),"grading");
        auto* detail=box(nullptr,0,true);
        gtk_stack_add_named(GTK_STACK(pages),detail,"detail");
        local.sampling=&photo.small;
        local.edit=[this](dd::Edits params,int index){edit(std::move(params),index);};
        local.redraw=[this]{gtk_widget_queue_draw(canvas);};
        gtk_stack_add_named(GTK_STACK(pages),local.build(),"local");
        auto group=[](GtkWidget* parent){
            auto* g=box(parent,3,true); gtk_widget_add_css_class(g,"group"); return g;
        };
        auto control=[this](GtkWidget* parent,int i) {
            auto c=i<8?controls[i]:extra_controls[i-8];
            double min=i==0?-5:i<10?-100:i==13?.5:0, max=i==0?5:i==13?3:100;
            sliders[i].build(parent,c.label,min,max,i==0?.01:i==13?.1:1,c.key,[this,i,c](float value){
                if(updating) return;
                auto e=photo.edits;
                if(c.field==&dd::Edits::highlights && photo.original.raw)
                    e.highlight_curve=use_highlight_curve(e,value);
                e.*c.field=value;
                edit(e,i);
            });
        };
        auto* fx=box(nullptr,0,true);
        gtk_stack_add_named(GTK_STACK(pages),fx,"effects");
        auto* atmosphere=group(fx);
        label(atmosphere,"效果","heading");
        auto* optics=box(nullptr,0,true);
        gtk_stack_add_named(GTK_STACK(pages),optics,"optics");
        auto* lens=group(optics);
        label(lens,"手動鏡頭校正","heading");
        for(int i=0;i<7;++i) {
            const auto& c=effect_controls[i];
            effects[i].build(i<5?atmosphere:lens,c.label,effect_min(i),100,1,c.key,[this,i](float value){
                auto e=photo.edits; e.*effect_controls[i].field=value; edit(e,800+i);
            });
        }
        effects[7].build(lens,"畸變",-100,100,1,nullptr,[this](float value){
            auto e=photo.edits; e.geometry.distortion=value; edit(e,807);
        });
        auto* note=label(lens,"正值校正桶狀，負值校正枕狀。自動內裁避開空白邊角。","muted");
        gtk_label_set_wrap(GTK_LABEL(note),TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(note),24);
        button(lens,nullptr,"重設鏡頭校正","保留裁切與其他調整",G_CALLBACK(+[](GtkButton*,Editor* self){
            auto e=self->photo.edits;
            e.ca_red=e.ca_blue=e.geometry.distortion=e.defringe=e.shading=0; e.geometry.optics=true;
            self->edit(e);
        }),this,"flat");
        build_effect_tools(atmosphere); build_optics_tools(lens);
        presets.current=[this]() -> const dd::Edits& {return photo.edits;};
        presets.message=[this](std::string msg,bool error){notify(msg,error);};
        presets.audition=[this](std::optional<dd::Edits> e) {
            if(e && (tab!=7 || !photo.edits.v3 || (photo.original.raw && reprepare(photo.edits,*e)))) {
                presets.cancel_look();
                notify("變更顯影流程或 RAW 亮部重建時，請直接套用並以復原比較");
                return;
            }
            show_audition(std::move(e));
        };
        presets.use=[this](const dd::Edits& look) {
            if(!photo.edits.v3) { notify("請先升級顯影再套用預設"); return; }
            if(look.process>photo.edits.process) { notify("請先升級顯影"); return; }
            auto next=apply_look(look,photo.edits);
            next.process=photo.edits.process;
            edit(next);
        };
        presets.batch=[this](dd::Format out,bool match){choose_batch(out,match);};
        gtk_stack_add_named(GTK_STACK(pages),presets.build(),"presets");
        auto* light=group(basic);
        automatic=button(light,nullptr,"自動","自動調整光線與顏色",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->auto_adjust();
        }),this,"primary");
        gtk_widget_set_size_request(automatic,-1,44);
        for(int i:{0,1,2,3,8,9}) control(light,i);
        child(light,"曲線",1);
        auto* advanced=box(nullptr,5,true);
        build_natural(advanced);
        profiles(advanced,light);
        advanced_light=add(light,gtk_expander_new("進階"));
        gtk_widget_set_size_request(gtk_expander_get_label_widget(GTK_EXPANDER(advanced_light)),-1,44);
        gtk_expander_set_child(GTK_EXPANDER(advanced_light),advanced);
        g_signal_connect(advanced_light,"notify::expanded",G_CALLBACK(+[](GtkExpander* w,GParamSpec*,Editor* e){
            if(gtk_expander_get_expanded(w)) return;
            e->end_natural(false);
            gtk_check_button_set_active(GTK_CHECK_BUTTON(e->sdr_preview),FALSE);
        }),this);
        auto* colors=box(nullptr,0,true);
        gtk_stack_add_named(GTK_STACK(pages),colors,"color");
        auto* col=group(colors);
        auto* choices=box(col,6);
        gtk_box_set_homogeneous(GTK_BOX(choices),TRUE);
        gtk_widget_add_css_class(choices,"color-actions");
        gtk_widget_set_margin_bottom(choices,5);
        child(choices,"顏色混合",2); child(choices,"顏色分級",3);
        button(choices,nullptr,"黑白","轉換為黑白或恢復彩色",G_CALLBACK(+[](GtkButton*,Editor* e){
            auto t=e->photo.edits; t.monochrome=!t.monochrome; e->edit(t);
        }),this,"compact");
        auto* row=box(col,5);
        label(row,"白平衡","heading",true);
        button(row,nullptr,"拍攝設定","拍攝時的白平衡",G_CALLBACK(+[](GtkButton*,Editor* e){
            auto x=e->photo.edits; x.temperature=x.tint=0; e->edit(x);
        }),this,"number");
        button(row,nullptr,"自動","由中性區估算",G_CALLBACK(+[](GtkButton*,Editor* e){
            auto x=e->photo.edits;
            if(x.process>=10?dd::auto_white_balance(e->photo.small,x):auto_white(e->photo.small,x)) e->edit(x); else e->notify("找不到合適的中性區域");
        }),this,"number");
        wb=button(row,"color-select-symbolic",nullptr,"白平衡選擇器",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->target(e->picker==3?-1:3);
        }),this,"flat",true);
        auto* white_actions=box(col,6);
        gtk_box_set_homogeneous(GTK_BOX(white_actions),TRUE);
        button(white_actions,nullptr,"取消","取消白平衡取樣",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->finish_wb(false);
        }),this);
        wb_done=button(white_actions,nullptr,"完成","套用白平衡選擇器",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->finish_wb(true);
        }),this,"primary");
        for(int i:{4,5,6,7}) control(col,i);
        output_space_controls(group(colors));
        for(auto& slider:sliders) slider.clipping=[this](bool active){set_clip(active);};
        auto* dynamic=box(advanced,3,true);
        hdr=add(dynamic,gtk_check_button_new_with_label("在 HDR 模式中編輯"));
        gtk_widget_set_size_request(hdr,-1,44);
        g_signal_connect(hdr,"toggled",G_CALLBACK(+[](GtkCheckButton* b,Editor* e){
            if(e->updating) return;
            auto params=e->photo.edits; params.hdr=gtk_check_button_get_active(b);
            e->edit(params);
        }),this);
        headroom.build(dynamic,"亮部餘量 EV",1,4,.1,nullptr,[this](float v){
            auto e=photo.edits; e.headroom=v; edit(e,808);
        });
        sdr_preview=add(dynamic,gtk_check_button_new_with_label("預覽 SDR 顯影"));
        g_signal_connect(sdr_preview,"toggled",G_CALLBACK(+[](GtkCheckButton*,Editor* e){
            if(!e->updating) e->redraw();
        }),this);
        Presets::note(dynamic,"HDR 以 SDR 色調映射顯示。勾選預覽可暫看關閉 HDR 的成色，不改動成品。橙色圖區表示高於參考白的亮度，滑鼠停留可查看統計。");
        auto* noise=group(detail);
        label(noise,"雜訊減少","heading");
        for(int i:{11,10}) control(noise,i);
        auto* sharp=group(detail);
        label(sharp,"銳化","heading");
        for(int i:{12,13,14}) control(sharp,i);
        build_detail_tools(sharp);
        button(sharp,nullptr,"檢視原始像素　100%","以原始比例評估降噪和銳化",G_CALLBACK(+[](GtkButton*,Editor* e){e->set_zoom(true);}),this);
        transfer.modified=[this]{return std::pair{photo.edits,photo.baseline};};
        transfer_button=transfer.build(panel,G_CALLBACK(+[](GtkButton*,Editor* e){e->copy_color(false);}),
            G_CALLBACK(+[](GtkButton*,Editor* e){e->copy_color(true);}),this);
        gtk_widget_set_margin_start(transfer_button,18); gtk_widget_set_margin_end(transfer_button,18);
        gtk_widget_set_margin_top(transfer_button,10);
        reset=button(panel,"edit-undo-symbolic","重設所有調整","重設此相片的調整",
                     G_CALLBACK(+[](GtkButton*,Editor* e){e->edit(e->photo.baseline);}),this,"flat");
        gtk_widget_set_halign(reset,GTK_ALIGN_CENTER);
        gtk_widget_set_margin_top(reset,10);
        gtk_widget_set_margin_bottom(reset,10);
    }

    void stage(GtkWidget* parent) {
        auto* column=photo_column=box(parent,0,true);
        gtk_widget_set_hexpand(column,TRUE);
        overlay=add(column,gtk_overlay_new());
        gtk_widget_set_vexpand(overlay,TRUE);
        canvas=gtk_drawing_area_new();
        gtk_overlay_set_child(GTK_OVERLAY(overlay),canvas);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(canvas),
            [](GtkDrawingArea*,cairo_t* cr,int w,int h,gpointer p){
                auto& e=*static_cast<Editor*>(p);
                auto scale=gtk_widget_get_scale_factor(e.canvas);
                if(e.photo.original.width && ((e.view.dirty && !e.preview_timer) ||
                   (e.view.zoom && (w!=e.view.previous_w || h!=e.view.previous_h || scale!=e.view.density)))) e.redraw();
                e.view.draw(cr,w,h,e.photo,e.chart,scale,true);
                if(e.local_active()) e.local.draw(cr,e.photo,e.view);
                if(e.view.cropping) e.draw_guides(cr);
                if(e.reviewing) draw_tool_glass(cr,e.canvas,e.rating_bar,e.view);
            },this,nullptr);
        welcome=box(nullptr,13,true);
        gtk_widget_set_halign(welcome,GTK_ALIGN_CENTER);
        gtk_widget_set_valign(welcome,GTK_ALIGN_CENTER);
        auto* mark=add(welcome,gtk_drawing_area_new());
        gtk_widget_set_size_request(mark,58,58);
        gtk_drawing_area_set_draw_func(GTK_DRAWING_AREA(mark),logo,nullptr,nullptr);
        auto* intro=label(welcome,"拖入相片開始編輯","welcome");
        gtk_label_set_xalign(GTK_LABEL(intro),.5);
        label(welcome,"RAW  ·  DNG  ·  JPEG  ·  PNG  ·  TIFF","muted");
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
        gtk_widget_set_valign(message,GTK_ALIGN_START);
        gtk_widget_set_visible(message,FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay),message);

        build_review();
        auto* bottom=add(column,gtk_overlay_new());
        auto* bar=footer=box(nullptr,4);
        gtk_overlay_set_child(GTK_OVERLAY(bottom),bar);
        cancel_stroke=gtk_label_new("拖到這裡放開，取消本次筆畫");
        gtk_widget_add_css_class(cancel_stroke,"cancel-stroke");
        gtk_widget_set_can_target(cancel_stroke,FALSE);
        gtk_widget_set_visible(cancel_stroke,FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(bottom),cancel_stroke);
        button(bar,"view-grid-symbolic",nullptr,"格點　G",G_CALLBACK(+[](GtkButton*,Editor* e){e->grid_mode(true);}),this,"flat");
        gtk_widget_add_css_class(bar,"foot");
        film_button=button(bar,"view-list-symbolic",nullptr,"顯示或隱藏底片顯示窗格  /",
            G_CALLBACK(+[](GtkButton*,Editor* e){ e->toggle_film(); }),this,"flat",true);
        previous=button(bar,"go-previous-symbolic",nullptr,"上一張  ←",
            G_CALLBACK(+[](GtkButton*,Editor* e){e->select(e->film.neighbor(e->requested,-1));}),this,"flat");
        count=label(bar,"","caption");
        gtk_label_set_ellipsize(GTK_LABEL(count),PANGO_ELLIPSIZE_MIDDLE);
        next=button(bar,"go-next-symbolic",nullptr,"下一張  →",
            G_CALLBACK(+[](GtkButton*,Editor* e){e->select(e->film.neighbor(e->requested,1));}),this,"flat");
        tools=box(bar,1);
        gtk_widget_add_css_class(tools,"frame-tools");
        crop_button=button(tools,"edit-cut-symbolic","裁切","裁切與拉直  C",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->toggle_crop(true);
        }),this,nullptr,true);
        add(tools,gtk_separator_new(GTK_ORIENTATION_VERTICAL));
        rotate_left=button(tools,"object-rotate-left-symbolic",nullptr,"向左旋轉  Ctrl+[",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->rotate(-1);
        }),this);
        rotate_right=button(tools,"object-rotate-right-symbolic",nullptr,"向右旋轉  Ctrl+]",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->rotate(1);
        }),this);
        info=label(bar,"","muted");
        gtk_widget_set_margin_start(info,6);
        gtk_label_set_ellipsize(GTK_LABEL(info),PANGO_ELLIPSIZE_END);
        spinner=add(bar,gtk_spinner_new());
        stop_batch=button(bar,nullptr,"停止批次","完成這張後停止",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->queue.cancel=true;
        }),this,"compact");
        status=label(bar,"","muted",true);
        gtk_widget_set_margin_start(status,7);
        gtk_label_set_ellipsize(GTK_LABEL(status),PANGO_ELLIPSIZE_END);
        fit=button(bar,"zoom-fit-best-symbolic","符合視窗","顯示完整相片",
                   G_CALLBACK(+[](GtkButton*,Editor* e){e->set_zoom(false);}),this,"flat",true);
        zoom=button(bar,nullptr,"100%","檢視原始像素，拖曳平移",
                   G_CALLBACK(+[](GtkButton*,Editor* e){e->set_zoom(true);}),this,"flat",true);
        film.build(column,[this](size_t i){ select(i); });
        gtk_widget_set_visible(film.widget,FALSE);
        auto* drag=gtk_gesture_drag_new();
        g_signal_connect(drag,"drag-begin",G_CALLBACK(+[](GtkGestureDrag*,double x,double y,Editor* e){
            gtk_widget_grab_focus(e->canvas);
            auto& v=e->view;
            e->drag_axis=0; e->pointer_x=x; e->pointer_y=y;
            e->pressable=!e->busy && e->photo.original.width && !v.compare && !v.cropping &&
                !e->local_active() && e->picker<0 && x>=v.left && x<v.left+v.width && y>=v.top && y<v.top+v.height;
            if(e->pressable) {
                if(e->reviewing) {
                    auto m=e->library.mark(e->photo.source);
                    e->rating_start=x<v.left+v.width/2?m.stars:m.flag;
                }
                e->defer_hold(-1);
            }
            e->sampling=e->picker>=0;
            if(e->sampling) { e->sample(x,y); return; }
            if(e->local_active() && !e->busy && v.width>0) {
                if(!e->photo.edits.v3) { e->notify("請先升級顯影以使用局部工具"); return; }
                if(x<v.left || y<v.top || x>=v.left+v.width || y>=v.top+v.height) return;
                e->start_x=x; e->start_y=y;
                e->painting=e->local.begin(e->local_point(x,y),e->photo.original.width,e->photo.original.height);
                gtk_widget_set_visible(e->cancel_stroke,e->painting);
                return;
            }
            if(e->guiding()) {
                if(v.width>0 && x>=v.left && x<=v.left+v.width && y>=v.top && y<=v.top+v.height) {
                    if(e->guides.size()>=4) {e->notify("已有四條引導線，請先復原線段");return;}
                    auto p=e->guide_at(x,y);
                    e->drawing_guide=dd::Guide(p,p);
                }
                return;
            }
            if(v.cropping && v.width>0) v.crop.begin((x-v.left)/v.width,(y-v.top)/v.height,v.width,v.height);
            e->dragx=e->view.compare?x:e->view.cx;
            e->dragy=e->view.cy;
        }),this);
        g_signal_connect(drag,"drag-update",G_CALLBACK(+[](GtkGestureDrag*,double dx,double dy,Editor* e){
            auto& v=e->view;
            if(e->busy || !v.width) return;
            if(e->held) return;
            if(e->guiding()) {
                if(e->drawing_guide) e->drawing_guide->b=e->guide_at(e->pointer_x+dx,e->pointer_y+dy);
                gtk_widget_queue_draw(e->canvas); return;
            }
            if(e->pressable && std::hypot(dx,dy)>6) {
                e->clear_hold();
                if(e->reviewing) {
                    e->adjusting_rating=true;
                    bool left=e->pointer_x<v.left+v.width/2;
                    int d=std::lround(-dy/36.);
                    e->rating_value=left?std::clamp(e->rating_start+d,0,5):std::clamp(e->rating_start+d,-1,1);
                    e->notify(left?std::to_string(e->rating_value)+" ★":e->rating_value>0?"已挑選":e->rating_value<0?"已拒絕":"未標註");
                    return;
                }
            }
            if(e->sampling) {
                if(e->picker==3) { e->sample(e->pointer_x+dx,e->pointer_y+dy); return; }
                if(e->picker<0 || e->picked<0) return;
                auto settings=e->photo.edits;
                auto& h=settings.hsl[e->picked];
                auto& value=e->picker==0?h.hue:e->picker==1?h.saturation:h.luminance;
                if(!e->drag_axis && std::hypot(dx,dy)>2) e->drag_axis=std::abs(dx)>=std::abs(dy)?1:2;
                double delta=e->drag_axis==2?-dy:dx;
                if(settings.process>=11) {
                    for(int i=0;i<8;++i) if(e->pick_weights[i]>0) {
                        float strength=e->pick_weights[i]/e->pick_weights[e->picked];
                        settings.hsl[i].*ColorPanel::fields[e->picker]=std::clamp(
                            float(std::round(e->pick_values[i]+delta*.5*strength)),-100.f,100.f);
                    }
                } else value=std::clamp(float(std::round(e->pick_start+delta*.5)),-100.f,100.f);
                e->edit(settings,200+e->picked*3+e->picker); return;
            }
            if(e->local_active()) {
                if(e->painting) e->local.update(e->local_point(e->start_x+dx,e->start_y+dy));
                return;
            }
            if(v.cropping) {
                v.crop.drag(dx/v.width,dy/v.height);
                e->dimensions();
            } else if(v.compare) v.split=std::clamp((e->dragx+dx-v.left)/v.width,.02,.98);
            else if(v.zoom) {
                auto size=dd::output_size(e->photo.original,e->photo.edits.geometry);
                v.cx=std::clamp(e->dragx-dx*v.density/size.width,0.,1.);
                v.cy=std::clamp(e->dragy-dy*v.density/size.height,0.,1.);
                e->redraw();
            }
            gtk_widget_queue_draw(e->canvas);
        }),this);
        g_signal_connect(drag,"drag-end",G_CALLBACK(+[](GtkGestureDrag*,double dx,double dy,Editor* e){
            if(e->guiding()) {e->guide_finish(e->pointer_x+dx,e->pointer_y+dy); return;}
            const bool tap=e->pressable && !e->held && e->hold_timer && std::hypot(dx,dy)<=6;
            e->clear_hold();
            if(std::exchange(e->adjusting_rating,false)) {
                if(e->pointer_x<e->view.left+e->view.width/2) e->library.rate(e->rating_value);
                else e->library.flag(e->rating_value);
                e->notify(""); e->refresh_info();
            } else if(tap) e->rate_mode(!e->reviewing);
            else if(e->pressable && !e->view.zoom && dy>100 && dy>2*std::abs(dx)) e->grid_mode(true);
            e->pressable=false;
            if(e->painting) {
                gtk_widget_set_visible(e->cancel_stroke,FALSE);
                double x=e->start_x+dx; double y=e->start_y+dy-gtk_widget_get_height(e->canvas);
                if(y>=0 && y<gtk_widget_get_height(e->footer) && x>=0 && x<gtk_widget_get_width(e->footer)) {
                    e->cancel_mask(); e->notify("已取消筆畫"); return;
                }
            }
            if(std::exchange(e->painting,false) && !e->busy && e->local_active()) {
                e->local.update(e->local_point(e->start_x+dx,e->start_y+dy));
                e->local.end();
            }
        }),this);
        g_signal_connect(drag,"cancel",G_CALLBACK(+[](GtkGesture*,GdkEventSequence*,Editor* e){
            e->clear_hold(); e->pressable=e->adjusting_rating=false;
            if(e->painting) e->cancel_mask();
            e->drawing_guide.reset();
        }),this);
        gtk_widget_add_controller(canvas,GTK_EVENT_CONTROLLER(drag));
        auto* outer=gtk_gesture_click_new();
        g_signal_connect(outer,"pressed",G_CALLBACK(+[](GtkGestureClick*,int n,double x,double y,Editor* e){
            auto& v=e->view;
            if(n!=2 || !v.cropping || !v.width || e->guiding()) return;
            auto& g=v.crop.bounds;
            double a=x-v.left; double b=y-v.top;
            if(std::min({std::abs(a-g.left*v.width),std::abs(a-g.right*v.width),
                         std::abs(b-g.top*v.height),std::abs(b-g.bottom*v.height)})>16) return;
            g=v.crop.frame(); gtk_drop_down_set_selected(GTK_DROP_DOWN(e->ratio),0); e->crop_refresh();
        }),this);
        gtk_widget_add_controller(canvas,GTK_EVENT_CONTROLLER(outer));
        auto* fingers=GTK_GESTURE(g_object_new(GTK_TYPE_GESTURE_CLICK,"n-points",2,nullptr));
        g_signal_connect(fingers,"released",G_CALLBACK(+[](GtkGestureClick*,int,double,double,Editor* e){e->cycle_info();}),this);
        gtk_widget_add_controller(canvas,GTK_EVENT_CONTROLLER(fingers));
        auto* pinch=gtk_gesture_zoom_new();
        g_signal_connect(pinch,"scale-changed",G_CALLBACK(+[](GtkGestureZoom* gesture,double factor,Editor* e){
            if(e->busy || !e->photo.original.width || e->view.cropping || e->picker>=0 ||
               e->painting || e->view.compare || (factor>.72 && factor<1.35)) return;
            if(g_object_get_data(G_OBJECT(gesture),"handled")) return;
            g_object_set_data(G_OBJECT(gesture),"handled",GINT_TO_POINTER(1));
            e->pressable=false; e->clear_hold();
            if(factor<1 && !e->view.zoom) e->grid_mode(true);
            else e->set_zoom(factor>1);
        }),this);
        g_signal_connect(pinch,"begin",G_CALLBACK(+[](GtkGesture* g,GdkEventSequence*,gpointer){
            g_object_set_data(G_OBJECT(g),"handled",nullptr);
        }),nullptr);
        gtk_widget_add_controller(canvas,GTK_EVENT_CONTROLLER(pinch));
        gtk_widget_set_focusable(canvas,TRUE);
        auto* drop=gtk_drop_target_new(GDK_TYPE_FILE_LIST,GDK_ACTION_COPY);
        g_signal_connect(drop,"drop",G_CALLBACK(+[](GtkDropTarget*,const GValue* val,double,double,Editor* e)->gboolean {
            if(e->busy || e->view.cropping) return FALSE;
            std::vector<fs::path> paths;
            auto* list=static_cast<GdkFileList*>(g_value_get_boxed(val));
            for(auto* it=gdk_file_list_get_files(list);it;it=it->next) {
                auto* path=g_file_get_path(G_FILE(it->data));
                if(path) { paths.emplace_back(path); g_free(path); }
            }
            if(paths.empty()) return FALSE;
            e->import(paths); return TRUE;
        }),this);
        gtk_widget_add_controller(column,GTK_EVENT_CONTROLLER(drop));
    }

    void activate(GtkApplication* app) {
        window=gtk_application_window_new(app);
        gtk_window_set_title(GTK_WINDOW(window),"數位暗房 · Digital Darkroom");
        gtk_window_set_default_size(GTK_WINDOW(window),1360,860);
        gtk_widget_set_size_request(window,850,520);
        gtk_widget_add_css_class(window,"darkroom");
        std::error_code appearance_error;
        apply_theme(fs::is_regular_file(appearance_path(),appearance_error),false);
        auto* css=gtk_css_provider_new();
        auto styles=std::string(theme)+light_style+film_style;
        gtk_css_provider_load_from_data(css,styles.c_str(),-1);
        gtk_style_context_add_provider_for_display(gtk_widget_get_display(window),GTK_STYLE_PROVIDER(css),
                                                  GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
        g_object_unref(css);
        header();
        auto* body=workspace=box(nullptr);
        auto* layer=gtk_overlay_new();
        gtk_window_set_child(GTK_WINDOW(window),layer);
        gtk_overlay_set_child(GTK_OVERLAY(layer),body);
        // GTK can hide the entire title bar when fullscreen.
        auto* leave=box(nullptr);
        gtk_widget_set_halign(leave,GTK_ALIGN_START);
        gtk_widget_set_valign(leave,GTK_ALIGN_START);
        gtk_widget_add_css_class(leave,"glass-tools");
        auto* exit_full=button(leave,"view-restore-symbolic",nullptr,"離開全螢幕",G_CALLBACK(+[](GtkButton*,Editor* e){
            e->fullscreen();
        }),this);
        gtk_widget_set_size_request(exit_full,40,40);
        gtk_overlay_add_overlay(GTK_OVERLAY(layer),leave);
        g_object_bind_property(window,"fullscreened",leave,"visible",G_BINDING_SYNC_CREATE);
        stage(body);
        sidebar(body);
        build_grid(body);
        watch_window_size();
        library.reload();
        update_filter();
        auto* tracking=gtk_event_controller_legacy_new();
        gtk_event_controller_set_propagation_phase(tracking,GTK_PHASE_CAPTURE);
        g_signal_connect(tracking,"event",G_CALLBACK(+[](GtkEventControllerLegacy*,GdkEvent* ev,Editor* e)->gboolean {
            auto kind=gdk_event_get_event_type(ev);
            if(kind==GDK_BUTTON_PRESS || kind==GDK_TOUCH_BEGIN) { e->dragging=true; e->changing=-1; }
            if(kind==GDK_BUTTON_RELEASE || kind==GDK_TOUCH_END || kind==GDK_TOUCH_CANCEL) {
                e->dragging=false;
                if(!e->pressable) e->clear_hold();
            }
            return FALSE;
        }),this);
        gtk_widget_add_controller(window,tracking);
        g_signal_connect(window,"notify::is-active",G_CALLBACK(+[](GtkWindow* w,GParamSpec*,Editor* e){
            if(!gtk_window_is_active(w)) {
                e->clear_hold(); e->set_clip(false); e->pressable=e->adjusting_rating=false;
            }
        }),this);
        keys=gtk_event_controller_key_new();
        g_signal_connect(keys,"key-pressed",G_CALLBACK(+[](GtkEventControllerKey*,guint key,guint,
                                                           GdkModifierType mods,Editor* e)->gboolean {
            if(e->busy) return FALSE;
            auto* focused=gtk_window_get_focus(GTK_WINDOW(e->window));
            if(GTK_IS_EDITABLE(focused)) return FALSE;
            if(e->audition_edits && !(mods&(GDK_CONTROL_MASK|GDK_ALT_MASK|GDK_SUPER_MASK|GDK_META_MASK))) {
                if(key==GDK_KEY_Escape) { e->cancel_draft(); return TRUE; }
                if(key==GDK_KEY_Return || key==GDK_KEY_KP_Enter) {
                    if(e->natural_goal) { e->end_natural(true); return TRUE; }
                    return e->presets.apply_look_preview();
                }
            }
            if(key==GDK_KEY_Left || key==GDK_KEY_Right || key==GDK_KEY_Delete || key==GDK_KEY_Escape)
                for(auto* f=focused;f;f=gtk_widget_get_parent(f))
                    if(gtk_widget_has_css_class(f,"color-control") && !(e->picker>=0 && key==GDK_KEY_Escape)) return FALSE;
            if(mods&(GDK_ALT_MASK|GDK_SUPER_MASK|GDK_META_MASK)) return FALSE;
            bool ctrl=mods&GDK_CONTROL_MASK;
            key=gdk_keyval_to_lower(key);
            bool shift=mods&GDK_SHIFT_MASK;
            if(!e->view.cropping && ctrl && key==GDK_KEY_f) {e->library.focus_search(e->catalog); return TRUE;}
            if(gtk_widget_get_visible(e->grid)) {
                if(key==GDK_KEY_Escape && e->selecting()) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(e->select_toggle),FALSE);
                else if(key==GDK_KEY_Escape || (!ctrl && !shift && (key==GDK_KEY_g || key==GDK_KEY_e))) e->grid_mode(false);
                else if(ctrl && key==GDK_KEY_v) e->confirm_paste();
                else if(shift && key==GDK_KEY_e) e->open_delivery();
                else if(ctrl && key==GDK_KEY_s) e->deliver(dd::Format::jpeg);
                else if(ctrl && key==GDK_KEY_a) e->select_visible(!shift);
                else return FALSE;
                return TRUE;
            }
            if(key==GDK_KEY_Escape && (e->held || e->pressable)) {
                e->pressable=e->adjusting_rating=false; e->clear_hold(); e->notify(""); return TRUE;
            }
            if(e->picker==3 && (key==GDK_KEY_Escape || key==GDK_KEY_Return)) {
                e->finish_wb(key==GDK_KEY_Return); return TRUE;
            }
            if(e->painting) {
                if(key==GDK_KEY_Escape) e->cancel_mask();
                return TRUE;
            }
            if(e->view.cropping) {
                if(key==GDK_KEY_Escape) e->toggle_crop(false);
                else if(!ctrl && (key==GDK_KEY_Return || key==GDK_KEY_KP_Enter)) {
                    auto* focus=gtk_window_get_focus(GTK_WINDOW(e->window));
                    if(focus && focus!=e->canvas && !GTK_IS_RANGE(focus)) return FALSE;
                    e->toggle_crop(true);
                }
                else if(!ctrl && (key==GDK_KEY_c || (e->legacy_keys && key==GDK_KEY_r))) e->toggle_crop(true);
                else if(ctrl && e->geometry_key(key,shift)) return TRUE;
                else return FALSE;
            } else if(ctrl && key==GDK_KEY_o) e->choose();
            else if(!ctrl && (key==GDK_KEY_Left || key==GDK_KEY_Right)) {
                if(GTK_IS_RANGE(gtk_window_get_focus(GTK_WINDOW(e->window)))) return FALSE;
                e->select(e->film.neighbor(e->requested,key==GDK_KEY_Left?-1:1));
            }
            else if(!e->photo.original.width) return FALSE;
            else if(shift && !ctrl && key==GDK_KEY_b) e->go(12);
            else if(shift && !ctrl && key==GDK_KEY_p) e->go(7);
            else if(shift && !ctrl && key==GDK_KEY_e) e->open_delivery();
            else if(ctrl && !shift && key==GDK_KEY_s) e->deliver(dd::Format::jpeg);
            else if(!ctrl && key==GDK_KEY_g) e->grid_mode(true);
            else if(!ctrl && key==GDK_KEY_f) e->fullscreen();
            else if(!ctrl && key==GDK_KEY_e) e->go(0);
            else if(!ctrl && key==GDK_KEY_m) e->go(5);
            else if(!ctrl && key==GDK_KEY_h) e->go(11);
            else if(!ctrl && key==GDK_KEY_r && !e->legacy_keys) e->rate_mode(!e->reviewing);
            else if(!ctrl && key==GDK_KEY_Escape && e->reviewing) e->rate_mode(false);
            else if((!ctrl && key==GDK_KEY_v) || (ctrl && shift && key==GDK_KEY_s)) e->versions_dialog();
            else if(key==GDK_KEY_k || (ctrl && key==GDK_KEY_i)) e->metadata_dialog();
            else if(key==GDK_KEY_i) e->cycle_info();
            else if(!ctrl && key==GDK_KEY_numbersign) { if(e->held) e->clear_hold(); else e->temporary(-1); }
            else if(ctrl && !e->legacy_keys && key==GDK_KEY_0)
                e->toggle_histogram();
            else if(ctrl && !e->legacy_keys && key>=GDK_KEY_1 && key<=GDK_KEY_5) {
                constexpr auto panels=std::to_array<int>({0,9,6,4,10}); e->go(panels[key-GDK_KEY_1]);
            }
            else if(ctrl && (key==GDK_KEY_asterisk || key==GDK_KEY_plus || key==GDK_KEY_equal)) e->set_zoom(true);
            else if(ctrl && key==GDK_KEY_minus) e->set_zoom(false);
            else if(!ctrl && (key==GDK_KEY_p || key==GDK_KEY_x || key==GDK_KEY_u))
                e->library.flag(key==GDK_KEY_p?1:key==GDK_KEY_x?-1:0);
            else if(ctrl==e->legacy_keys && !shift && key>=GDK_KEY_0 && key<=GDK_KEY_5) e->library.rate(key-GDK_KEY_0);
            else if(ctrl && (key==GDK_KEY_c || key==GDK_KEY_v)) e->copy_color(key==GDK_KEY_v);
            else if(ctrl && key==GDK_KEY_e) e->choose(dd::Format::jpeg);
            else if(ctrl && key==GDK_KEY_z) e->step((mods&GDK_SHIFT_MASK)?1:-1);
            else if(ctrl && key==GDK_KEY_y) {
                if(e->legacy_keys) e->step(1); else e->apply_previous(shift);
            }
            else if(ctrl && e->geometry_key(key,shift)) return TRUE;
            else if(ctrl) return FALSE;
            else if(key==GDK_KEY_c || key==GDK_KEY_r) e->toggle_crop(true);
            else if(key==GDK_KEY_Escape && e->picker>=0) e->target(-1);
            else if(key==GDK_KEY_j) { e->view.clipping=!e->view.clipping; e->refresh(); }
            else if(key==GDK_KEY_slash || key==GDK_KEY_ssharp) e->toggle_film();
            else if(key==GDK_KEY_backslash) e->toggle_compare();
            else if(key==GDK_KEY_Escape && e->view.compare) e->toggle_compare();
            else if(key==GDK_KEY_1 || key==GDK_KEY_0) e->set_zoom(key==GDK_KEY_1);
            else return FALSE;
            return TRUE;
        }),this);
        gtk_event_controller_set_propagation_phase(keys,GTK_PHASE_CAPTURE);
        gtk_widget_add_controller(window,keys);
        g_signal_connect(window,"close-request",G_CALLBACK(+[](GtkWindow*,Editor* e)->gboolean {
            if(e->busy) { e->notify("正在處理相片，完成後即可關閉"); return TRUE; }
            if(e->view.cropping && e->crop_result()!=e->photo.edits.geometry) {
                e->notify("請先完成或取消裁切，再關閉視窗"); return TRUE;
            }
            e->stop_preview();
            if (e->persist()) { e->finish_session(); return FALSE; }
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
        import(start_paths);
    }
};
} // namespace
