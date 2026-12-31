#pragma once

#include <gtk/gtk.h>
#include <string>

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
    gtk_widget_set_halign(line,GTK_ALIGN_CENTER);
    if (icon) add(line,gtk_image_new_from_icon_name(icon));
    if (title) label(line,title,nullptr);
    gtk_button_set_child(GTK_BUTTON(b),line);
    gtk_widget_set_tooltip_text(b,tip);
    gtk_accessible_update_property(GTK_ACCESSIBLE(b),GTK_ACCESSIBLE_PROPERTY_LABEL,tip,-1);
    g_signal_connect(b,"clicked",callback,data);
    return b;
}
GtkWidget* segments(GtkWidget* parent) {
    auto* row=box(parent,3);
    gtk_box_set_homogeneous(GTK_BOX(row),TRUE);
    gtk_widget_add_css_class(row,"segments");
    return row;
}

GtkWidget* selector(GtkWidget* row,const char* title,GtkWidget* first,int index,
                    GCallback callback,gpointer data) {
    auto* b=add(row,gtk_toggle_button_new_with_label(title),nullptr,true);
    g_object_set_data(G_OBJECT(b),"choice",GINT_TO_POINTER(index));
    if(first) gtk_toggle_button_set_group(GTK_TOGGLE_BUTTON(b),GTK_TOGGLE_BUTTON(first));
    else gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(b),TRUE);
    g_signal_connect(b,"toggled",callback,data);
    return b;
}

int choice(GtkToggleButton* b) { return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(b),"choice")); }
} // namespace
