#include "../fm_app_i.h"

typedef enum {
    FmActionOpenApp,
    FmActionOpenFolder,
    FmActionPreview,
    FmActionInfo,
    FmActionCopy,
    FmActionCut,
    FmActionRename,
    FmActionDelete,
    FmActionFavorite,
    FmActionUnselectAll,
} FmAction;

static void fm_scene_actions_callback(void* context, uint32_t index) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventItemBase + index);
}

void fm_scene_actions_on_enter(void* context) {
    FmApp* app = context;
    Submenu* submenu = app->submenu;
    furi_check(app->target_count);

    bool single = app->target_count == 1;
    const char* path = furi_string_get_cstr(app->targets[0]);
    bool is_dir = single && storage_dir_exists(app->storage, path);

    if(single) {
        submenu_set_header(submenu, fm_path_basename(path));
        if(is_dir) {
            submenu_add_item(submenu, "Open", FmActionOpenFolder, fm_scene_actions_callback, app);
        } else {
            FmFileType type = fm_file_type_detect(path, false);
            FuriString* app_name = furi_string_alloc();
            if(fm_file_type_app(type, path, app_name)) {
                // .fap paths: show just the app file name
                furi_string_printf(
                    app->text,
                    "%s %s",
                    type == FmFileTypeApp ? "Run" : "Open in",
                    type == FmFileTypeApp ? "App" :
                                            fm_path_basename(furi_string_get_cstr(app_name)));
                submenu_add_item(
                    submenu,
                    furi_string_get_cstr(app->text),
                    FmActionOpenApp,
                    fm_scene_actions_callback,
                    app);
            }
            furi_string_free(app_name);
            submenu_add_item(submenu, "Preview", FmActionPreview, fm_scene_actions_callback, app);
        }
    } else {
        furi_string_printf(app->text, "%u selected", app->target_count);
        submenu_set_header(submenu, furi_string_get_cstr(app->text));
    }

    submenu_add_item(submenu, "Info", FmActionInfo, fm_scene_actions_callback, app);
    submenu_add_item(submenu, "Copy", FmActionCopy, fm_scene_actions_callback, app);
    submenu_add_item(submenu, "Cut (Move)", FmActionCut, fm_scene_actions_callback, app);
    if(single) {
        submenu_add_item(submenu, "Rename", FmActionRename, fm_scene_actions_callback, app);
    }
    submenu_add_item(submenu, "Delete", FmActionDelete, fm_scene_actions_callback, app);
    if(single) {
        bool favorite = fm_path_list_find(&app->favorites, path) >= 0;
        submenu_add_item(
            submenu,
            favorite ? "Remove from Favorites" : "Add to Favorites",
            FmActionFavorite,
            fm_scene_actions_callback,
            app);
    } else {
        submenu_add_item(
            submenu, "Unselect All", FmActionUnselectAll, fm_scene_actions_callback, app);
    }

    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, FmSceneActions));
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewSubmenu);
}

static void fm_scene_actions_to_clipboard(FmApp* app, FmClipMode mode) {
    for(size_t i = 0; i < app->clip_count; i++) {
        furi_string_free(app->clip[i]);
    }
    free(app->clip);
    // Hand the target list over to the clipboard
    app->clip = app->targets;
    app->clip_count = app->target_count;
    app->clip_mode = mode;
    app->targets = NULL;
    app->target_count = 0;
    fm_app_unmark_all(app);

    furi_string_printf(
        app->text,
        "%u item%s ready.\nOpen the target folder,\nthen Left > %s here.",
        app->clip_count,
        app->clip_count == 1 ? "" : "s",
        mode == FmClipCut ? "Move" : "Paste");
    scene_manager_search_and_switch_to_previous_scene(
        app->scene_manager, app->in_results ? FmSceneResults : FmSceneBrowser);
    fm_app_show_message(
        app, mode == FmClipCut ? "Cut" : "Copied", furi_string_get_cstr(app->text));
}

static void fm_scene_actions_info(FmApp* app) {
    const char* path = furi_string_get_cstr(app->targets[0]);
    if(app->target_count == 1 && !storage_dir_exists(app->storage, path)) {
        fm_app_file_info(app, path);
        scene_manager_next_scene(app->scene_manager, FmSceneInfo);
        return;
    }
    // Folders and selections: measure everything inside first
    FmOp* op = fm_op_alloc(FmOpSize);
    for(size_t i = 0; i < app->target_count; i++) {
        fm_op_add_source(op, furi_string_get_cstr(app->targets[i]));
    }
    fm_app_start_op(app, op);
}

bool fm_scene_actions_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event < FmEventItemBase) return false;
    if(!app->target_count) return false;

    uint32_t action = event.event - FmEventItemBase;
    scene_manager_set_scene_state(app->scene_manager, FmSceneActions, action);
    const char* path = furi_string_get_cstr(app->targets[0]);

    switch(action) {
    case FmActionOpenApp:
        if(!fm_app_open_in_app(app, path)) {
            fm_app_show_message(app, "Can't Open", "No app for this file");
        }
        break;
    case FmActionOpenFolder:
        fm_app_navigate(app, path, true);
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
        break;
    case FmActionPreview:
        scene_manager_next_scene(app->scene_manager, FmScenePreview);
        break;
    case FmActionInfo:
        fm_scene_actions_info(app);
        break;
    case FmActionCopy:
        fm_scene_actions_to_clipboard(app, FmClipCopy);
        break;
    case FmActionCut:
        fm_scene_actions_to_clipboard(app, FmClipCut);
        break;
    case FmActionRename:
        if(strlen(fm_path_basename(path)) > FM_NAME_MAX) {
            // The keyboard can't hold the whole name; editing would cut it short
            scene_manager_previous_scene(app->scene_manager);
            fm_app_show_message(
                app, "Name Too Long", "Rename this item from\nqFlipper or a computer.");
            break;
        }
        app->input_mode = FmInputRename;
        scene_manager_next_scene(app->scene_manager, FmSceneInput);
        break;
    case FmActionDelete:
        scene_manager_next_scene(app->scene_manager, FmSceneConfirm);
        break;
    case FmActionFavorite:
        scene_manager_previous_scene(app->scene_manager);
        fm_app_toggle_favorite(app, path);
        break;
    case FmActionUnselectAll:
        fm_app_unmark_all(app);
        scene_manager_previous_scene(app->scene_manager);
        break;
    default:
        return false;
    }
    return true;
}

void fm_scene_actions_on_exit(void* context) {
    FmApp* app = context;
    submenu_reset(app->submenu);
}
