#include "../fm_app_i.h"

#include <toolbox/path.h>

static const char* const fm_op_titles[] = {
    [FmOpCopy] = "Copying",
    [FmOpMove] = "Moving",
    [FmOpDelete] = "Deleting",
    [FmOpSearch] = "Searching",
    [FmOpSize] = "Measuring",
    [FmOpAnalyze] = "Reading SD Card",
};

static void fm_scene_progress_update(FmApp* app) {
    FmOp* op = app->op;
    if(!op) return;
    FuriString* current = furi_string_alloc();
    FuriString* detail = furi_string_alloc();
    fm_op_get_current(op, current);

    float progress = -1;
    uint32_t done = op->items_done;
    uint32_t total = op->items_total;
    if(op->counting) {
        furi_string_printf(detail, "Counting: %lu items", total);
    } else {
        switch(op->type) {
        case FmOpCopy: {
            char done_size[12];
            char total_size[12];
            fm_format_size(op->bytes_done, done_size, sizeof(done_size));
            fm_format_size(op->bytes_total, total_size, sizeof(total_size));
            furi_string_printf(detail, "%lu/%lu  %s/%s", done, total, done_size, total_size);
            if(op->bytes_total) {
                progress = (float)op->bytes_done / (float)op->bytes_total;
            } else if(total) {
                progress = (float)done / (float)total;
            }
            break;
        }
        case FmOpMove:
        case FmOpDelete:
            furi_string_printf(detail, "%lu of %lu items", done, total);
            if(total) progress = (float)done / (float)total;
            break;
        case FmOpSearch:
            furi_string_printf(detail, "Scanned %lu, found %u", done, op->results.count);
            break;
        case FmOpSize:
            furi_string_printf(detail, "Scanned %lu items", done);
            break;
        case FmOpAnalyze:
            furi_string_printf(detail, "%lu of %lu items", done, total);
            if(total) progress = (float)done / (float)total;
            break;
        }
    }
    fm_progress_view_update(
        app->progress,
        fm_op_titles[op->type],
        furi_string_get_cstr(current),
        progress,
        furi_string_get_cstr(detail),
        op->cancel);
    furi_string_free(detail);
    furi_string_free(current);
}

void fm_scene_progress_on_enter(void* context) {
    FmApp* app = context;
    fm_progress_view_update(app->progress, "Starting", "", -1, "", false);
    fm_scene_progress_update(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewProgress);
}

/** Message text when something went wrong
 * @return false if everything went fine */
static bool fm_scene_progress_summary(FmOp* op, FuriString* out) {
    if(op->abort_reason) {
        furi_string_printf(out, "%s.\nNothing was changed.", op->abort_reason);
        return true;
    }
    if(op->cancelled) {
        furi_string_printf(out, "Stopped after %lu of %u.", op->ok, op->source_count);
        if(op->type == FmOpCopy) furi_string_cat(out, "\nPartial copies removed.");
        return true;
    }
    if(op->failed) {
        furi_string_printf(
            out,
            "%lu done, %lu failed.\n%s:\n%s",
            op->ok,
            op->failed,
            op->error == FSE_INVALID_PARAMETER ? "Can't copy into itself" :
                                                 storage_error_get_desc(op->error),
            furi_string_get_cstr(op->error_name));
        return true;
    }
    return false;
}

static void fm_scene_progress_prune_results(FmApp* app) {
    // Locked because the browser view may be showing the results
    fm_browser_view_lock(app->browser);
    FmList* list = &app->results;
    FuriString* path = furi_string_alloc();
    size_t kept = 0;
    for(size_t i = 0; i < list->count; i++) {
        path_concat(furi_string_get_cstr(app->results_root), list->entries[i].name, path);
        if(storage_common_exists(app->storage, furi_string_get_cstr(path))) {
            list->entries[kept++] = list->entries[i];
        } else {
            if(fm_entry_is_marked(&list->entries[i])) list->marked--;
            free(list->entries[i].name);
        }
    }
    list->count = kept;
    furi_string_free(path);
    fm_browser_view_unlock(app->browser);
}

