#include "../diag_app_i.h"

static void diag_scene_page_ok_callback(void* context) {
    DiagApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventInfoOk);
}

static void diag_scene_page_update(DiagApp* app) {
    if(app->page == DiagPageMemory) {
        diag_page_memory_sample(app);
        diag_info_view_set_graph(app->info, app->mem_samples, app->mem_count);
    }
    diag_page_build(app, app->page, app->page_text);
    diag_info_view_set_text(app->info, furi_string_get_cstr(app->page_text));
}

void diag_scene_page_on_enter(void* context) {
    DiagApp* app = context;
    diag_info_view_reset(app->info);
    if(app->page == DiagPageMemory) app->mem_count = 0; // The graph covers this visit
    const char* hint = diag_page_ok_hint(app->page);
    diag_info_view_set_title(app->info, diag_page_title(app->page), hint);
    if(hint) diag_info_view_set_ok_callback(app->info, diag_scene_page_ok_callback, app);
    diag_scene_page_update(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewInfo);

    uint32_t refresh = diag_page_refresh(app->page);
    if(refresh) diag_app_timer_start(app, refresh);
}

bool diag_scene_page_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == DiagEventTick) {
        diag_scene_page_update(app);
        return true;
    }
    if(event.event == DiagEventInfoOk) {
        // Show the spinner first, the test runs on the next event
        view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewLoading);
        view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventRun);
        return true;
    }
    if(event.event == DiagEventRun) {
        if(app->page == DiagPageStorage) {
            diag_storage_test(app, app->storage_test);
        } else if(app->page == DiagPageSystem) {
            diag_firmware_fingerprint(app);
        }
        diag_scene_page_update(app);
        view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewInfo);
        return true;
    }
    return false;
}

void diag_scene_page_on_exit(void* context) {
    DiagApp* app = context;
    diag_app_timer_stop(app);
    diag_info_view_reset(app->info);
}
