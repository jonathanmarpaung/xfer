#include "linux_css.h"
#include "xfer_linux.h"

#include <stdlib.h>

static void load_css(void) {
  GtkCssProvider *prov = gtk_css_provider_new();
  GdkDisplay *disp = gdk_display_get_default();
  gtk_css_provider_load_from_string(prov, k_xfer_linux_css);
  if (disp) {
    gtk_style_context_add_provider_for_display(disp, GTK_STYLE_PROVIDER(prov),
                                               GTK_STYLE_PROVIDER_PRIORITY_APPLICATION);
  }
  g_object_unref(prov);
}

static void on_activate(GtkApplication *app, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  GtkWidget *win, *tv, *hb, *sw, *bar, *stack, *toast;
  AdwBreakpoint *bp;
  if (st->window) {
    gtk_window_present(GTK_WINDOW(st->window));
    return;
  }
  cfg_apply_theme(st->cfg.theme);
  load_css();
  win = adw_application_window_new(app);
  gtk_window_set_title(GTK_WINDOW(win), "XFER");
  gtk_window_set_default_size(GTK_WINDOW(win), 760, 680);
  gtk_widget_set_size_request(win, 360, 480);
  tv = adw_toolbar_view_new();
  hb = adw_header_bar_new();
  stack = adw_view_stack_new();
  toast = adw_toast_overlay_new();
  sw = adw_view_switcher_new();
  bar = adw_view_switcher_bar_new();
  adw_view_switcher_set_stack(ADW_VIEW_SWITCHER(sw), ADW_VIEW_STACK(stack));
  adw_view_switcher_set_policy(ADW_VIEW_SWITCHER(sw), ADW_VIEW_SWITCHER_POLICY_WIDE);
  adw_header_bar_set_title_widget(ADW_HEADER_BAR(hb), sw);
  adw_view_switcher_bar_set_stack(ADW_VIEW_SWITCHER_BAR(bar), ADW_VIEW_STACK(stack));
  st->window = ADW_APPLICATION_WINDOW(win);
  st->toast_overlay = ADW_TOAST_OVERLAY(toast);
  st->stack = ADW_VIEW_STACK(stack);
  (void)adw_view_stack_add_titled_with_icon(st->stack, ui_send_build(st), "send", "Send",
                                            "mail-send-symbolic");
  (void)adw_view_stack_add_titled_with_icon(st->stack, ui_receive_build(st), "receive", "Receive",
                                            "folder-download-symbolic");
  (void)adw_view_stack_add_titled_with_icon(st->stack, ui_vault_build(st), "vault", "Vault",
                                            "changes-prevent-symbolic");
  (void)adw_view_stack_add_titled_with_icon(st->stack, ui_settings_build(st), "settings",
                                            "Settings", "emblem-system-symbolic");
  adw_toast_overlay_set_child(st->toast_overlay, stack);
  adw_toolbar_view_add_top_bar(ADW_TOOLBAR_VIEW(tv), hb);
  adw_toolbar_view_set_content(ADW_TOOLBAR_VIEW(tv), toast);
  adw_toolbar_view_add_bottom_bar(ADW_TOOLBAR_VIEW(tv), bar);
  adw_application_window_set_content(st->window, tv);
  {
    GValue v_true = G_VALUE_INIT, v_null = G_VALUE_INIT;
    g_value_init(&v_true, G_TYPE_BOOLEAN);
    g_value_set_boolean(&v_true, TRUE);
    g_value_init(&v_null, G_TYPE_OBJECT);
    g_value_set_object(&v_null, NULL);
    bp = adw_breakpoint_new(adw_breakpoint_condition_parse("max-width: 560sp"));
    adw_breakpoint_add_setter(bp, G_OBJECT(bar), "reveal", &v_true);
    adw_breakpoint_add_setter(bp, G_OBJECT(hb), "title-widget", &v_null);
    adw_application_window_add_breakpoint(st->window, bp);
    g_value_unset(&v_true);
    g_value_unset(&v_null);
  }
  ctrl_discovery_start(st);
  gtk_window_present(GTK_WINDOW(win));
}

static void on_shutdown(GtkApplication *app, gpointer ud) {
  XferLinuxApp *st = (XferLinuxApp *)ud;
  (void)app;
  ctrl_shutdown(st);
  if (st->send_queue) {
    g_ptr_array_unref(st->send_queue);
    st->send_queue = NULL;
  }
}

int main(int argc, char **argv) {
  XferLinuxApp *st = (XferLinuxApp *)g_malloc0(sizeof(*st));
  AdwApplication *app;
  int rc;
  cfg_load(&st->cfg);
  st->send_queue = g_ptr_array_new_with_free_func(g_free);
  app = adw_application_new(XFER_APP_ID, G_APPLICATION_DEFAULT_FLAGS);
  st->app = app;
  g_signal_connect(app, "activate", G_CALLBACK(on_activate), st);
  g_signal_connect(app, "shutdown", G_CALLBACK(on_shutdown), st);
  rc = g_application_run(G_APPLICATION(app), argc, argv);
  g_object_unref(app);
  g_free(st);
  return rc;
}
