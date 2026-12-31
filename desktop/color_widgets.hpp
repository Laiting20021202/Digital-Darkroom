#pragma once

#include "widgets.hpp"
#include "image.hpp"
#include <algorithm>
#include <cmath>
#include <functional>
#include <utility>

struct ColorSettings {
    dd::Edits state;
    std::function<void(dd::Edits,int)> edit;
};

// GTK callbacks refer to this object. Keep it in the editor or a fixed array.
struct ColorSlider {
    GtkWidget *row{}, *scale{}, *number{};
    std::function<void(float)> change;
    std::function<void(bool)> clipping;
    double current=0, initial=0, step=1;
    int digits=0;
    bool updating=false, initialized=false;
    bool checking=false;
    unsigned touches=0;

    void check_clipping(bool value) {
        if (checking==value) return;
        checking=value;
        if (clipping) clipping(value);
    }

    void set(double value,double reset_value=0) {
        if (!row || (initialized && value==current && initial==reset_value &&
                     gtk_range_get_value(GTK_RANGE(scale))==value)) return;
        initialized=true;
        current=value;
        initial=reset_value;
        updating=true;
        gtk_range_set_value(GTK_RANGE(scale),value);
        updating=false;
        show_value();
    }

    void show_value() {
        char buf[48];
        g_ascii_formatd(buf,sizeof(buf),digits==2?"%.2f":digits?"%.1f":"%.0f",current);
        gtk_editable_set_text(GTK_EDITABLE(number),buf);
        gtk_widget_remove_css_class(number,"invalid");
        if (std::abs(current-initial) >= step*.5) gtk_widget_add_css_class(number,"changed");
        else gtk_widget_remove_css_class(number,"changed");
    }

    bool commit() {
        std::string input=gtk_editable_get_text(GTK_EDITABLE(number));
        std::replace(input.begin(),input.end(),',','.');
        char* end=nullptr;
        double v=g_ascii_strtod(input.c_str(),&end);
        auto* a=gtk_range_get_adjustment(GTK_RANGE(scale));
        if (input.empty() || *end || input.find_first_not_of("0123456789+-.")!=std::string::npos ||
            !std::isfinite(v) || v<gtk_adjustment_get_lower(a) || v>gtk_adjustment_get_upper(a)) {
            gtk_widget_add_css_class(number,"invalid");
            return false;
        }
        v=std::round(v/step)*step;
        if (std::abs(v-current)>=step*.5) change(float(v));
        show_value();
        return true;
    }

