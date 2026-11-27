#include "../fm_app_i.h"

#include <toolbox/path.h>

void fm_scene_browser_on_enter(void* context) {
    FmApp* app = context;
    app->in_results = false;
    if(app->reload) {
        fm_app_load_dir(
            app,
            furi_string_empty(app->select_after_reload) ?
                NULL :
                furi_string_get_cstr(app->select_after_reload));
        furi_string_reset(app->select_after_reload);
    } else {
        fm_app_show_dir(app);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewBrowser);
}

static void fm_scene_browser_open(FmApp* app) {
    int32_t index = fm_browser_view_get_selected(app->browser);
    if(index < 0 || (size_t)index >= app->list.count) return;
    const FmEntry* entry = &app->list.entries[index];
    FuriString* path = furi_string_alloc();
    fm_app_entry_path(app, index, path);
    if(fm_entry_is_dir(entry)) {
        furi_string_set(app->dir, path);
        fm_app_load_dir(app, NULL);
    } else {
        fm_app_clear_targets(app);
        app->targets = malloc(sizeof(FuriString*));
        app->targets[0] = furi_string_alloc_set(path);
        app->target_count = 1;
        scene_manager_next_scene(app->scene_manager, FmScenePreview);
    }
    furi_string_free(path);
}

static void fm_scene_browser_parent(FmApp* app) {
    if(furi_string_equal_str(app->dir, FM_ROOT)) return;
    FuriString* name = furi_string_alloc_set(fm_path_basename(furi_string_get_cstr(app->dir)));
    FuriString* parent = furi_string_alloc();
    path_extract_dirname(furi_string_get_cstr(app->dir), parent);
    furi_string_set(app->dir, parent);
    if(!fm_path_is_inside(furi_string_get_cstr(app->dir), FM_ROOT)) {
        furi_string_set(app->dir, FM_ROOT);
    }
    // Come back to the folder we were in
    fm_app_load_dir(app, furi_string_get_cstr(name));
    furi_string_free(parent);
    furi_string_free(name);
}

/** Shared by the browser and the search results */
bool fm_scene_browser_handle_common(FmApp* app, FmBrowserEvent event) {
    switch(event) {
    case FmBrowserEventActions:
        if(fm_app_collect_targets(app)) {
            scene_manager_set_scene_state(app->scene_manager, FmSceneActions, 0);
            scene_manager_next_scene(app->scene_manager, FmSceneActions);
        }
        return true;
    case FmBrowserEventMark: {
        int32_t index = fm_browser_view_get_selected(app->browser);
        if(index >= 0) {
            FmList* list = fm_browser_view_lock(app->browser);
            if((size_t)index < list->count) {
                fm_list_set_marked(list, index, !fm_entry_is_marked(&list->entries[index]));
            }
            fm_browser_view_unlock(app->browser);
            fm_browser_view_move_down(app->browser);
        }
        return true;
    }
    case FmBrowserEventMenu:
        scene_manager_set_scene_state(app->scene_manager, FmSceneMenu, 0);
        scene_manager_next_scene(app->scene_manager, FmSceneMenu);
        return true;
    case FmBrowserEventExit:
        scene_manager_stop(app->scene_manager);
        view_dispatcher_stop(app->view_dispatcher);
        return true;
    default:
        return false;
    }
}

bool fm_scene_browser_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case FmEventBrowserBase + FmBrowserEventOpen:
            fm_scene_browser_open(app);
            consumed = true;
            break;
        case FmEventBrowserBase + FmBrowserEventParent:
            fm_scene_browser_parent(app);
            consumed = true;
            break;
        default:
            if(event.event < FmEventOpDone) {
                consumed = fm_scene_browser_handle_common(app, event.event - FmEventBrowserBase);
            }
            break;
        }
    }
    return consumed;
}

void fm_scene_browser_on_exit(void* context) {
    UNUSED(context);
}
