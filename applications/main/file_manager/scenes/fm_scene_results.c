#include "../fm_app_i.h"

static void fm_scene_results_show(FmApp* app) {
    FuriString* title = furi_string_alloc();
    furi_string_printf(
        title,
        "\"%s\": %u%s",
        furi_string_get_cstr(app->query),
        app->results.count,
        app->results_truncated ? "+" : (app->results_stopped ? " (stopped)" : ""));
    fm_browser_view_set_title(app->browser, furi_string_get_cstr(title));
    furi_string_free(title);
    fm_browser_view_set_empty_text(app->browser, "Nothing left here");
    fm_browser_view_set_list(app->browser, &app->results, false);
}

void fm_scene_results_on_enter(void* context) {
    FmApp* app = context;
    app->in_results = true;
    fm_scene_results_show(app);
    if(scene_manager_get_scene_state(app->scene_manager, FmSceneResults) == 0) {
        fm_browser_view_set_selected(app->browser, -1);
        scene_manager_set_scene_state(app->scene_manager, FmSceneResults, 1);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewBrowser);
}

bool fm_scene_results_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == FmEventBrowserBase + FmBrowserEventOpen) {
            // Reveal the item in its folder, like "Show in folder"
            int32_t index = fm_browser_view_get_selected(app->browser);
            if(index >= 0 && (size_t)index < app->results.count) {
                FuriString* path = furi_string_alloc();
                fm_app_entry_path(app, index, path);
                fm_app_navigate(
                    app,
                    furi_string_get_cstr(path),
                    fm_entry_is_dir(&app->results.entries[index]));
                furi_string_free(path);
                scene_manager_search_and_switch_to_previous_scene(
                    app->scene_manager, FmSceneBrowser);
            }
            consumed = true;
        } else if(event.event < FmEventOpDone) {
            consumed = fm_scene_browser_handle_common(app, event.event - FmEventBrowserBase);
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        app->in_results = false;
        fm_app_unmark_all(app);
    }
    return consumed;
}

void fm_scene_results_on_exit(void* context) {
    FmApp* app = context;
    UNUSED(app);
}