    void build(GtkWidget* parent,const char* title,double low,double high,double increment,
               const char* style,std::function<void(float)> callback) {
        change=std::move(callback);
        step=increment;
        digits=step<.1?2:step<1?1:0;
        row=box(parent,0,true);
        auto* top=box(row,4);
        auto* caption=label(top,title,"caption",true);
        gtk_widget_set_tooltip_text(caption,"按兩下重設此項");
        auto* click=gtk_gesture_click_new();
        g_signal_connect(click,"pressed",G_CALLBACK(+[](GtkGestureClick*,int count,double,double,ColorSlider* s) {
            if (count==2) s->change(float(s->initial));
        }),this);
        gtk_widget_add_controller(caption,GTK_EVENT_CONTROLLER(click));
        number=add(top,gtk_entry_new(),"value-entry");
        gtk_editable_set_width_chars(GTK_EDITABLE(number),5);
        gtk_editable_set_max_width_chars(GTK_EDITABLE(number),6);
        gtk_entry_set_alignment(GTK_ENTRY(number),.5f);
        gtk_entry_set_max_length(GTK_ENTRY(number),12);
        gtk_widget_set_tooltip_text(number,"輸入數值，Enter 確認，Esc 取消");
        gtk_accessible_update_property(GTK_ACCESSIBLE(number),GTK_ACCESSIBLE_PROPERTY_LABEL,title,-1);
        scale=add(row,gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL,low,high,step),"slider");
        if (style) gtk_widget_add_css_class(scale,style);
        gtk_scale_set_has_origin(GTK_SCALE(scale),FALSE);
        gtk_scale_set_draw_value(GTK_SCALE(scale),FALSE);
        gtk_range_set_round_digits(GTK_RANGE(scale),digits);
        gtk_widget_set_tooltip_text(scale,"點滑塊兩側逐步調整，Shift 拖曳微調，按兩下滑塊重設");
        gtk_accessible_update_property(GTK_ACCESSIBLE(scale),GTK_ACCESSIBLE_PROPERTY_LABEL,title,-1);
        // Observe without claiming the pointer sequence owned by GtkRange.
        auto* inspect=gtk_event_controller_legacy_new();
        gtk_event_controller_set_propagation_phase(inspect,GTK_PHASE_CAPTURE);
        g_signal_connect(inspect,"event",G_CALLBACK(+[](GtkEventControllerLegacy*,GdkEvent* event,ColorSlider* s)->gboolean {
            if (!s->clipping) return FALSE;
            switch (gdk_event_get_event_type(event)) {
                case GDK_BUTTON_PRESS:
                    if (gdk_button_event_get_button(event)==GDK_BUTTON_PRIMARY)
                        s->check_clipping(gdk_event_get_modifier_state(event)&GDK_CONTROL_MASK);
                    break;
                case GDK_BUTTON_RELEASE:
                    if (gdk_button_event_get_button(event)==GDK_BUTTON_PRIMARY) s->check_clipping(false);
                    break;
                case GDK_TOUCH_BEGIN: s->check_clipping(++s->touches>=2); break;
                case GDK_TOUCH_CANCEL: case GDK_TOUCH_END:
                    if (s->touches) --s->touches;
                    s->check_clipping(s->touches>=2);
                    break;
                case GDK_GRAB_BROKEN: s->touches=0; s->check_clipping(false); break;
                default: break;
            }
            return FALSE;
        }),this);
        gtk_widget_add_controller(scale,inspect);
        g_signal_connect(scale,"unmap",G_CALLBACK(+[](GtkWidget*,ColorSlider* s){
            s->touches=0;
            s->check_clipping(false);
        }),this);
        auto* reset=gtk_gesture_click_new();
        gtk_event_controller_set_propagation_phase(GTK_EVENT_CONTROLLER(reset),GTK_PHASE_CAPTURE);
        g_signal_connect(reset,"pressed",G_CALLBACK(+[](GtkGestureClick* click,int count,double x,double,ColorSlider* s) {
            auto* range=GTK_RANGE(s->scale);
            // GtkRange 4.6 reports a trough edge as the start of its slider.
            // The horizontal scale uses the full trough, including endpoints.
            auto* a=gtk_range_get_adjustment(range);
            auto lo=gtk_adjustment_get_lower(a);
            auto hi=gtk_adjustment_get_upper(a);
            auto thumb=gtk_widget_get_width(s->scale)*(gtk_range_get_value(range)-lo)/(hi-lo);
            if (std::abs(x-thumb)>9.) {
                gtk_gesture_set_state(GTK_GESTURE(click),GTK_EVENT_SEQUENCE_CLAIMED);
                gtk_widget_grab_focus(s->scale);
                gtk_range_set_value(range,gtk_range_get_value(range)+(x<thumb?-s->step:s->step));
            } else if (count==2) {
                gtk_gesture_set_state(GTK_GESTURE(click),GTK_EVENT_SEQUENCE_CLAIMED);
                s->change(float(s->initial));
            }
        }),this);
        gtk_widget_add_controller(scale,GTK_EVENT_CONTROLLER(reset));
        g_signal_connect(scale,"value-changed",G_CALLBACK(+[](GtkRange* r,ColorSlider* s) {
            auto value=float(gtk_range_get_value(r));
            if (!s->updating && value!=float(s->current)) s->change(value);
        }),this);
        auto* key=gtk_event_controller_key_new();
        gtk_event_controller_set_propagation_phase(key,GTK_PHASE_CAPTURE);
        g_signal_connect(key,"key-pressed",G_CALLBACK(+[](GtkEventControllerKey*,guint k,guint,
                                                           GdkModifierType,ColorSlider* s)->gboolean {
            if (k==GDK_KEY_Escape) s->show_value();
            else if (k==GDK_KEY_Return || k==GDK_KEY_KP_Enter) {
                if (!s->commit()) return TRUE;
            } else return FALSE;
            gtk_widget_grab_focus(s->scale);
            return TRUE;
        }),this);
        gtk_widget_add_controller(number,key);
        auto* focus=gtk_event_controller_focus_new();
        g_signal_connect(focus,"leave",G_CALLBACK(+[](GtkEventControllerFocus*,ColorSlider* s) {
            if (!s->commit()) s->show_value();
        }),this);
        gtk_widget_add_controller(number,focus);
    }
};

// Keep arrows local to a group of peer toggles, including the two end buttons.
inline void color_selector_keys(GtkWidget* toggle) {
    gtk_widget_add_css_class(toggle,"color-control");
    auto* keys=gtk_event_controller_key_new();
    g_signal_connect(keys,"key-pressed",G_CALLBACK(+[](GtkEventControllerKey*,guint k,guint,
                                                       GdkModifierType,GtkWidget* current)->gboolean {
        if (k!=GDK_KEY_Left && k!=GDK_KEY_Right) return FALSE;
        auto* next=k==GDK_KEY_Left ? gtk_widget_get_prev_sibling(current) : gtk_widget_get_next_sibling(current);
        while (next && !gtk_widget_get_visible(next))
            next=k==GDK_KEY_Left ? gtk_widget_get_prev_sibling(next) : gtk_widget_get_next_sibling(next);
        if (next && GTK_IS_TOGGLE_BUTTON(next)) {
            gtk_widget_grab_focus(next);
            gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(next),TRUE);
        }
        return TRUE;
    }),toggle);
    gtk_widget_add_controller(toggle,keys);
}
