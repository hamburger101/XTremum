#include "fm_app_i.h"

#include <toolbox/path.h>

#define FM_PREVIEW_TEXT_MAX (4 * 1024)
#define FM_PREVIEW_HEX_MAX  (512)
#define FM_HEX_PER_LINE     (4)

FmList* fm_app_active_list(FmApp* app) {
    return app->in_results ? &app->results : &app->list;
}

const char* fm_app_active_base(FmApp* app) {
    return furi_string_get_cstr(app->in_results ? app->results_root : app->dir);
}

void fm_app_entry_path(FmApp* app, size_t index, FuriString* out) {
    FmList* list = fm_app_active_list(app);
    furi_check(index < list->count);
    path_concat(fm_app_active_base(app), list->entries[index].name, out);
}

void fm_app_show_dir(FmApp* app) {
    FuriString* title = furi_string_alloc();
    fm_path_breadcrumb(furi_string_get_cstr(app->dir), title);
    fm_browser_view_set_title(app->browser, furi_string_get_cstr(title));
    furi_string_free(title);
    fm_browser_view_set_list(app->browser, &app->list, !furi_string_equal_str(app->dir, FM_ROOT));
}

void fm_app_load_dir(FmApp* app, const char* select) {
    FuriString* select_name = furi_string_alloc_set(select ? select : "");
    fm_browser_view_set_loading(app->browser, true);

    // Free the old folder first, so two big folders are never in memory at once
    fm_browser_view_lock(app->browser);
    fm_list_clear(&app->list);
    fm_browser_view_unlock(app->browser);

    FmList loaded;
    fm_list_init(&loaded);
    FS_Error error;
    while(true) {
        error = fm_list_load(
            &loaded,
            app->storage,
            furi_string_get_cstr(app->dir),
            app->settings.show_hidden,
            app->settings.sort == FmSortDate);
        if(error == FSE_OK || furi_string_equal_str(app->dir, FM_ROOT)) break;
        // Folder gone (deleted elsewhere, card swapped): show the closest existing parent
        FURI_LOG_W(
            TAG,
            "Can't open %s: %s",
            furi_string_get_cstr(app->dir),
            storage_error_get_desc(error));
        furi_string_set(select_name, fm_path_basename(furi_string_get_cstr(app->dir)));
        FuriString* parent = furi_string_alloc();
        path_extract_dirname(furi_string_get_cstr(app->dir), parent);
        furi_string_set(app->dir, parent);
        furi_string_free(parent);
        if(!fm_path_is_inside(furi_string_get_cstr(app->dir), FM_ROOT)) {
            furi_string_set(app->dir, FM_ROOT);
        }
    }
    fm_list_sort(&loaded, app->settings.sort, app->settings.sort_desc);

    // Swap under the view lock: the GUI thread may be drawing the old list
    fm_browser_view_lock(app->browser);
    fm_list_swap(&app->list, &loaded);
    fm_browser_view_unlock(app->browser);
    fm_list_clear(&loaded);

    if(error != FSE_OK) {
        fm_browser_view_set_empty_text(
            app->browser,
            storage_sd_status(app->storage) == FSE_OK ? "Can't read this folder" :
                                                        "SD card not available");
    } else {
        fm_browser_view_set_empty_text(app->browser, "Empty folder");
    }

    if(!app->in_results) {
        fm_app_show_dir(app);
        int32_t index = -1;
        if(!furi_string_empty(select_name)) {
            index = fm_list_find(&app->list, furi_string_get_cstr(select_name));
        } else if(app->select_index_after_reload >= 0 && app->list.count) {
            // E.g. after deleting: stay where the deleted items were
            index = MIN((size_t)app->select_index_after_reload, app->list.count - 1);
        }
        app->select_index_after_reload = -1;
        fm_browser_view_set_selected(app->browser, index);
    }
    fm_browser_view_set_loading(app->browser, false);
    furi_string_free(select_name);
    strlcpy(
        app->settings.last_dir, furi_string_get_cstr(app->dir), sizeof(app->settings.last_dir));
    app->reload = false;
}

void fm_app_navigate(FmApp* app, const char* path, bool is_dir) {
    app->in_results = false;
    if(is_dir) {
        furi_string_set(app->dir, path);
        furi_string_reset(app->select_after_reload);
    } else {
        path_extract_dirname(path, app->dir);
        furi_string_set(app->select_after_reload, fm_path_basename(path));
    }
    if(!fm_path_is_inside(furi_string_get_cstr(app->dir), FM_ROOT)) {
        furi_string_set(app->dir, FM_ROOT);
    }
    app->reload = true;
}

void fm_app_clear_targets(FmApp* app) {
    for(size_t i = 0; i < app->target_count; i++) {
        furi_string_free(app->targets[i]);
    }
    free(app->targets);
    app->targets = NULL;
    app->target_count = 0;
}

