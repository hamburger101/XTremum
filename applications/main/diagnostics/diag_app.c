#include "diag_app_i.h"

static bool diag_app_custom_event_callback(void* context, uint32_t event) {
    DiagApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool diag_app_back_event_callback(void* context) {
    DiagApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void diag_app_timer_callback(void* context) {
    DiagApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventTick);
}

void diag_app_timer_start(DiagApp* app, uint32_t period_ms) {
    furi_timer_start(app->timer, furi_ms_to_ticks(period_ms));
}

void diag_app_timer_stop(DiagApp* app) {
    furi_timer_stop(app->timer);
}

void diag_app_show_text(DiagApp* app) {
    scene_manager_next_scene(app->scene_manager, DiagSceneText);
}

static DiagApp* diag_app_alloc(void) {
    DiagApp* app = malloc(sizeof(DiagApp));
    memset(app, 0, sizeof(DiagApp));

    // Start listening first, so the log covers the whole session
    app->log = diag_log_alloc();

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->storage = furi_record_open(RECORD_STORAGE);
    app->power = furi_record_open(RECORD_POWER);

    app->text = furi_string_alloc();
    app->page_text = furi_string_alloc();
    app->storage_test = furi_string_alloc();

    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&diag_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(
        app->view_dispatcher, diag_app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, diag_app_back_event_callback);
    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DiagViewSubmenu, submenu_get_view(app->submenu));
    app->info = diag_info_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DiagViewInfo, diag_info_view_get_view(app->info));
    app->text_box = text_box_alloc();
    view_dispatcher_add_view(app->view_dispatcher, DiagViewText, text_box_get_view(app->text_box));
    app->dialog = dialog_ex_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DiagViewDialog, dialog_ex_get_view(app->dialog));
    app->loading = loading_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DiagViewLoading, loading_get_view(app->loading));
    app->test = diag_test_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, DiagViewTest, diag_test_view_get_view(app->test));

    app->timer = furi_timer_alloc(diag_app_timer_callback, FuriTimerTypePeriodic, app);

    diag_history_load(app);
    return app;
}

static void diag_app_free(DiagApp* app) {
    furi_timer_stop(app->timer);
    furi_timer_free(app->timer);

    view_dispatcher_remove_view(app->view_dispatcher, DiagViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, DiagViewInfo);
    view_dispatcher_remove_view(app->view_dispatcher, DiagViewText);
    view_dispatcher_remove_view(app->view_dispatcher, DiagViewDialog);
    view_dispatcher_remove_view(app->view_dispatcher, DiagViewLoading);
    view_dispatcher_remove_view(app->view_dispatcher, DiagViewTest);
    submenu_free(app->submenu);
    diag_info_view_free(app->info);
    text_box_free(app->text_box);
    dialog_ex_free(app->dialog);
    loading_free(app->loading);
    diag_test_view_free(app->test);

    view_dispatcher_free(app->view_dispatcher);
    scene_manager_free(app->scene_manager);

    diag_checks_reset(&app->checks);
    free(app->history);
    furi_string_free(app->text);
    furi_string_free(app->page_text);
    furi_string_free(app->storage_test);

    furi_record_close(RECORD_POWER);
    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);

    diag_log_free(app->log);
    free(app);
}

int32_t diag_app(void* p) {
    UNUSED(p);
    DiagApp* app = diag_app_alloc();
    scene_manager_next_scene(app->scene_manager, DiagSceneStart);
    view_dispatcher_run(app->view_dispatcher);
    diag_app_free(app);
    return 0;
}