static void fm_scene_progress_transfer_done(FmApp* app, FmOp* op) {
    bool move = op->type == FmOpMove;
    const char* select = NULL;
    bool favorites_changed = false;
    bool recent_changed = false;

    for(size_t i = 0; i < op->source_count; i++) {
        const char* dst = furi_string_get_cstr(op->dests[i]);
        if(!dst[0]) continue;
        if(!select && fm_path_is_inside(dst, furi_string_get_cstr(app->dir))) {
            select = fm_path_basename(dst);
        }
        if(move && !furi_string_equal(op->sources[i], op->dests[i])) {
            const char* src = furi_string_get_cstr(op->sources[i]);
            favorites_changed |= fm_path_list_rename(&app->favorites, src, dst);
            recent_changed |= fm_path_list_rename(&app->recent, src, dst);
        }
    }
    if(favorites_changed) fm_path_list_save(&app->favorites, FM_FAVORITES_PATH);
    if(recent_changed) fm_path_list_save(&app->recent, FM_RECENT_PATH);

    if(move) {
        // Keep only what could not be moved on the clipboard
        size_t kept = 0;
        for(size_t i = 0; i < app->clip_count; i++) {
            bool moved = i < op->source_count && !furi_string_empty(op->dests[i]);
            if(moved) {
                furi_string_free(app->clip[i]);
            } else {
                app->clip[kept++] = app->clip[i];
            }
        }
        app->clip_count = kept;
        if(!kept) app->clip_mode = FmClipNone;
    }

    furi_string_set(app->select_after_reload, select ? select : "");
    app->reload = true;
    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
    if(fm_scene_progress_summary(op, app->text)) {
        fm_app_show_message(app, move ? "Move" : "Copy", furi_string_get_cstr(app->text));
    }
}

static void fm_scene_progress_delete_done(FmApp* app, FmOp* op) {
    bool favorites_changed = false;
    bool recent_changed = false;
    int32_t first_index = -1;
    for(size_t i = 0; i < op->source_count; i++) {
        const char* src = furi_string_get_cstr(op->sources[i]);
        if(storage_common_exists(app->storage, src)) continue;
        favorites_changed |= fm_path_list_remove(&app->favorites, src);
        recent_changed |= fm_path_list_remove(&app->recent, src);
        if(first_index < 0 && !app->in_results) {
            first_index = fm_list_find(&app->list, fm_path_basename(src));
        }
    }
    if(favorites_changed) fm_path_list_save(&app->favorites, FM_FAVORITES_PATH);
    if(recent_changed) fm_path_list_save(&app->recent, FM_RECENT_PATH);

    if(app->in_results) {
        fm_scene_progress_prune_results(app);
        app->reload = true;
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneResults);
    } else {
        app->select_index_after_reload = first_index;
        furi_string_reset(app->select_after_reload);
        app->reload = true;
        scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
    }
    if(fm_scene_progress_summary(op, app->text)) {
        fm_app_show_message(app, "Delete", furi_string_get_cstr(app->text));
    }
}

static void fm_scene_progress_search_done(FmApp* app, FmOp* op) {
    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, FmSceneBrowser);
    if(!op->results.count) {
        if(op->failed && !op->cancelled) {
            fm_app_show_message(app, "Search", storage_error_get_desc(op->error));
        } else {
            furi_string_printf(
                app->text,
                "%s \"%s\"",
                op->cancelled ? "Stopped. Nothing found for" : "Nothing found for",
                furi_string_get_cstr(op->query));
            fm_app_show_message(app, "Search", furi_string_get_cstr(app->text));
        }
        return;
    }
    fm_app_unmark_all(app);
    fm_list_clear(&app->results);
    fm_list_swap(&app->results, &op->results);
    fm_list_sort(&app->results, app->settings.sort, app->settings.sort_desc);
    furi_string_set(app->results_root, op->dest_dir);
    app->results_truncated = app->results.truncated;
    app->results_stopped = op->cancelled;
    scene_manager_set_scene_state(app->scene_manager, FmSceneResults, 0);
    scene_manager_next_scene(app->scene_manager, FmSceneResults);
}