size_t fm_app_collect_targets(FmApp* app) {
    fm_app_clear_targets(app);
    FmList* list = fm_app_active_list(app);
    if(list->marked) {
        app->targets = malloc(sizeof(FuriString*) * list->marked);
        for(size_t i = 0; i < list->count && app->target_count < list->marked; i++) {
            if(!fm_entry_is_marked(&list->entries[i])) continue;
            app->targets[app->target_count] = furi_string_alloc();
            fm_app_entry_path(app, i, app->targets[app->target_count]);
            app->target_count++;
        }
    } else {
        int32_t index = fm_browser_view_get_selected(app->browser);
        if(index >= 0 && (size_t)index < list->count) {
            app->targets = malloc(sizeof(FuriString*));
            app->targets[0] = furi_string_alloc();
            fm_app_entry_path(app, index, app->targets[0]);
            app->target_count = 1;
        }
    }
    return app->target_count;
}

void fm_app_unmark_all(FmApp* app) {
    fm_browser_view_lock(app->browser);
    fm_list_mark_all(&app->list, false);
    fm_list_mark_all(&app->results, false);
    fm_browser_view_unlock(app->browser);
}

static void fm_app_op_done_callback(void* context) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventOpDone);
}

void fm_app_start_op(FmApp* app, FmOp* op) {
    furi_check(!app->op);
    app->op = op;
    scene_manager_next_scene(app->scene_manager, FmSceneProgress);
    fm_op_start(op, fm_app_op_done_callback, app);
}

void fm_app_show_message(FmApp* app, const char* header, const char* text) {
    furi_string_set(app->message_header, header);
    furi_string_set(app->message_text, text);
    scene_manager_next_scene(app->scene_manager, FmSceneMessage);
}

void fm_app_toggle_favorite(FmApp* app, const char* path) {
    if(fm_path_list_find(&app->favorites, path) >= 0) {
        // Only this entry: favorites inside a folder stay
        fm_path_list_remove_exact(&app->favorites, path);
    } else if(app->favorites.count >= app->favorites.max) {
        fm_app_show_message(app, "Favorites Full", "Remove a favorite first\n(Left > Favorites).");
        return;
    } else {
        fm_path_list_add(&app->favorites, path, false);
    }
    fm_path_list_save(&app->favorites, FM_FAVORITES_PATH);
}

void fm_app_clip_rename(FmApp* app, const char* old_path, const char* new_path) {
    size_t old_len = strlen(old_path);
    for(size_t i = 0; i < app->clip_count; i++) {
        if(fm_path_is_inside(furi_string_get_cstr(app->clip[i]), old_path)) {
            furi_string_replace_at(app->clip[i], 0, old_len, new_path);
        }
    }
}

void fm_app_add_recent(FmApp* app, const char* path) {
    fm_path_list_add(&app->recent, path, true);
    fm_path_list_save(&app->recent, FM_RECENT_PATH);
}

bool fm_app_open_in_app(FmApp* app, const char* path) {
    FmFileType type = fm_file_type_detect(path, false);
    FuriString* app_name = furi_string_alloc();
    bool ok = fm_file_type_app(type, path, app_name);
    if(ok) {
        fm_app_add_recent(app, path);
        Loader* loader = furi_record_open(RECORD_LOADER);
        // Nothing else should run in between: open the file, then come back here
        loader_clear_launch_queue(loader);
        // Like Archive: a .fap starts without arguments, other apps get the file to open
        loader_enqueue_launch(
            loader,
            furi_string_get_cstr(app_name),
            type == FmFileTypeApp ? NULL : path,
            LoaderDeferredLaunchFlagGui);
        loader_enqueue_launch(loader, FM_APP_NAME, path, LoaderDeferredLaunchFlagNone);
        furi_record_close(RECORD_LOADER);
        scene_manager_stop(app->scene_manager);
        view_dispatcher_stop(app->view_dispatcher);
    }
    furi_string_free(app_name);
    return ok;
}

