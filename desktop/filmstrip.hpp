#pragma once

#include "thumbnail.hpp"
#include <gtk/gtk.h>
#include <libraw/libraw.h>

#include <algorithm>
#include <fstream>
#include <functional>
#include <unordered_map>

struct Filmstrip {
    GtkWidget* widget{};
    std::vector<std::filesystem::path> paths;

    void build(GtkWidget* parent, std::function<void(size_t)> select) {
        on_select = std::move(select);
        widget = gtk_scrolled_window_new();
        gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(widget), GTK_POLICY_AUTOMATIC, GTK_POLICY_NEVER);
        gtk_box_append(GTK_BOX(parent), widget);
        row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 6);
        gtk_widget_add_css_class(row, "filmstrip");
        gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(widget), row);
        auto* wheel = gtk_event_controller_scroll_new(GTK_EVENT_CONTROLLER_SCROLL_BOTH_AXES);
        g_signal_connect(wheel, "scroll", G_CALLBACK(+[](GtkEventControllerScroll*, double dx, double dy,
                                                       Filmstrip* self) -> gboolean {
            if (dx || !dy) return FALSE;
            auto* a = self->scroll();
            gtk_adjustment_set_value(a, gtk_adjustment_get_value(a) + dy * 70);
            return TRUE;
        }), this);
        gtk_widget_add_controller(widget, wheel);
        for(auto signal:{"value-changed","changed"})
            g_signal_connect(scroll(),signal,G_CALLBACK(+[](GtkAdjustment*,Filmstrip* strip){
                strip->window_changed();
            }),this);
    }

    size_t append(const std::vector<std::filesystem::path>& files) {
        size_t first = none;
        for (const auto& file : files) {
            std::error_code ec;
            auto key = std::filesystem::weakly_canonical(file, ec);
            const auto [it, added] = indices.emplace(ec ? file : key, paths.size());
            if (first == none) first = it->second;
            if (!added) continue;
            paths.push_back(file);
            add_tile(it->second);
        }
        window_changed();
        return first;
    }

    std::vector<size_t> visible;
    bool included(size_t i) const {
        return i<tiles.size() && gtk_widget_get_visible(tiles[i].button);
    }
    size_t neighbor(size_t from,int delta) const {
        if(visible.empty()) return none;
        auto it=std::find(visible.begin(),visible.end(),from);
        if(it==visible.end()) return delta<0?visible.back():visible.front();
        if(delta<0) return it==visible.begin()?none:*std::prev(it);
        return ++it==visible.end()?none:*it;
    }
    void invalidate(const std::vector<std::filesystem::path>& changed,const std::filesystem::path& active) {
        for(const auto& path:changed) {
            if(path==active) continue;
            auto it=std::find(paths.begin(),paths.end(),path);
            if(it==paths.end()) continue;
            auto& t=tiles[it-paths.begin()];
            t.attempted=false;
            gtk_picture_set_paintable(GTK_PICTURE(t.picture),nullptr);
            gtk_widget_set_visible(t.badge,TRUE);
        }
        window_changed();
    }
    template<class Catalog>
    void filter(const Catalog& library) {
        visible.clear();
        for(size_t i=0;i<tiles.size();++i) {
            bool show=library.matches(paths[i]);
            gtk_widget_set_visible(tiles[i].button,show);
            if(show) visible.push_back(i);
            auto mark=library.mark(paths[i]);
            std::string tag=mark.flag>0?"⚑ ":mark.flag<0?"× ":"";
            if(mark.stars) tag+=std::to_string(mark.stars)+"★";
            gtk_label_set_text(GTK_LABEL(tiles[i].tag),tag.c_str());
            gtk_widget_set_visible(tiles[i].tag,!tag.empty());
        }
        library.sort(paths,visible);
        GtkWidget* prev=nullptr;
        for(auto i:visible) {
            auto* child=tiles[i].button;
            if(gtk_widget_get_prev_sibling(child)!=prev) gtk_box_reorder_child_after(GTK_BOX(row),child,prev);
            prev=child;
        }
        if(tick && !included(selected)) {
            gtk_widget_remove_tick_callback(widget,tick);
            tick=0;
        }
        window_changed();
    }

    void mark(size_t index, const Session& photo) {
        if (index >= tiles.size()) return;
        auto& tile = tiles[index];
        if (selected != index) {
            if (selected != none) gtk_widget_remove_css_class(tiles[selected].button, "selected");
            selected = index;
            gtk_widget_add_css_class(tile.button, "selected");
            // Newly appended buttons get their coordinates on the next GTK layout.
            if (!tick && included(selected)) tick = gtk_widget_add_tick_callback(widget, reveal, this, nullptr);
        }
        gtk_widget_set_visible(tile.badge, photo.edits != photo.baseline);
        if (photo.small.rgb.empty()) return;
        auto small = dd::preview(photo.small, 128);
        auto size = dd::output_size(small, photo.edits.geometry);
        auto* pixels = gdk_pixbuf_new(GDK_COLORSPACE_RGB, FALSE, 8, size.width, size.height);
        if (!pixels) return;
        std::vector<uint16_t> line(size.width * 3);
        for (int y = 0; y < size.height; ++y) {
            dd::render_row(small, photo.edits, y, line.data());
            auto* dst = gdk_pixbuf_get_pixels(pixels) + y * gdk_pixbuf_get_rowstride(pixels);
            std::transform(line.begin(), line.end(), dst, [](uint16_t v) { return (v + 128) / 257; });
        }
        tile.show(pixels);
        g_object_unref(pixels);
    }


    // The grid and strip share textures, including the edited thumbnail.
    void grid_page(size_t offset,size_t count) {
        grid_first=offset; grid_count=count; window_changed();
    }
    GtkWidget* grid_image(size_t i) const {
        auto* p=gtk_picture_new();
        g_object_bind_property(tiles[i].picture,"paintable",p,"paintable",G_BINDING_SYNC_CREATE);
        return p;
    }