static void fm_scene_progress_size_done(FmApp* app, FmOp* op) {
    scene_manager_previous_scene(app->scene_manager); // Back to the actions
    if(op->cancelled) return;

    FuriString* value = furi_string_alloc();
    bool single = op->source_count == 1;
    const char* path = furi_string_get_cstr(op->sources[0]);
    if(single) {
        furi_string_printf(app->text, "\e#%s\nType: Folder\n", fm_path_basename(path));
        // The folder itself was counted too
        furi_string_cat_printf(
            app->text,
            "Contains: %lu files,\n  %lu folders\n",
            op->files,
            op->dirs ? op->dirs - 1 : 0);
    } else {
        furi_string_printf(app->text, "\e#%u selected\n", op->source_count);
        furi_string_cat_printf(
            app->text, "Contains: %lu files,\n  %lu folders\n", op->files, op->dirs);
    }
    fm_format_size_long(op->size, value);
    furi_string_cat_printf(app->text, "Size: %s\n", furi_string_get_cstr(value));
    if(single) {
        uint32_t mtime = 0;
        storage_common_timestamp(app->storage, path, &mtime);
        fm_format_time(mtime, value);
        furi_string_cat_printf(app->text, "Modified: %s\n", furi_string_get_cstr(value));
        FuriString* folder = furi_string_alloc();
        path_extract_dirname(path, folder);
        fm_path_breadcrumb(furi_string_get_cstr(folder), value);
        furi_string_cat_printf(app->text, "In: %s\n", furi_string_get_cstr(value));
        furi_string_free(folder);
        if(fm_path_list_find(&app->favorites, path) >= 0) {
            furi_string_cat(app->text, "In Favorites\n");
        }
    }
    if(op->failed) {
        furi_string_cat_printf(
            app->text,
            "\n%lu unreadable item(s):\n%s\n",
            op->failed,
            storage_error_get_desc(op->error));
    }
    furi_string_free(value);
    scene_manager_next_scene(app->scene_manager, FmSceneInfo);
}

static void fm_scene_progress_analyze_done(FmApp* app, FmOp* op) {
    if(!op->cancelled) {
        fm_list_clear(&app->analysis);
        fm_list_swap(&app->analysis, &op->results);
        app->analysis_done = true;
        // Biggest first, folders and files together (a short list: insertion sort)
        FmEntry* entries = app->analysis.entries;
        for(size_t i = 1; i < app->analysis.count; i++) {
            FmEntry key = entries[i];
            size_t j = i;
            while(j > 0 && entries[j - 1].size < key.size) {
                entries[j] = entries[j - 1];
                j--;
            }
            entries[j] = key;
        }
    }
    scene_manager_previous_scene(app->scene_manager);
    if(op->failed && !op->cancelled) {
        fm_app_show_message(app, "Storage", storage_error_get_desc(op->error));
    }
}

static void fm_scene_progress_finish(FmApp* app) {
    FmOp* op = app->op;
    if(!op) return;
    app->op = NULL;
    switch(op->type) {
    case FmOpCopy:
    case FmOpMove:
        fm_scene_progress_transfer_done(app, op);
        break;
    case FmOpDelete:
        fm_scene_progress_delete_done(app, op);
        break;
    case FmOpSearch:
        fm_scene_progress_search_done(app, op);
        break;
    case FmOpSize:
        fm_scene_progress_size_done(app, op);
        break;
    case FmOpAnalyze:
        fm_scene_progress_analyze_done(app, op);
        break;
    }
    fm_op_free(op);
}

bool fm_scene_progress_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type == SceneManagerEventTypeTick) {
        fm_scene_progress_update(app);
        return true;
    }
    if(event.type == SceneManagerEventTypeBack) {
        return true; // Only the worker finishing leaves this screen
    }
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == FmEventOpCancel) {
        if(app->op) fm_op_cancel(app->op);
        fm_scene_progress_update(app);
        return true;
    }
    if(event.event == FmEventOpDone) {
        fm_scene_progress_finish(app);
        return true;
    }
    return false;
}

void fm_scene_progress_on_exit(void* context) {
    UNUSED(context);
}