void fm_app_file_info(FmApp* app, const char* path) {
    FuriString* value = furi_string_alloc();
    FuriString* folder = furi_string_alloc();
    FileInfo info;
    uint32_t mtime = 0;
    FS_Error error = storage_common_stat(app->storage, path, &info);
    if(error != FSE_OK) {
        furi_string_printf(
            app->text,
            "\e#%s\nCan't read: %s\n",
            fm_path_basename(path),
            storage_error_get_desc(error));
    } else {
        bool is_dir = file_info_is_dir(&info);
        FmFileType type = fm_file_type_detect(path, is_dir);
        furi_string_printf(app->text, "\e#%s\n", fm_path_basename(path));
        furi_string_cat_printf(app->text, "Type: %s\n", fm_file_type_name(type));
        const char* ext = fm_path_extension(fm_path_basename(path));
        if(ext[0] && !is_dir) furi_string_cat_printf(app->text, "Extension: %s\n", ext);
        if(!is_dir) {
            fm_format_size_long(info.size, value);
            furi_string_cat_printf(app->text, "Size: %s\n", furi_string_get_cstr(value));
        }
        storage_common_timestamp(app->storage, path, &mtime);
        fm_format_time(mtime, value);
        furi_string_cat_printf(app->text, "Modified: %s\n", furi_string_get_cstr(value));
        path_extract_dirname(path, folder);
        fm_path_breadcrumb(furi_string_get_cstr(folder), value);
        furi_string_cat_printf(app->text, "In: %s\n", furi_string_get_cstr(value));
        if(fm_file_type_app(type, path, value)) {
            furi_string_cat_printf(
                app->text, "Opens in: %s\n", fm_path_basename(furi_string_get_cstr(value)));
        }
        if(fm_path_list_find(&app->favorites, path) >= 0) {
            furi_string_cat(app->text, "In Favorites\n");
        }
    }
    furi_string_free(folder);
    furi_string_free(value);
}

static void fm_app_preview_hex(FmApp* app, const uint8_t* data, size_t len) {
    for(size_t offset = 0; offset < len; offset += FM_HEX_PER_LINE) {
        furi_string_cat_printf(app->text, "%04X ", offset);
        for(size_t i = 0; i < FM_HEX_PER_LINE; i++) {
            if(offset + i < len) {
                furi_string_cat_printf(app->text, "%02X", data[offset + i]);
            } else {
                furi_string_cat(app->text, "  ");
            }
        }
        furi_string_cat(app->text, " ");
        for(size_t i = 0; i < FM_HEX_PER_LINE && offset + i < len; i++) {
            uint8_t c = data[offset + i];
            furi_string_push_back(app->text, (c >= 0x20 && c < 0x7F) ? (char)c : '.');
        }
        furi_string_push_back(app->text, '\n');
    }
}

bool fm_app_file_preview(FmApp* app, const char* path) {
    furi_string_reset(app->text);
    File* file = storage_file_alloc(app->storage);
    uint8_t* data = malloc(FM_PREVIEW_TEXT_MAX);
    size_t len = 0;
    uint64_t size = 0;
    bool hex = false;

    if(!storage_file_open(file, path, FSAM_READ, FSOM_OPEN_EXISTING)) {
        furi_string_printf(
            app->text,
            "Can't open file:\n%s",
            storage_error_get_desc(storage_file_get_error(file)));
    } else {
        size = storage_file_size(file);
        len = storage_file_read(file, data, FM_PREVIEW_TEXT_MAX);

        // Binary if it has NUL bytes or many control characters
        size_t control = 0;
        for(size_t i = 0; i < len; i++) {
            uint8_t c = data[i];
            if(c == 0) {
                control = len;
                break;
            }
            if(c < 0x20 && c != '\n' && c != '\r' && c != '\t') control++;
        }
        hex = len && control * 20 > len;

        if(size == 0) {
            furi_string_set(app->text, "(empty file)");
        } else if(hex) {
            size_t shown = MIN(len, (size_t)FM_PREVIEW_HEX_MAX);
            fm_app_preview_hex(app, data, shown);
            if(size > shown) furi_string_cat_printf(app->text, "... first %u bytes", shown);
        } else {
            for(size_t i = 0; i < len; i++) {
                uint8_t c = data[i];
                if(c == '\r') continue;
                if(c == '\t') c = ' ';
                // Canvas fonts are ASCII only
                furi_string_push_back(
                    app->text, (c == '\n' || (c >= 0x20 && c < 0x7F)) ? (char)c : '?');
            }
            if(size > len) furi_string_cat_printf(app->text, "\n\n[First %u bytes shown]", len);
        }
    }
    storage_file_close(file);
    storage_file_free(file);
    free(data);
    return hex;
}

/* ---- App ---------------------------------------------------------------------------- */

static bool fm_app_custom_event_callback(void* context, uint32_t event) {
    FmApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool fm_app_back_event_callback(void* context) {
    FmApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static void fm_app_tick_callback(void* context) {
    FmApp* app = context;
    scene_manager_handle_tick_event(app->scene_manager);
}

static void fm_app_browser_callback(FmBrowserEvent event, void* context) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventBrowserBase + event);
}

static void fm_app_progress_cancel_callback(void* context) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventOpCancel);
}

static void fm_app_storage_analyze_callback(void* context) {
    FmApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, FmEventAnalyze);
}

