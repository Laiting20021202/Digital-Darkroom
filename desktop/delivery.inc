// Export metadata is a snapshot. No GTK calls are needed on the batch thread.
dd::HdrHistogram hdr_levels{};
GtkWidget *sdr_preview{};
static void merge_metadata(const PhotoInfo& info,dd::Metadata& m) {
    if(!info.title.empty()) m.title=info.title;
    if(!info.caption.empty()) m.description=info.caption;
    if(!info.rights.empty()) m.copyright=info.rights;
    if(!info.keywords.empty()) m.keywords=info.keywords;
    if(!info.date.empty()) m.date=info.date;
    if(!info.lens.empty()) m.lens=info.lens;
    if(info.valid() && !info.latitude.empty()) {
        m.gps=true; m.latitude=g_ascii_strtod(info.latitude.c_str(),nullptr);
        m.longitude=g_ascii_strtod(info.longitude.c_str(),nullptr);
    }
}
size_t delivery_count() const {
    return grid && gtk_widget_get_visible(grid)?chosen.size():1;
}
void open_delivery() {
    if(pending_draft()) return;
    if(busy || view.cropping || !photo.lock || !delivery_count()) return;
    gtk_widget_set_sensitive(export_btn,TRUE);
    gtk_menu_button_popup(GTK_MENU_BUTTON(export_btn));
}
void deliver(dd::Format f,bool original=false) {
    if(pending_draft()) return;
    if(busy || !photo.lock || view.cropping) return;
    if(!original) if(auto issue=output.validation_error(); !issue.empty()) {notify(issue,true);return;}
    if(gtk_widget_get_visible(grid)) {
        auto files=targets();
        if(files.empty()) return;
        export_selection=std::move(files);
        choose_batch(f,false,original);
    } else if(original) choose_original();
    else choose(f);
}
void write_original(const fs::path& path) {
    if(busy || !photo.lock) return;
    destination=path;
    writing=std::async(std::launch::async,[source=photo.source,path]{dd::copy_original(source,path);});
    start(false);
}
void choose_original() {
    auto* chooser=gtk_file_chooser_native_new("原始檔複本 · 保留全部中繼資料與位置",GTK_WINDOW(window),
        GTK_FILE_CHOOSER_ACTION_SAVE,"儲存複本","取消");
    gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(chooser),TRUE);
    auto name=photo.source.stem().string()+"-copy"+photo.source.extension().string();
    gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(chooser),name.c_str());
    g_signal_connect(chooser,"response",G_CALLBACK(+[](GtkNativeDialog* d,int result,Editor* e){
        if(result==GTK_RESPONSE_ACCEPT) {
            g_autoptr(GFile) file=gtk_file_chooser_get_file(GTK_FILE_CHOOSER(d));
            g_autofree char* path=file?g_file_get_path(file):nullptr;
            if(path) {
                fs::path target=path;
                if(target.extension()!=e->photo.source.extension()) target+=e->photo.source.extension();
                e->write_original(target);
            } else e->notify("請選擇本機資料夾",true);
        }
        g_object_unref(d);
    }),this);
    gtk_native_dialog_show(GTK_NATIVE_DIALOG(chooser));
}
void batch_report(const std::string& summary,const std::vector<std::string>& failures) {
    auto* body=inspector_body("匯出結果");
    auto* headline=label(body,summary.c_str(),"heading");
    gtk_label_set_max_width_chars(GTK_LABEL(headline),32);
    gtk_label_set_wrap(GTK_LABEL(headline),TRUE);
    std::string lines;
    for(auto& f:failures) lines+=f+"\n";
    if(!lines.empty()) {
        auto* detail=label(body,lines.c_str(),"caption");
        gtk_label_set_max_width_chars(GTK_LABEL(detail),36);
        gtk_label_set_wrap(GTK_LABEL(detail),TRUE);
        gtk_label_set_selectable(GTK_LABEL(detail),TRUE);
    }
    g_signal_connect(inspector,"response",G_CALLBACK(+[](GtkDialog* w,int,gpointer){gtk_window_destroy(GTK_WINDOW(w));}),nullptr);
    gtk_window_present(GTK_WINDOW(inspector));
}
void draw_histogram(cairo_t* cr,int w,int h) const {
    if(!hdr_levels.pixels) {view.after.chart(cr,w,h);return;}
    const auto& levels=hdr_levels.bins;
    const auto peak=*std::max_element(levels.begin(),levels.end());
    const double step=w/256.;
    cairo_save(cr);
    cairo_set_source_rgba(cr,.98,.72,.3,.08);
    cairo_rectangle(cr,w*.5,0,w*.5,h); cairo_fill(cr);
    for(int i=0;i<256;++i) {
        if(i<128) cairo_set_source_rgb(cr,.55,.8,.86);
        else cairo_set_source_rgb(cr,1.,.75,.4);
        double y=(h-16)*std::log1p(double(levels[i]))/std::log1p(double(peak));
        cairo_rectangle(cr,i*step,h-15-y,step+.25,y); cairo_fill(cr);
    }
    cairo_set_font_size(cr,10);
    for(int i=0;i<5;++i) {
        double x=(128+32*i)*step;
        cairo_set_source_rgba(cr,1,1,1,.45); cairo_set_line_width(cr,.8);
        cairo_move_to(cr,x,0);cairo_line_to(cr,x,h-14);cairo_stroke(cr);
        cairo_set_source_rgb(cr,.8,.84,.87);
        cairo_move_to(cr,x-(i==4?15:6),h-3);
        auto label=i?("+"+std::to_string(i)):"0 EV"; cairo_show_text(cr,label.c_str());
    }
    cairo_restore(cr);
}
