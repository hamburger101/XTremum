#include "../fm_app_i.h"

#define FM_FAVORITES_NONE (FM_FAVORITES_MAX)

static void fm_scene_favorites_callback(void* context, uint32_t index) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventItemBase + index);
}

void fm_scene_favorites_on_enter(void* context) {
    FmApp* app = context;
    Submenu* submenu = app->submenu;
    submenu_set_header(submenu, "Favorites");
    for(size_t i = 0; i < app->favorites.count; i++) {
        const char* path = furi_string_get_cstr(app->favorites.items[i]);
        // Folders end with "/", like bookmarks in a file manager
        bool is_dir = storage_dir_exists(app->storage, path);
        furi_string_printf(app->text, "%s%s", fm_path_basename(path), is_dir ? "/" : "");
        submenu_add_item(
            submenu, furi_string_get_cstr(app->text), i, fm_scene_favorites_callback, app);
    }
    if(!app->favorites.count) {
        submenu_add_item(
            submenu,
            "Hold OK on an item, then",
            FM_FAVORITES_NONE,
            fm_scene_favorites_callback,
            app);
        submenu_add_item(
            submenu, "\"Add to Favorites\"", FM_FAVORITES_NONE, fm_scene_favorites_callback, app);
    }
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, FmSceneFavorites));
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewSubmenu);
}

bool fm_scene_favorites_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event < FmEventItemBase) return false;
    uint32_t index = event.event - FmEventItemBase;
    if(index >= app->favorites.count) return true;

    scene_manager_set_scene_state(app->scene_manager, FmSceneFavorites, index);
    FuriString* path = furi_string_alloc_set(app->favorites.items[index]);
    FileInfo info;
    if(storage_common_stat(app->storage, furi_string_get_cstr(path), &info) == FSE_OK) {
        fm_app_navigate(app, furi_string_get_cstr(path), file_info_is_dir(&info));
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
    } else {
        fm_path_list_remove(&app->favorites, furi_string_get_cstr(path));
        fm_path_list_save(&app->favorites, FM_FAVORITES_PATH);
        fm_app_show_message(
            app, "Not Found", "It was moved or deleted,\nso it was removed from\nFavorites.");
    }
    furi_string_free(path);
    return true;
}

void fm_scene_favorites_on_exit(void* context) {
    FmApp* app = context;
    submenu_reset(app->submenu);
}
