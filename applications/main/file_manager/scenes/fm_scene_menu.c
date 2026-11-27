#include "../fm_app_i.h"

typedef enum {
    FmMenuPaste,
    FmMenuNewFolder,
    FmMenuSearch,
    FmMenuSelectAll,
    FmMenuUnselectAll,
    FmMenuBookmarkFolder,
    FmMenuFavorites,
    FmMenuRecent,
    FmMenuStorage,
    FmMenuSettings,
    FmMenuHelp,
} FmMenuItem;

static void fm_scene_menu_callback(void* context, uint32_t index) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventItemBase + index);
}

void fm_scene_menu_on_enter(void* context) {
    FmApp* app = context;
    Submenu* submenu = app->submenu;
    FmList* list = fm_app_active_list(app);

    submenu_set_header(
        submenu,
        app->in_results ? "Search Results" :
                          (furi_string_equal_str(app->dir, FM_ROOT) ?
                               "SD Card" :
                               fm_path_basename(furi_string_get_cstr(app->dir))));

    if(!app->in_results) {
        if(app->clip_count) {
            furi_string_printf(
                app->text,
                "%s %u item%s here",
                app->clip_mode == FmClipCut ? "Move" : "Paste",
                app->clip_count,
                app->clip_count == 1 ? "" : "s");
            submenu_add_item(
                submenu, furi_string_get_cstr(app->text), FmMenuPaste, fm_scene_menu_callback, app);
        }
        submenu_add_item(submenu, "New Folder", FmMenuNewFolder, fm_scene_menu_callback, app);
        submenu_add_item(submenu, "Search Here", FmMenuSearch, fm_scene_menu_callback, app);
    }
    if(list->count && list->marked < list->count) {
        submenu_add_item(submenu, "Select All", FmMenuSelectAll, fm_scene_menu_callback, app);
    }
    if(list->marked) {
        submenu_add_item(submenu, "Unselect All", FmMenuUnselectAll, fm_scene_menu_callback, app);
    }
    if(!app->in_results && !furi_string_equal_str(app->dir, FM_ROOT)) {
        bool favorite = fm_path_list_find(&app->favorites, furi_string_get_cstr(app->dir)) >= 0;
        submenu_add_item(
            submenu,
            favorite ? "Remove Folder from Favs" : "Add Folder to Favorites",
            FmMenuBookmarkFolder,
            fm_scene_menu_callback,
            app);
    }
    submenu_add_item(submenu, "Favorites", FmMenuFavorites, fm_scene_menu_callback, app);
    submenu_add_item(submenu, "Recent Files", FmMenuRecent, fm_scene_menu_callback, app);
    submenu_add_item(submenu, "Storage Usage", FmMenuStorage, fm_scene_menu_callback, app);
    submenu_add_item(submenu, "Sort & View", FmMenuSettings, fm_scene_menu_callback, app);
    submenu_add_item(submenu, "Controls", FmMenuHelp, fm_scene_menu_callback, app);

    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, FmSceneMenu));
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewSubmenu);
}

static void fm_scene_menu_paste(FmApp* app) {
    FmOp* op = fm_op_alloc(app->clip_mode == FmClipCut ? FmOpMove : FmOpCopy);
    for(size_t i = 0; i < app->clip_count; i++) {
        fm_op_add_source(op, furi_string_get_cstr(app->clip[i]));
    }
    furi_string_set(op->dest_dir, app->dir);
    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
    fm_app_start_op(app, op);
}

bool fm_scene_menu_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event < FmEventItemBase) return false;

    uint32_t item = event.event - FmEventItemBase;
    scene_manager_set_scene_state(app->scene_manager, FmSceneMenu, item);
    switch(item) {
    case FmMenuPaste:
        fm_scene_menu_paste(app);
        break;
    case FmMenuNewFolder:
        app->input_mode = FmInputNewFolder;
        scene_manager_next_scene(app->scene_manager, FmSceneInput);
        break;
    case FmMenuSearch:
        app->input_mode = FmInputSearch;
        scene_manager_next_scene(app->scene_manager, FmSceneInput);
        break;
    case FmMenuSelectAll:
    case FmMenuUnselectAll: {
        FmList* list = fm_browser_view_lock(app->browser);
        fm_list_mark_all(list, item == FmMenuSelectAll);
        fm_browser_view_unlock(app->browser);
        scene_manager_previous_scene(app->scene_manager);
        break;
    }
    case FmMenuBookmarkFolder: {
        scene_manager_previous_scene(app->scene_manager);
        fm_app_toggle_favorite(app, furi_string_get_cstr(app->dir));
        break;
    }
    case FmMenuFavorites:
        scene_manager_set_scene_state(app->scene_manager, FmSceneFavorites, 0);
        scene_manager_next_scene(app->scene_manager, FmSceneFavorites);
        break;
    case FmMenuRecent:
        scene_manager_set_scene_state(app->scene_manager, FmSceneRecent, 0);
        scene_manager_next_scene(app->scene_manager, FmSceneRecent);
        break;
    case FmMenuStorage:
        scene_manager_next_scene(app->scene_manager, FmSceneStorage);
        break;
    case FmMenuSettings:
        scene_manager_next_scene(app->scene_manager, FmSceneSettings);
        break;
    case FmMenuHelp:
        scene_manager_next_scene(app->scene_manager, FmSceneHelp);
        break;
    default:
        return false;
    }
    return true;
}

void fm_scene_menu_on_exit(void* context) {
    FmApp* app = context;
    submenu_reset(app->submenu);
}