private:
    size_t grid_first=0, grid_count=0;
    static constexpr size_t none = size_t(-1);
    struct Tile {
        GtkWidget *button, *number, *picture, *badge, *tag;
        bool attempted=false, in_window=false;
        void show(GdkPixbuf* pixels) {
            gtk_picture_set_pixbuf(GTK_PICTURE(picture), pixels);
            gtk_widget_set_visible(number, FALSE);
        }
        bool ready() const { return gtk_picture_get_paintable(GTK_PICTURE(picture)) != nullptr; }
    };
    GtkWidget* row{};
    std::vector<Tile> tiles;
    std::unordered_map<std::filesystem::path, size_t> indices;
    std::function<void(size_t)> on_select;
    size_t selected=none, next=0, last=0, decoding=none;
    guint tick = 0;
    bool loading = false;

    GtkAdjustment* scroll() const {
        return gtk_scrolled_window_get_hadjustment(GTK_SCROLLED_WINDOW(widget));
    }

    static gboolean reveal(GtkWidget*, GdkFrameClock*, gpointer data) {
        auto* self = static_cast<Filmstrip*>(data);
        auto* button = self->tiles[self->selected].button;
        graphene_rect_t r;
        if (!gtk_widget_compute_bounds(button, self->row, &r) || r.size.width <= 0)
            return G_SOURCE_CONTINUE;
        gtk_adjustment_clamp_page(self->scroll(), r.origin.x, r.origin.x + r.size.width + 24);
        self->tick = 0;
        return G_SOURCE_REMOVE;
    }

    void add_tile(size_t index) {
        auto* button = gtk_button_new();
        gtk_widget_add_css_class(button, "thumb");
        gtk_widget_set_focus_on_click(button, FALSE);
        char* name = g_filename_display_basename(paths[index].c_str());
        gtk_widget_set_tooltip_text(button, name);
        gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, name, -1);
        g_free(name);
        auto* overlay = gtk_overlay_new();
        gtk_widget_set_size_request(overlay, 78, 52);
        auto* number = gtk_label_new(std::to_string(index+1).c_str());
        gtk_overlay_set_child(GTK_OVERLAY(overlay), number);
        auto* picture = gtk_picture_new();
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), picture);
        auto* badge = gtk_image_new_from_icon_name("document-edit-symbolic");
        gtk_image_set_pixel_size(GTK_IMAGE(badge), 12);
        gtk_widget_add_css_class(badge, "edited");
        gtk_widget_set_halign(badge, GTK_ALIGN_END);
        gtk_widget_set_valign(badge, GTK_ALIGN_END);
        gtk_widget_set_visible(badge, FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay), badge);
        auto* tag=gtk_label_new("");
        gtk_widget_add_css_class(tag,"film-tag");
        gtk_widget_set_halign(tag,GTK_ALIGN_START);
        gtk_widget_set_valign(tag,GTK_ALIGN_END);
        gtk_widget_set_visible(tag,FALSE);
        gtk_overlay_add_overlay(GTK_OVERLAY(overlay),tag);
        gtk_button_set_child(GTK_BUTTON(button), overlay);
        gtk_box_append(GTK_BOX(row), button);
        g_object_set_data(G_OBJECT(button), "index", GSIZE_TO_POINTER(index));
        g_signal_connect(button, "clicked", G_CALLBACK(+[](GtkButton* b, Filmstrip* self) {
            self->on_select(GPOINTER_TO_SIZE(g_object_get_data(G_OBJECT(b), "index")));
        }), this);
        tiles.push_back({button, number, picture, badge, tag});
        visible.push_back(index);
    }

    // Only one thumbnail is decoded at a time. No Session, widget or path-vector
    // storage is touched by the worker, even if another import reallocates it.
    struct Job {
        std::filesystem::path path;
        GWeakRef strip;
        Job(const std::filesystem::path& p, GtkWidget* widget) : path(p) { g_weak_ref_init(&strip, widget); }
        ~Job() { g_weak_ref_clear(&strip); }
    };

    static GdkPixbuf* decode(const std::filesystem::path& path) {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(path, ec)) return nullptr;
        if(auto* developed=load_thumbnail(path)) return developed;
        std::ifstream file(path, std::ios::binary);
        unsigned char header[2];
        if (!file.read(reinterpret_cast<char*>(header), 2)) return nullptr;
        GdkPixbuf* pixels = nullptr;
        auto suffix=path.extension().string();
        for(auto& c:suffix) c=g_ascii_tolower(c);
        if ((header[0] == 255 && header[1] == 216) || (header[0]==137 && header[1]==80) ||
            suffix==".tiff" || suffix==".tif") {
            pixels = gdk_pixbuf_new_from_file_at_scale(path.c_str(), 156, 104, TRUE, nullptr);
        } else {
            auto raw = std::make_unique<LibRaw>();
            const auto& thumb = raw->imgdata.thumbnail;
            if (raw->open_file(path.c_str()) || thumb.tlength > 32 * 1024 * 1024 ||
                raw->unpack_thumb() || thumb.tformat != LIBRAW_THUMBNAIL_JPEG || !thumb.thumb)
                return nullptr;
            auto* input = g_memory_input_stream_new_from_data(thumb.thumb, thumb.tlength, nullptr);
            pixels = gdk_pixbuf_new_from_stream_at_scale(input, 156, 104, TRUE, nullptr, nullptr);
            g_object_unref(input);
            // Cameras often store orientation only in the RAW container.
            const auto& sizes = raw->imgdata.sizes;
            constexpr const char* orientation[] = {"1", "2", "4", "3", "5", "8", "6", "7"};
            if (pixels && !gdk_pixbuf_get_option(pixels, "orientation") &&
                sizes.flip > 0 && sizes.flip < 8 &&
                (sizes.width > sizes.height) == (gdk_pixbuf_get_width(pixels) > gdk_pixbuf_get_height(pixels)))
                gdk_pixbuf_set_option(pixels, "orientation", orientation[sizes.flip]);
        }
        if (!pixels) return nullptr;
        auto* upright = gdk_pixbuf_apply_embedded_orientation(pixels);
        g_object_unref(pixels);
        return upright;
    }

    static void completed(GObject*, GAsyncResult* result, gpointer data) {
        auto* task = G_TASK(result);
        auto* job = static_cast<Job*>(g_task_get_task_data(task));
        auto* strip = g_weak_ref_get(&job->strip);
        if (!strip) return;
        auto* self = static_cast<Filmstrip*>(data);
        auto* pixels = static_cast<GdkPixbuf*>(g_task_propagate_pointer(task, nullptr));
        auto& tile = self->tiles[self->decoding];
        if (pixels) {
            if (!tile.ready() && self->warm(self->decoding)) tile.show(pixels); // Never replace a developed preview.
            g_object_unref(pixels);
        }
        self->load_next();
        g_object_unref(strip);
    }

    // Keep one screen on either side warm. Drop textures, not edit history,
    // when the strip scrolls past them. Numbered placeholders stay selectable.
    bool warm(size_t i) const {
        return i<tiles.size() && tiles[i].in_window;
    }
    std::vector<size_t> window;
    void window_changed() {
        auto* a=scroll();
        const double page=std::max(1.,gtk_adjustment_get_page_size(a));
        const double pitch=visible.empty()?92.:std::max(80.,(gtk_adjustment_get_upper(a)-18)/visible.size());
        const size_t start=std::min(visible.size(),size_t(std::max(0.,gtk_adjustment_get_value(a)-page)/pitch));
        const size_t end=std::min(visible.size(),start+std::min<size_t>(192,3*size_t(page/pitch)+8));
        for(auto i:window) tiles[i].in_window=false;
        for(size_t k=start;k<end;++k) tiles[visible[k]].in_window=true;
        for(size_t k=grid_first;k<std::min(visible.size(),grid_first+grid_count);++k)
            tiles[visible[k]].in_window=true;
        for(auto i:window) if(!warm(i) && i!=selected) {
            auto& t=tiles[i];
            gtk_picture_set_paintable(GTK_PICTURE(t.picture),nullptr);
            gtk_widget_set_visible(t.number,TRUE);
            t.attempted=false;
        }
        window.assign(visible.begin()+start,visible.begin()+end);
        for(size_t k=grid_first;k<std::min(visible.size(),grid_first+grid_count);++k)
            if(k<start || k>=end) window.push_back(visible[k]);
        next=0; last=window.size();
        if(!loading) load_next();
    }

    void load_next() {
        while(next<last && (tiles[window[next]].attempted || tiles[window[next]].ready())) ++next;
        loading=next<last;
        if (!loading) return;
        auto* task = g_task_new(nullptr, nullptr, completed, this);
        decoding=window[next++];
        tiles[decoding].attempted=true;
        g_task_set_task_data(task, new Job(paths[decoding], widget),
                             [](gpointer p) { delete static_cast<Job*>(p); });
        g_task_run_in_thread(task, [](GTask* task, gpointer, gpointer input, GCancellable*) {
            GdkPixbuf* pixels = nullptr;
            try { pixels = decode(static_cast<Job*>(input)->path); }
            catch (...) { /* The numbered fallback remains selectable. */ }
            g_task_return_pointer(task, pixels, pixels ? g_object_unref : nullptr);
        });
        g_object_unref(task);
    }
};
