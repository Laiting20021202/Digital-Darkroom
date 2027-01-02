#pragma once
#include "color_widgets.hpp"
#include "display_profile.hpp"
#include "session.hpp"

struct ExportPanel {
    DisplayProfile monitor;
    using SpaceButtons=std::array<GtkWidget*,3>;
    static constexpr const char* spaces[]={"sRGB","Display P3","Adobe RGB (1998)"};
    SpaceButtons output_buttons{},color_buttons{};
    guint space=0;
    std::function<void()> space_changed;
    const char* space_name(bool compact=false) const {
        return compact && space==guint(dd::Space::adobe)?"Adobe RGB":spaces[space];
    }
    void select_space(guint n) {
        if(n==space || n>=std::size(spaces)) return;
        space=n;
        for(auto* b:{output_buttons[n],color_buttons[n]})
            if(b) gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b),TRUE);
        if(space_changed) space_changed();
    }
    void space_controls(GtkWidget* parent,SpaceButtons& buttons) {
        auto* options=segments(parent);
        auto changed=G_CALLBACK(+[](GtkToggleButton* b,ExportPanel* p) {
            if(gtk_toggle_button_get_active(b)) p->select_space(choice(b));
        });
        for(guint i=0;i<buttons.size();++i) {
            auto* title=i==guint(dd::Space::adobe)?"Adobe RGB":spaces[i];
            auto* b=buttons[i]=selector(options,title,buttons[0],i,changed,this);
            gtk_widget_set_size_request(b,-1,36);
            gtk_widget_set_tooltip_text(b,spaces[i]);
            gtk_accessible_update_property(GTK_ACCESSIBLE(b),GTK_ACCESSIBLE_PROPERTY_LABEL,spaces[i],-1);
        }
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(buttons[space]),TRUE);
    }
    GtkWidget *menu{}, *close_sheet{}, *quality{}, *limit{}, *compress{}, *icc_name{};
    std::function<void(dd::Format)> choose;
    std::function<void()> load_display, reset_display;

    std::function<void()> original;
    std::function<const Session&()> current;
    std::function<size_t()> count;
    std::function<bool()> in_grid;
    GtkWidget *prefix_entry{}, *sequence{}, *sharpen{}, *dimensions{}, *summary{}, *preview{}, *warning{};
    GtkWidget *gps{}, *description{}, *capture{}, *copyright_info{};
    GtkWidget *mode{}, *watermark_fields{}, *ink_text{}, *image_row{}, *image_name{};
    GtkWidget *scale{}, *offset_x{}, *offset_y{}, *opacity{}, *mark_section{};
    std::array<GtkWidget*,9> anchors{};
    std::filesystem::path png;
    guint preview_timer=0;
    ~ExportPanel() {if(preview_timer) g_source_remove(preview_timer);}

    static bool checked(GtkWidget* w) {return gtk_check_button_get_active(GTK_CHECK_BUTTON(w));}
    static int value(GtkWidget* w) {return gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(w));}
    static guint selected(GtkWidget* w) {return gtk_drop_down_get_selected(GTK_DROP_DOWN(w));}
    std::string prefix() const {return gtk_editable_get_text(GTK_EDITABLE(prefix_entry));}
    int start() const {gtk_spin_button_update(GTK_SPIN_BUTTON(sequence));return value(sequence);}
    dd::Watermark watermark() const {
        dd::Watermark mark;
        if(selected(mode)==1) mark.text=gtk_editable_get_text(GTK_EDITABLE(ink_text));
        if(selected(mode)==2) mark.image=png;
        for(size_t i=0;i<anchors.size();++i)
            if(gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(anchors[i]))) mark.anchor=int(i);
        mark.size=value(scale); mark.offset_x=value(offset_x); mark.offset_y=value(offset_y);
        mark.opacity=value(opacity);
        return mark;
    }
    std::string validation_error() const {
        auto name=prefix();
        if(name=="." || name==".." || name.find_first_of("/\\\n\r\t")!=std::string::npos || name.size()>96)
            return "請輸入有效檔名前綴，不含路徑，最多 96 位元組。";
        auto mark=watermark();
        if(selected(mode)==1 && mark.text.find_first_not_of(" \t\r\n")==std::string::npos)
            return "請輸入浮水印文字或關閉浮水印。";
        std::error_code ec;
        if(selected(mode)==2 && !std::filesystem::is_regular_file(mark.image,ec))
            return "請選擇本機 PNG 或關閉浮水印。";
        return {};
    }
    dd::ExportOptions settings(dd::Format f) const {
        for(auto* w:{quality,limit,scale,offset_x,offset_y,opacity}) gtk_spin_button_update(GTK_SPIN_BUTTON(w));
        dd::ExportOptions options;
        options.format=f;
        options.space=dd::Space(space);
        options.quality=value(quality);
        options.max_edge=value(limit);
        options.compress=checked(compress);
        options.sharpen=int(selected(sharpen));
        options.include_gps=checked(gps);
        options.include_description=checked(description);
        options.include_capture=checked(capture);
        options.include_copyright=checked(copyright_info);
        options.watermark=watermark();
        return options;
    }
    void update_summary() {
        if(!summary) return;
        auto n=count?count():size_t(current && current().original.width);
        std::string title=std::to_string(n)+" 張";
        if(in_grid && in_grid()) {
            auto edge=value(limit);
            title+=edge?"  ·  每張長邊上限 "+std::to_string(edge)+" px":"  ·  各張裁切後原尺寸";
            title+="\n浮水印以編輯中的相片示意";
        } else if(current && current().original.width) {
            const auto& photo=current();
            auto [w,h]=dd::output_size(photo.original,photo.edits.geometry);
            int edge=std::max(w,h),cap=value(limit);
            if(cap && cap<edge) {
                w=std::max(1,int((int64_t(w)*cap+edge/2)/edge));
                h=std::max(1,int((int64_t(h)*cap+edge/2)/edge));
            }
            title+="  ·  目前 "+std::to_string(w)+" × "+std::to_string(h)+" px";
            title+=photo.edits.hdr?"  ·  HDR":"  ·  SDR";
        }
        title+=checked(gps)?"\n保留位置資訊":"\n移除位置資訊";
        text(summary,title);
    }
    void preview_mark() {
        auto error=validation_error();
        text(warning,error);
        gtk_widget_set_visible(warning,!error.empty());
        gtk_widget_set_visible(preview,FALSE);
        if(!error.empty() || !current || !current().small.width || !selected(mode)) return;
        try {
            const auto& photo=current();
            auto image=dd::preview(photo.small,256);
            auto [w,h]=dd::output_size(image,photo.edits.geometry);
            auto overlay=dd::watermark_overlay(w,h,watermark());
            std::vector<guchar> rgb(size_t(w)*h*3);
            std::vector<uint16_t> row(size_t(w)*3);
            for(int y=0;y<h;++y) {
                dd::render_row(image,photo.edits,y,row.data());
                std::transform(row.begin(),row.end(),rgb.begin()+row.size()*y,[](uint16_t v){return guchar((v+128)/257);});
            }
            auto linear=[](float c) {
                c/=255.f;
                return c<=.04045f?c/12.92f:std::pow((c+.055f)/1.055f,2.4f);
            };
            for(int y=0;y<overlay.height;++y) for(int x=0;x<overlay.width;++x) {
                auto* ink=&overlay.rgba[4*(y*overlay.width+x)];
                auto* dst=&rgb[3*((y+overlay.y)*w+x+overlay.x)];
                for(int k=0;k<3;++k) {
                    auto c=std::lerp(linear(dst[k]),linear(ink[k]),ink[3]/255.f);
                    auto v=c<=.0031308f?12.92f*c:1.055f*std::pow(c,1/2.4f)-.055f;
                    dst[k]=guchar(std::lround(255*std::clamp(v,0.f,1.f)));
                }
            }
            g_autoptr(GBytes) bytes=g_bytes_new(rgb.data(),rgb.size());
            g_autoptr(GdkTexture) texture=gdk_memory_texture_new(w,h,GDK_MEMORY_R8G8B8,bytes,3*w);
            gtk_picture_set_paintable(GTK_PICTURE(preview),GDK_PAINTABLE(texture));
            gtk_widget_set_visible(preview,TRUE);
        } catch(const std::exception& ex) {
            text(warning,ex.what());gtk_widget_set_visible(warning,TRUE);
        }
    }
    void refresh_mark() {
        bool enabled=selected(mode)!=0;
        gtk_widget_set_visible(watermark_fields,enabled);
        gtk_widget_set_visible(ink_text,selected(mode)==1);
        gtk_widget_set_visible(image_row,selected(mode)==2);
        if(preview_timer) g_source_remove(std::exchange(preview_timer,0));
        if(!gtk_widget_get_mapped(menu)) return;
        preview_timer=g_timeout_add(100,[](gpointer data)->gboolean {
            auto* self=static_cast<ExportPanel*>(data);
            self->preview_timer=0;
            if(gtk_widget_get_mapped(self->summary)) self->preview_mark();
            return G_SOURCE_REMOVE;
        },this);
    }
    void choose_png() {
        auto* d=gtk_file_chooser_native_new("圖像浮水印",GTK_WINDOW(gtk_widget_get_root(menu)),
                                             GTK_FILE_CHOOSER_ACTION_OPEN,"選取","取消");
        auto* filter=gtk_file_filter_new();
        gtk_file_filter_add_mime_type(filter,"image/png");
        gtk_file_filter_set_name(filter,"PNG");
        gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d),filter);
        gtk_native_dialog_set_modal(GTK_NATIVE_DIALOG(d),TRUE);
        g_signal_connect(d,"response",G_CALLBACK(+[](GtkNativeDialog* dialog,int r,ExportPanel* p){
            if(r==GTK_RESPONSE_ACCEPT) {
                g_autoptr(GFile) file=gtk_file_chooser_get_file(GTK_FILE_CHOOSER(dialog));
                g_autofree char* path=file?g_file_get_path(file):nullptr;
                if(path) {
                    p->png=path;
                    g_autofree char* name=g_filename_display_basename(path);
                    text(p->image_name,name);
                    gtk_widget_set_tooltip_text(p->image_name,name);
                }
            }
            g_object_unref(dialog);
            gtk_menu_button_popup(GTK_MENU_BUTTON(p->menu));
            p->refresh_mark();
        }),this);
        gtk_native_dialog_show(GTK_NATIVE_DIALOG(d));
    }
    void profile_label() {
        auto name=monitor.name();
        auto* value=name.empty()?nullptr:g_filename_display_name(name.c_str());
        text(icc_name,value?value:"sRGB · 預設");
        gtk_widget_set_tooltip_text(icc_name,value);
        g_free(value);
    }

    void build(GtkWidget* parent) {
        menu=parent;
        auto* pop=gtk_popover_new();
        auto* sheet=box(nullptr,5,true);
        auto* top=box(sheet,6);
        gtk_widget_set_margin_start(top,6);
        label(top,"匯出為","heading",true);
        close_sheet=button(top,"window-close-symbolic","關閉","關閉匯出選單",G_CALLBACK(+[](GtkButton*,ExportPanel* p){
            gtk_menu_button_popdown(GTK_MENU_BUTTON(p->menu));
        }),this,"flat");
        gtk_widget_set_size_request(close_sheet,-1,38);
        auto* scroll=add(sheet,gtk_scrolled_window_new());
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
        gtk_scrolled_window_set_max_content_height(GTK_SCROLLED_WINDOW(scroll),255);
        gtk_scrolled_window_set_propagate_natural_height(GTK_SCROLLED_WINDOW(scroll),TRUE);
        auto* content=box(nullptr,6,true);
        gtk_widget_set_margin_start(content,6);gtk_widget_set_margin_end(content,6);
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll),content);
        // Route wheel detents to the whole sheet before a spin button can
        // silently change a setting. Preserve GTK kinetic touchpad scrolling.
        gtk_widget_set_focusable(scroll,TRUE);
        auto* wheel=gtk_event_controller_legacy_new();
        gtk_event_controller_set_propagation_phase(wheel,GTK_PHASE_CAPTURE);
        g_signal_connect(wheel,"event",G_CALLBACK(+[](GtkEventControllerLegacy*,GdkEvent* event,GtkScrolledWindow* sw)->gboolean {
            auto* viewport=gtk_scrolled_window_get_child(sw);
            if(gdk_event_get_event_type(event)==GDK_KEY_PRESS && GTK_IS_VIEWPORT(viewport))
                gtk_viewport_set_scroll_to_focus(GTK_VIEWPORT(viewport),TRUE);
            if(gdk_event_get_event_type(event)!=GDK_SCROLL) return FALSE;
            // Text entries try to keep their caret visible during the scroll.
            // Returning focus to the sheet stops them from scrolling it back.
            if(GTK_IS_VIEWPORT(viewport)) gtk_viewport_set_scroll_to_focus(GTK_VIEWPORT(viewport),FALSE);
            auto* root=gtk_widget_get_root(GTK_WIDGET(sw));
            auto* focused=root?gtk_root_get_focus(root):nullptr;
            if(focused && gtk_widget_is_ancestor(focused,GTK_WIDGET(sw))) gtk_widget_grab_focus(GTK_WIDGET(sw));
            auto direction=gdk_scroll_event_get_direction(event);
            if(direction!=GDK_SCROLL_DOWN && direction!=GDK_SCROLL_UP) return FALSE;
            auto* adjustment=gtk_scrolled_window_get_vadjustment(sw);
            double step=std::clamp(.18*gtk_adjustment_get_page_size(adjustment),24.,72.);
            gtk_adjustment_set_value(adjustment,gtk_adjustment_get_value(adjustment)+
                (direction==GDK_SCROLL_DOWN?step:-step));
            return TRUE;
        }),scroll);
        gtk_widget_add_controller(scroll,wheel);
        gtk_popover_set_child(GTK_POPOVER(pop),sheet);
        gtk_menu_button_set_popover(GTK_MENU_BUTTON(menu),pop);
        summary=label(content,"","muted");
        gtk_label_set_wrap(GTK_LABEL(summary),TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(summary),28);
        label(content,"輸出色彩空間","caption");
        space_controls(content,output_buttons);
        auto spin=[](GtkWidget* fields,const char* name,int min,int max,int value){
            auto* line=box(fields,10);
            label(line,name,"caption",true);
            auto* w=add(line,gtk_spin_button_new_with_range(min,max,1),"color-control");
            gtk_accessible_update_property(GTK_ACCESSIBLE(w),GTK_ACCESSIBLE_PROPERTY_LABEL,name,-1);
            gtk_spin_button_set_numeric(GTK_SPIN_BUTTON(w),TRUE);
            gtk_spin_button_set_value(GTK_SPIN_BUTTON(w),value);
            return w;
        };
        quality=spin(content,"JPEG 品質",1,100,95);
        const char* dimensions_list[]={"最大可用尺寸","小 · 2048 px","自訂",nullptr};
        dimensions=add(content,gtk_drop_down_new_from_strings(dimensions_list),"color-control");
        limit=spin(content,"長邊 px · 0 原尺寸",0,65535,0);
        g_signal_connect(dimensions,"notify::selected",G_CALLBACK(+[](GtkDropDown* d,GParamSpec*,ExportPanel* p){
            auto i=gtk_drop_down_get_selected(d);
            if(i<2) gtk_spin_button_set_value(GTK_SPIN_BUTTON(p->limit),i==1?2048:0);
            else gtk_widget_grab_focus(p->limit);
        }),this);
        compress=add(content,gtk_check_button_new_with_label("TIFF 無損壓縮"));
        gtk_check_button_set_active(GTK_CHECK_BUTTON(compress),TRUE);
        auto* sharp=box(content,6);
        label(sharp,"輸出銳利化","caption",true);
        const char* levels[]={"關閉","低","標準","高",nullptr};
        sharpen=add(sharp,gtk_drop_down_new_from_strings(levels),"color-control");
        auto section=[&](const char* title) {
            auto* more=add(content,gtk_expander_new(title));
            auto* fields=box(nullptr,6,true);
            gtk_expander_set_child(GTK_EXPANDER(more),fields);
            return fields;
        };
        auto* private_fields=section("中繼資料");
        label(private_fields,"只保留勾選且原本已有的資訊。","muted");
        copyright_info=add(private_fields,gtk_check_button_new_with_label("版權"));
        description=add(private_fields,gtk_check_button_new_with_label("標題、說明與關鍵字"));
        capture=add(private_fields,gtk_check_button_new_with_label("拍攝資訊"));
        gps=add(private_fields,gtk_check_button_new_with_label("位置資訊（GPS）"));
        auto* naming=section("自訂檔案名稱 · 批次");
        prefix_entry=add(naming,gtk_entry_new());
        gtk_entry_set_placeholder_text(GTK_ENTRY(prefix_entry),"檔名前綴（選填）");
        gtk_entry_set_max_length(GTK_ENTRY(prefix_entry),96);
        sequence=spin(naming,"起始序號",1,999999,1);
        mark_section=section("浮水印");
        const char* kinds[]={"關閉","文字","圖像 · PNG",nullptr};
        mode=add(mark_section,gtk_drop_down_new_from_strings(kinds),"color-control");
        ink_text=add(mark_section,gtk_entry_new());
        gtk_entry_set_placeholder_text(GTK_ENTRY(ink_text),"輸入浮水印文字");
        gtk_entry_set_max_length(GTK_ENTRY(ink_text),256);
        image_row=box(mark_section,6);
        button(image_row,nullptr,"選擇 PNG","選擇本機 PNG，最多 16 MP",G_CALLBACK(+[](GtkButton*,ExportPanel* p){
            p->choose_png();
        }),this,"compact");
        image_name=label(image_row,"支援透明背景","muted",true);
        gtk_label_set_ellipsize(GTK_LABEL(image_name),PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(GTK_LABEL(image_name),12);
        watermark_fields=box(mark_section,5,true);
        preview=add(watermark_fields,gtk_picture_new());
        gtk_widget_set_size_request(preview,160,118);
        gtk_widget_set_tooltip_text(preview,"浮水印位置預覽 · sRGB");
        auto* positions=box(watermark_fields,8);
        label(positions,"錨點","caption",true);
        auto* grid=add(positions,gtk_grid_new());
        gtk_grid_set_column_homogeneous(GTK_GRID(grid),TRUE);
        const char* marks[]={"↖","↑","↗","←","●","→","↙","↓","↘"};
        const char* positions_tw[]={"左上","上方","右上","左方","中央","右方","左下","下方","右下"};
        for(int i=0;i<9;++i) {
            auto* anchor=anchors[i]=gtk_toggle_button_new_with_label(marks[i]);
            gtk_widget_add_css_class(anchor,"compact");
            gtk_widget_set_tooltip_text(anchor,positions_tw[i]);
            gtk_accessible_update_property(GTK_ACCESSIBLE(anchor),GTK_ACCESSIBLE_PROPERTY_LABEL,positions_tw[i],-1);
            if(i) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(anchor),GTK_TOGGLE_BUTTON(anchors[0]));
            gtk_grid_attach(GTK_GRID(grid),anchor,i%3,i/3,1,1);
        }
        gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(anchors[8]),TRUE);
        scale=spin(watermark_fields,"大小 %",1,100,5);
        offset_x=spin(watermark_fields,"水平偏移 %",0,50,3);
        offset_y=spin(watermark_fields,"垂直偏移 %",0,50,3);
        opacity=spin(watermark_fields,"不透明度 %",0,100,70);
        add(sheet,gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        warning=label(sheet,"","accent");
        gtk_label_set_max_width_chars(GTK_LABEL(warning),21);
        gtk_label_set_wrap(GTK_LABEL(warning),TRUE);
        gtk_widget_set_visible(warning,FALSE);
        g_signal_connect(mode,"notify::selected",G_CALLBACK(+[](GtkDropDown*,GParamSpec*,ExportPanel* p){p->refresh_mark();}),this);
        g_signal_connect(mode,"map",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){p->refresh_mark();}),this);
        for(auto* a:anchors)
            g_signal_connect(a,"toggled",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){p->refresh_mark();}),this);
        for(auto* w:{ink_text,prefix_entry})
            g_signal_connect(w,"changed",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){p->refresh_mark();}),this);
        for(auto* w:{scale,offset_x,offset_y,opacity})
            g_signal_connect(w,"value-changed",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){p->refresh_mark();}),this);
        g_signal_connect(gps,"toggled",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){p->update_summary();}),this);
        g_signal_connect(limit,"value-changed",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){
            auto edge=value(p->limit);
            gtk_drop_down_set_selected(GTK_DROP_DOWN(p->dimensions),edge==0?0:edge==2048?1:2);
            p->update_summary();
        }),this);
        g_signal_connect(content,"unmap",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){
            if(p->preview_timer) g_source_remove(std::exchange(p->preview_timer,0));
        }),this);
        g_signal_connect(content,"map",G_CALLBACK(+[](GtkWidget*,ExportPanel* p){p->update_summary();p->refresh_mark();}),this);
        refresh_mark();
        auto* footer=box(sheet,5);
        gtk_widget_set_margin_bottom(footer,3);
        const char* labels[]={"JPEG","TIFF 16","HDR TIFF 32"};
        const char* descriptions[]={"匯出 JPEG","匯出 16 位元 TIFF","匯出 32 位元浮點 TIFF，強制使用 HDR 顯影"};
        for(auto f:{dd::Format::jpeg,dd::Format::tiff16,dd::Format::tiff32}) {
            auto* b=button(footer,nullptr,labels[int(f)],descriptions[int(f)],G_CALLBACK(+[](GtkButton* b,ExportPanel* p){
                if(auto issue=p->validation_error(); !issue.empty()) {
                    text(p->warning,issue);gtk_widget_set_visible(p->warning,TRUE);return;
                }
                gtk_menu_button_popdown(GTK_MENU_BUTTON(p->menu));
                p->choose(dd::Format(GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"format"))));
            }),this,"compact");
            gtk_widget_set_hexpand(b,TRUE);
            if(f==dd::Format::jpeg) gtk_widget_add_css_class(b,"primary");
            gtk_accessible_update_property(GTK_ACCESSIBLE(b),GTK_ACCESSIBLE_PROPERTY_LABEL,descriptions[int(f)],-1);
            g_object_set_data(G_OBJECT(b),"format",GINT_TO_POINTER(int(f)));
        }
        label(content,"32 位元 TIFF 強制使用 HDR 顯影。","accent");
        label(content,"即使未啟用 HDR，匯出結果仍會改變。","muted");
        label(content,"請先在「光線」檢查 SDR 預覽。","muted");
        add(content,gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        button(content,nullptr,"原始檔複本","直接複製原始檔，保留所有中繼資料",G_CALLBACK(+[](GtkButton*,ExportPanel* p){
            gtk_menu_button_popdown(GTK_MENU_BUTTON(p->menu));
            if(p->original) p->original();
        }),this,"flat");
        auto* caution=label(content,"原始檔複本不含編輯與浮水印，仍可能包含位置及私人資訊。","accent");
        gtk_label_set_wrap(GTK_LABEL(caution),TRUE);
        gtk_label_set_max_width_chars(GTK_LABEL(caution),21);
        add(content,gtk_separator_new(GTK_ORIENTATION_HORIZONTAL));
        auto* screen=box(content,6);
        label(screen,"螢幕 ICC","heading");
        icc_name=label(screen,"","muted",true);
        gtk_label_set_ellipsize(GTK_LABEL(icc_name),PANGO_ELLIPSIZE_MIDDLE);
        gtk_label_set_max_width_chars(GTK_LABEL(icc_name),16);
        profile_label();
        auto* actions=box(content,6);
        button(actions,nullptr,"選擇描述檔","僅轉換本視窗相片預覽",G_CALLBACK(+[](GtkButton*,ExportPanel* p){
            gtk_menu_button_popdown(GTK_MENU_BUTTON(p->menu));
            p->load_display();
        }),this,"compact");
        button(actions,nullptr,"恢復預設","停止額外螢幕轉色",G_CALLBACK(+[](GtkButton*,ExportPanel* p){
            p->reset_display();
        }),this,"compact");
    }
};