static FmApp* fm_app_alloc(void) {
    FmApp* app = malloc(sizeof(FmApp));
    memset(app, 0, sizeof(FmApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->storage = furi_record_open(RECORD_STORAGE);

    fm_settings_load(&app->settings);
    app->dir = furi_string_alloc_set(app->settings.last_dir);
    app->select_after_reload = furi_string_alloc();
    app->select_index_after_reload = -1;
    app->results_root = furi_string_alloc();
    app->query = furi_string_alloc();
    app->text = furi_string_alloc();
    app->message_header = furi_string_alloc();
    app->message_text = furi_string_alloc();
    fm_list_init(&app->list);
    fm_list_init(&app->results);
    fm_list_init(&app->analysis);
    fm_path_list_init(&app->recent, FM_RECENT_MAX);
    fm_path_list_init(&app->favorites, FM_FAVORITES_MAX);
    fm_path_list_load(&app->recent, FM_RECENT_PATH);
    fm_path_list_load(&app->favorites, FM_FAVORITES_PATH);

    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&fm_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, fm_app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, fm_app_back_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, fm_app_tick_callback, FM_TICK_MS);

    app->browser = fm_browser_view_alloc();
    fm_browser_view_set_callback(app->browser, fm_app_browser_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, FmViewBrowser, fm_browser_view_get_view(app->browser));
    app->submenu = submenu_alloc();
    view_dispatcher_add_view(app->view_dispatcher, FmViewSubmenu, submenu_get_view(app->submenu));
    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FmViewTextInput, text_input_get_view(app->text_input));
    app->dialog_ex = dialog_ex_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FmViewDialogEx, dialog_ex_get_view(app->dialog_ex));
    app->progress = fm_progress_view_alloc();
    fm_progress_view_set_cancel_callback(app->progress, fm_app_progress_cancel_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, FmViewProgress, fm_progress_view_get_view(app->progress));
    app->widget = widget_alloc();
    view_dispatcher_add_view(app->view_dispatcher, FmViewWidget, widget_get_view(app->widget));
    app->text_box = text_box_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FmViewTextBox, text_box_get_view(app->text_box));
    app->storage_view = fm_storage_view_alloc();
    fm_storage_view_set_analyze_callback(app->storage_view, fm_app_storage_analyze_callback, app);
    view_dispatcher_add_view(
        app->view_dispatcher, FmViewStorage, fm_storage_view_get_view(app->storage_view));
    app->var_item_list = variable_item_list_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, FmViewVarItemList, variable_item_list_get_view(app->var_item_list));

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void fm_app_free(FmApp* app) {
    // An operation may still be running if the app was closed from the progress screen
    if(app->op) {
        fm_op_free(app->op);
        app->op = NULL;
    }
    fm_settings_save(&app->settings);

    view_dispatcher_remove_view(app->view_dispatcher, FmViewBrowser);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewDialogEx);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewProgress);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewWidget);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewTextBox);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewStorage);
    view_dispatcher_remove_view(app->view_dispatcher, FmViewVarItemList);
    fm_browser_view_free(app->browser);
    submenu_free(app->submenu);
    text_input_free(app->text_input);
    dialog_ex_free(app->dialog_ex);
    fm_progress_view_free(app->progress);
    widget_free(app->widget);
    text_box_free(app->text_box);
    fm_storage_view_free(app->storage_view);
    variable_item_list_free(app->var_item_list);

    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    fm_app_clear_targets(app);
    for(size_t i = 0; i < app->clip_count; i++) {
        furi_string_free(app->clip[i]);
    }
    free(app->clip);
    fm_list_clear(&app->list);
    fm_list_clear(&app->results);
    fm_list_clear(&app->analysis);
    fm_path_list_free(&app->recent);
    fm_path_list_free(&app->favorites);
    furi_string_free(app->dir);
    furi_string_free(app->select_after_reload);
    furi_string_free(app->results_root);
    furi_string_free(app->query);
    furi_string_free(app->text);
    furi_string_free(app->message_header);
    furi_string_free(app->message_text);

    furi_record_close(RECORD_STORAGE);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t fm_app(void* p) {
    const char* args = p;
    FmApp* app = fm_app_alloc();

    if(storage_sd_status(app->storage) != FSE_OK) {
        app->exit_after_message = true;
        fm_app_show_message(
            app, "No SD Card", "Insert an SD card, then\nopen the File Manager again.");
    } else {
        // Started with a path (e.g. coming back after opening a file): show it
        FileInfo info;
        if(args && args[0] && fm_path_is_inside(args, FM_ROOT) &&
           storage_common_stat(app->storage, args, &info) == FSE_OK) {
            fm_app_navigate(app, args, file_info_is_dir(&info));
        } else {
            app->reload = true;
        }
        scene_manager_next_scene(app->scene_manager, FmSceneBrowser);
    }

    view_dispatcher_run(app->view_dispatcher);
    fm_app_free(app);
    return 0;
}
