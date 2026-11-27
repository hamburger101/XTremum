#include "../fm_app_i.h"

#define FM_RECENT_CLEAR (FM_RECENT_MAX)
#define FM_RECENT_NONE  (FM_RECENT_MAX + 1)

static void fm_scene_recent_callback(void* context, uint32_t index) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventItemBase + index);
}

void fm_scene_recent_on_enter(void* context) {
    FmApp* app = context;
    Submenu* submenu = app->submenu;
    submenu_set_header(submenu, "Recent Files");
    for(size_t i = 0; i < app->recent.count; i++) {
        submenu_add_item(
            submenu,
            fm_path_basename(furi_string_get_cstr(app->recent.items[i])),
            i,
            fm_scene_recent_callback,
            app);
    }
    if(app->recent.count) {
        submenu_add_item(
            submenu, "- Clear List -", FM_RECENT_CLEAR, fm_scene_recent_callback, app);
    } else {
        submenu_add_item(
            submenu, "No files opened yet", FM_RECENT_NONE, fm_scene_recent_callback, app);
    }
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, FmSceneRecent));
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewSubmenu);
}

bool fm_scene_recent_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event < FmEventItemBase) return false;
    uint32_t index = event.event - FmEventItemBase;

    if(index == FM_RECENT_CLEAR) {
        // Only forgets the list, the files stay
        fm_path_list_free(&app->recent);
        fm_path_list_init(&app->recent, FM_RECENT_MAX);
        fm_path_list_save(&app->recent, FM_RECENT_PATH);
        scene_manager_previous_scene(app->scene_manager);
    } else if(index < app->recent.count) {
        scene_manager_set_scene_state(app->scene_manager, FmSceneRecent, index);
        FuriString* path = furi_string_alloc_set(app->recent.items[index]);
        FileInfo info;
        if(storage_common_stat(app->storage, furi_string_get_cstr(path), &info) == FSE_OK) {
            fm_app_navigate(app, furi_string_get_cstr(path), file_info_is_dir(&info));
            scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
        } else {
            fm_path_list_remove(&app->recent, furi_string_get_cstr(path));
            fm_path_list_save(&app->recent, FM_RECENT_PATH);
            fm_app_show_message(
                app, "Not Found", "This file was moved or\ndeleted. Removed from\nthe list.");
        }
        furi_string_free(path);
    }
    return true;
}

void fm_scene_recent_on_exit(void* context) {
    FmApp* app = context;
    submenu_reset(app->submenu);
}
