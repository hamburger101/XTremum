#include "../fm_app_i.h"

#include <toolbox/path.h>

static void fm_scene_input_callback(void* context) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventInputDone);
}

/** Folder the new name will live in */
static void fm_scene_input_target_dir(FmApp* app, FuriString* out) {
    if(app->input_mode == FmInputRename && app->target_count) {
        path_extract_dirname(furi_string_get_cstr(app->targets[0]), out);
    } else {
        furi_string_set(out, app->dir);
    }
}

static bool fm_scene_input_validator(const char* text, FuriString* error, void* context) {
    FmApp* app = context;
    if(app->input_mode == FmInputSearch) return true;
    if(!fm_name_is_valid(text, error)) return false;

    if(app->input_mode == FmInputRename && app->target_count) {
        const char* old_name = fm_path_basename(furi_string_get_cstr(app->targets[0]));
        // Same name, or only a change of letter case: fine
        if(strcasecmp(old_name, text) == 0) return true;
    }
    FuriString* dir = furi_string_alloc();
    FuriString* path = furi_string_alloc();
    fm_scene_input_target_dir(app, dir);
    path_concat(furi_string_get_cstr(dir), text, path);
    bool exists = storage_common_exists(app->storage, furi_string_get_cstr(path));
    furi_string_free(path);
    furi_string_free(dir);
    if(exists) {
        furi_string_set(error, "Name already used");
        return false;
    }
    return true;
}

void fm_scene_input_on_enter(void* context) {
    FmApp* app = context;
    TextInput* text_input = app->text_input;

    switch(app->input_mode) {
    case FmInputRename:
        text_input_set_header_text(text_input, "New name:");
        strlcpy(
            app->text_buf,
            fm_path_basename(furi_string_get_cstr(app->targets[0])),
            sizeof(app->text_buf));
        break;
    case FmInputNewFolder:
        text_input_set_header_text(text_input, "Folder name:");
        strlcpy(app->text_buf, "New folder", sizeof(app->text_buf));
        break;
    case FmInputSearch:
        text_input_set_header_text(text_input, "Find names containing:");
        strlcpy(app->text_buf, furi_string_get_cstr(app->query), sizeof(app->text_buf));
        break;
    }
    text_input_set_minimum_length(text_input, 1);
    text_input_set_validator(text_input, fm_scene_input_validator, app);
    text_input_set_result_callback(
        text_input,
        fm_scene_input_callback,
        app,
        app->text_buf,
        sizeof(app->text_buf),
        // Keep the old name for editing, clear the suggested ones on first key
        app->input_mode != FmInputRename);
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewTextInput);
}

static void fm_scene_input_new_folder(FmApp* app) {
    FuriString* path = furi_string_alloc();
    path_concat(furi_string_get_cstr(app->dir), app->text_buf, path);
    FS_Error error = storage_common_mkdir(app->storage, furi_string_get_cstr(path));
    furi_string_free(path);

    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
    if(error != FSE_OK) {
        fm_app_show_message(app, "Can't Create Folder", storage_error_get_desc(error));
    } else {
        fm_app_load_dir(app, app->text_buf);
    }
}

/** Rename, also for a change of letter case only (FAT names ignore case) */
static FS_Error fm_scene_input_do_rename(FmApp* app, const char* old_path, const char* new_path) {
    if(strcasecmp(old_path, new_path) != 0) {
        return storage_common_rename_safe(app->storage, old_path, new_path);
    }
    FuriString* temp = furi_string_alloc_printf("%s.fmtmp", old_path);
    FS_Error error =
        storage_common_rename_safe(app->storage, old_path, furi_string_get_cstr(temp));
    if(error == FSE_OK) {
        error = storage_common_rename_safe(app->storage, furi_string_get_cstr(temp), new_path);
        if(error != FSE_OK) {
            // Put it back the way it was
            storage_common_rename_safe(app->storage, furi_string_get_cstr(temp), old_path);
        }
    }
    furi_string_free(temp);
    return error;
}

static void fm_scene_input_rename(FmApp* app) {
    const char* old_path = furi_string_get_cstr(app->targets[0]);
    if(strcmp(fm_path_basename(old_path), app->text_buf) == 0) {
        scene_manager_previous_scene(app->scene_manager); // Unchanged
        return;
    }
    FuriString* dir = furi_string_alloc();
    FuriString* new_path = furi_string_alloc();
    path_extract_dirname(old_path, dir);
    path_concat(furi_string_get_cstr(dir), app->text_buf, new_path);

    FS_Error error = fm_scene_input_do_rename(app, old_path, furi_string_get_cstr(new_path));
    if(error == FSE_OK) {
        // Keep favorites and recent files pointing at the item
        if(fm_path_list_rename(&app->favorites, old_path, furi_string_get_cstr(new_path))) {
            fm_path_list_save(&app->favorites, FM_FAVORITES_PATH);
        }
        if(fm_path_list_rename(&app->recent, old_path, furi_string_get_cstr(new_path))) {
            fm_path_list_save(&app->recent, FM_RECENT_PATH);
        }
        fm_app_clip_rename(app, old_path, furi_string_get_cstr(new_path));
        if(app->in_results) {
            // Update the result in place: its name relative to the search folder
            FmList* list = fm_browser_view_lock(app->browser);
            const char* root = furi_string_get_cstr(app->results_root);
            size_t root_len = strlen(root) + 1;
            for(size_t i = 0; i < list->count; i++) {
                FuriString* path = furi_string_alloc();
                path_concat(root, list->entries[i].name, path);
                // The item itself and, for a folder, the results inside it
                if(fm_path_is_inside(furi_string_get_cstr(path), old_path)) {
                    furi_string_replace_at(
                        path, 0, strlen(old_path), furi_string_get_cstr(new_path));
                    free(list->entries[i].name);
                    list->entries[i].name = strdup(furi_string_get_cstr(path) + root_len);
                    list->entries[i].type = fm_file_type_detect(
                        furi_string_get_cstr(path), fm_entry_is_dir(&list->entries[i]));
                }
                furi_string_free(path);
            }
            fm_browser_view_unlock(app->browser);
            app->reload = true; // The folder view is out of date too
        }
    }

    scene_manager_search_and_switch_to_previous_scene(
        app->scene_manager, app->in_results ? FmSceneResults : FmSceneBrowser);
    if(error != FSE_OK) {
        fm_app_show_message(app, "Can't Rename", storage_error_get_desc(error));
    } else if(!app->in_results) {
        fm_app_load_dir(app, app->text_buf);
    }
    furi_string_free(new_path);
    furi_string_free(dir);
}

static void fm_scene_input_search(FmApp* app) {
    furi_string_set(app->query, app->text_buf);
    FmOp* op = fm_op_alloc(FmOpSearch);
    furi_string_set(op->dest_dir, app->dir);
    furi_string_set(op->query, app->text_buf);
    op->show_hidden = app->settings.show_hidden;
    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
    fm_app_start_op(app, op);
}

bool fm_scene_input_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type != SceneManagerEventTypeCustom || event.event != FmEventInputDone) return false;

    switch(app->input_mode) {
    case FmInputNewFolder:
        fm_scene_input_new_folder(app);
        break;
    case FmInputRename:
        fm_scene_input_rename(app);
        break;
    case FmInputSearch:
        fm_scene_input_search(app);
        break;
    }
    return true;
}

void fm_scene_input_on_exit(void* context) {
    FmApp* app = context;
    text_input_reset(app->text_input);
}
