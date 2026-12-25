// MediaMerge GUI - Author: Paymaan Jafari
#include "core_v2.hpp"
#include <gtk/gtk.h>
#include <thread>
static GtkWidget *win, *list, *destBtn, *allChk, *preview, *merge, *stop, *bar, *body, *status, *elapsed;
static gint64 began;
static guint timer;
static GtkTextBuffer* text;
static std::atomic<bool> cancel{false};
static std::thread worker;

static void post(std::function<void()> f) {
    g_idle_add([](gpointer p) -> gboolean { auto* fn = static_cast<std::function<void()>*>(p); (*fn)(); delete fn; return FALSE; }, new std::function<void()>(std::move(f)));
}
static void busy(bool b) {
    for (GtkWidget* w : {preview, merge, body}) gtk_widget_set_sensitive(w, !b);
    gtk_widget_set_sensitive(stop, b);
}
static gboolean clockTick(gpointer) {
    long s = (g_get_monotonic_time() - began) / G_USEC_PER_SEC;
    char* t = g_strdup_printf("Elapsed %02ld:%02ld:%02ld", s/3600, s/60%60, s%60);
    gtk_label_set_text(GTK_LABEL(elapsed), t); g_free(t);
    return TRUE;
}
static void start(GtkWidget*, gpointer dry) {
    Options o;
    GList* rows = gtk_container_get_children(GTK_CONTAINER(list));
    for (GList* r = rows; r; r = r->next)
        o.sources.push_back(gtk_label_get_text(GTK_LABEL(gtk_bin_get_child(GTK_BIN(r->data)))));
    g_list_free(rows);
    char* d = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(destBtn));
    if (d) o.dest = d;
    g_free(d);
    o.all = gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(allChk));
    o.dry = dry != nullptr;
    if (worker.joinable()) worker.join();
    cancel = false; busy(true);
    gtk_text_buffer_set_text(text, "", -1);
    began = g_get_monotonic_time(); clockTick(NULL); timer = g_timeout_add_seconds(1, clockTick, NULL);
    gtk_label_set_text(GTK_LABEL(status), "Starting");
    worker = std::thread([o] {
        run(o, [](const std::string& m) { post([m] {
                GtkTextIter e; gtk_text_buffer_get_end_iter(text, &e);
                char* u = g_utf8_make_valid(m.c_str(), -1);
                gtk_text_buffer_insert(text, &e, u, -1); gtk_text_buffer_insert(text, &e, "\n", 1);
                g_free(u); }); },
            [](double p, const std::string& m) { post([p, m] {
                if (p < 0) gtk_progress_bar_pulse(GTK_PROGRESS_BAR(bar));
                else gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(bar), p);
                char* u = g_utf8_make_valid(m.c_str(), -1);
                gtk_label_set_text(GTK_LABEL(status), u); g_free(u); }); }, cancel);
        post([] { busy(false); g_source_remove(timer); clockTick(NULL); });
    });
}
static void addSource(GtkWidget*, gpointer) {
    GtkWidget* d = gtk_file_chooser_dialog_new("Add source folders", GTK_WINDOW(win), GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER,
        "Cancel", GTK_RESPONSE_CANCEL, "Add", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_select_multiple(GTK_FILE_CHOOSER(d), TRUE);
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        GSList* f = gtk_file_chooser_get_filenames(GTK_FILE_CHOOSER(d));
        for (GSList* i = f; i; i = i->next) {
            GtkWidget* l = gtk_label_new((const char*)i->data);
            gtk_label_set_xalign(GTK_LABEL(l), 0);
            gtk_container_add(GTK_CONTAINER(list), l);
        }
        g_slist_free_full(f, g_free);
        gtk_widget_show_all(list);
    }
    gtk_widget_destroy(d);
}
static GtkWidget* button(const char* label, GCallback cb, gpointer data, GtkWidget* box) {
    GtkWidget* b = gtk_button_new_with_label(label);
    g_signal_connect(b, "clicked", cb, data);
    gtk_box_pack_start(GTK_BOX(box), b, FALSE, FALSE, 0);
    return b;
}
static GtkWidget* row(GtkWidget* parent) {
    GtkWidget* b = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 8);
    gtk_box_pack_start(GTK_BOX(parent), b, FALSE, FALSE, 0);
    return b;
}
static void add(GtkWidget* box, GtkWidget* w, bool grow = false) { gtk_box_pack_start(GTK_BOX(box), w, grow, grow, 0); }
static GtkWidget* heading(const char* s) {
    GtkWidget* l = gtk_label_new(s); gtk_label_set_xalign(GTK_LABEL(l), 0);
    gtk_style_context_add_class(gtk_widget_get_style_context(l), "h");
    return l;
}
int main(int argc, char** argv) {
    gtk_init(&argc, &argv);
    GtkCssProvider* css = gtk_css_provider_new();
    gtk_css_provider_load_from_data(css, ".h{font-weight:bold;font-size:115%} list{border:1px solid alpha(currentColor,.2);border-radius:8px} list row{padding:8px} button{padding:6px 16px;border-radius:6px} textview{font-family:monospace} progressbar trough,progressbar progress{min-height:10px;border-radius:5px}", -1, NULL);
    gtk_style_context_add_provider_for_screen(gdk_screen_get_default(), GTK_STYLE_PROVIDER(css), GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
    win = gtk_window_new(GTK_WINDOW_TOPLEVEL);
    gtk_window_set_default_size(GTK_WINDOW(win), 820, 640);
    GtkWidget* head = gtk_header_bar_new();
    gtk_header_bar_set_title(GTK_HEADER_BAR(head), "MediaMerge");
    gtk_header_bar_set_subtitle(GTK_HEADER_BAR(head), MM_VERSION " by Paymaan Jafari");
    gtk_header_bar_set_show_close_button(GTK_HEADER_BAR(head), TRUE);
    gtk_window_set_titlebar(GTK_WINDOW(win), head);
    GtkWidget* main_ = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
    gtk_container_set_border_width(GTK_CONTAINER(main_), 18);
    gtk_container_add(GTK_CONTAINER(win), main_);
    body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    add(main_, body);
    add(body, heading("Source folders (first has priority)"));
    list = gtk_list_box_new();
    GtkWidget* sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_widget_set_size_request(sc, -1, 140);
    gtk_container_add(GTK_CONTAINER(sc), list); add(body, sc);
    GtkWidget* r = row(body);
    button("Add folders", G_CALLBACK(addSource), NULL, r);
    button("Remove selected", G_CALLBACK(+[](GtkWidget*, gpointer) {
        GtkListBoxRow* s = gtk_list_box_get_selected_row(GTK_LIST_BOX(list));
        if (s) gtk_widget_destroy(GTK_WIDGET(s)); }), NULL, r);
    add(body, heading("Destination (new or empty folder)"));
    destBtn = gtk_file_chooser_button_new("Destination", GTK_FILE_CHOOSER_ACTION_SELECT_FOLDER);
    add(body, destBtn);
    allChk = gtk_check_button_new_with_label("Also copy files that are not images or videos");
    add(body, allChk);
    r = row(main_);
    preview = button("Preview", G_CALLBACK(start), GINT_TO_POINTER(1), r);
    merge = button("Merge", G_CALLBACK(start), NULL, r);
    gtk_style_context_add_class(gtk_widget_get_style_context(merge), "suggested-action");
    stop = button("Cancel", G_CALLBACK(+[](GtkWidget*, gpointer) { cancel = true; }), NULL, r);
    bar = gtk_progress_bar_new(); add(main_, bar);
    status = gtk_label_new("Ready"); gtk_label_set_xalign(GTK_LABEL(status), 0);
    gtk_label_set_ellipsize(GTK_LABEL(status), PANGO_ELLIPSIZE_MIDDLE); add(main_, status);
    elapsed = gtk_label_new(""); gtk_label_set_xalign(GTK_LABEL(elapsed), 0); add(main_, elapsed);
    GtkWidget* tv = gtk_text_view_new();
    gtk_text_view_set_editable(GTK_TEXT_VIEW(tv), FALSE);
    text = gtk_text_view_get_buffer(GTK_TEXT_VIEW(tv));
    sc = gtk_scrolled_window_new(NULL, NULL);
    gtk_container_add(GTK_CONTAINER(sc), tv); add(main_, sc, true);
    g_signal_connect(win, "destroy", G_CALLBACK(gtk_main_quit), NULL);
    gtk_widget_show_all(win); busy(false);
    gtk_main();
    cancel = true;
    if (worker.joinable()) worker.join();
}
