#include "fm_ops.h"

#include <toolbox/dir_walk.h>
#include <toolbox/path.h>

#define TAG "FmOps"

#define FM_OP_STACK_SIZE  (4 * 1024)
#define FM_COPY_BUF_SIZE  (4 * 1024)
#define FM_SPACE_MARGIN   (64 * 1024) /**< Keep some room for the file system itself */
#define FM_SOURCES_GROWTH (16)

FmOp* fm_op_alloc(FmOpType type) {
    FmOp* op = malloc(sizeof(FmOp));
    memset(op, 0, sizeof(FmOp));
    op->type = type;
    op->dest_dir = furi_string_alloc();
    op->query = furi_string_alloc();
    op->error_name = furi_string_alloc();
    op->current = furi_string_alloc();
    op->mutex = furi_mutex_alloc(FuriMutexTypeNormal);
    fm_list_init(&op->results);
    return op;
}

void fm_op_free(FmOp* op) {
    if(op->thread) {
        op->cancel = true;
        furi_thread_join(op->thread);
        furi_thread_free(op->thread);
    }
    for(size_t i = 0; i < op->source_count; i++) {
        furi_string_free(op->sources[i]);
        furi_string_free(op->dests[i]);
    }
    free(op->sources);
    free(op->dests);
    furi_string_free(op->dest_dir);
    furi_string_free(op->query);
    furi_string_free(op->error_name);
    furi_string_free(op->current);
    furi_mutex_free(op->mutex);
    fm_list_clear(&op->results);
    free(op);
}

void fm_op_add_source(FmOp* op, const char* path) {
    furi_check(!op->thread);
    if(op->source_count % FM_SOURCES_GROWTH == 0) {
        size_t capacity = op->source_count + FM_SOURCES_GROWTH;
        op->sources = realloc(op->sources, capacity * sizeof(FuriString*)); //-V701
        op->dests = realloc(op->dests, capacity * sizeof(FuriString*)); //-V701
        furi_check(op->sources && op->dests);
    }
    op->sources[op->source_count] = furi_string_alloc_set(path);
    op->dests[op->source_count] = furi_string_alloc();
    op->source_count++;
}

void fm_op_cancel(FmOp* op) {
    op->cancel = true;
}

void fm_op_get_current(FmOp* op, FuriString* out) {
    furi_mutex_acquire(op->mutex, FuriWaitForever);
    furi_string_set(out, op->current);
    furi_mutex_release(op->mutex);
}

static void fm_op_set_current(FmOp* op, const char* path) {
    furi_mutex_acquire(op->mutex, FuriWaitForever);
    furi_string_set(op->current, fm_path_basename(path));
    furi_mutex_release(op->mutex);
}

static void fm_op_fail(FmOp* op, FS_Error error, const char* path) {
    op->failed++;
    if(op->error == FSE_OK) {
        op->error = error == FSE_OK ? FSE_INTERNAL : error;
        furi_string_set(op->error_name, fm_path_basename(path));
    }
    FURI_LOG_E(TAG, "%s: %s", path, storage_error_get_desc(error));
}

/* ---- Walking ---------------------------------------------------------------------- */

typedef bool (*FmWalkCallback)(FmOp* op, const char* path, const FileInfo* info, void* context);

/** Visit everything inside root (parents before their contents).
 * @return false on a read error, when cancelled or when callback returns false */
static bool fm_walk(FmOp* op, const char* root, FmWalkCallback callback, void* context) {
    DirWalk* walk = dir_walk_alloc(op->storage);
    FuriString* path = furi_string_alloc();
    FileInfo info;
    bool ok = dir_walk_open(walk, root);
    if(!ok) {
        fm_op_fail(op, dir_walk_get_error(walk), root);
    }
    while(ok) {
        if(op->cancel) {
            ok = false;
            break;
        }
        DirWalkResult result = dir_walk_read(walk, path, &info);
        if(result == DirWalkLast) break;
        if(result == DirWalkError) {
            fm_op_fail(op, dir_walk_get_error(walk), root);
            ok = false;
            break;
        }
        ok = callback(op, furi_string_get_cstr(path), &info, context);
    }
    dir_walk_close(walk);
    furi_string_free(path);
    dir_walk_free(walk);
    return ok;
}

static bool fm_count_cb(FmOp* op, const char* path, const FileInfo* info, void* context) {
    UNUSED(context);
    UNUSED(path);
    op->items_total++;
    if(file_info_is_dir(info)) {
        op->dirs++;
    } else {
        op->files++;
        op->bytes_total += info->size;
    }
    return true;
}

/** Count items and bytes of the sources into items_total / bytes_total */
static bool fm_count_sources(FmOp* op) {
    op->counting = true;
    for(size_t i = 0; i < op->source_count && !op->cancel; i++) {
        const char* src = furi_string_get_cstr(op->sources[i]);
        FileInfo info;
        fm_op_set_current(op, src);
        if(storage_common_stat(op->storage, src, &info) != FSE_OK) continue; // Reported later
        op->items_total++;
        if(file_info_is_dir(&info)) {
            op->dirs++;
            // A read error here is reported again when the item is processed
            uint32_t failed = op->failed;
            fm_walk(op, src, fm_count_cb, NULL);
            op->failed = failed;
            op->error = FSE_OK;
        } else {
            op->files++;
            op->bytes_total += info.size;
        }
    }
    op->counting = false;
    return !op->cancel;
}

/* ---- Copy / move ------------------------------------------------------------------ */

/** Copy one file to a path that must not exist yet. Partial copies are removed. */
static bool fm_copy_file(FmOp* op, const char* src, const char* dst) {
    fm_op_set_current(op, src);
    File* in = storage_file_alloc(op->storage);
    File* out = storage_file_alloc(op->storage);
    bool ok = false;
    bool created = false;
    FS_Error error = FSE_OK;

    do {
        if(!storage_file_open(in, src, FSAM_READ, FSOM_OPEN_EXISTING)) {
            error = storage_file_get_error(in);
            break;
        }
        // CREATE_NEW: never replaces an existing file
        if(!storage_file_open(out, dst, FSAM_WRITE, FSOM_CREATE_NEW)) {
            error = storage_file_get_error(out);
            break;
        }
        created = true;
        ok = true;
        while(ok) {
            if(op->cancel) {
                ok = false;
                break;
            }
            size_t read = storage_file_read(in, op->buffer, FM_COPY_BUF_SIZE);
            if(storage_file_get_error(in) != FSE_OK) {
                error = storage_file_get_error(in);
                ok = false;
                break;
            }
            if(read == 0) break;
            size_t written = storage_file_write(out, op->buffer, read);
            if(written != read) {
                error = storage_file_get_error(out);
                if(error == FSE_OK) error = FSE_DENIED; // Most likely the card is full
                ok = false;
                break;
            }
            op->bytes_done += read;
        }
    } while(false);

    storage_file_close(in);
    storage_file_close(out);
    storage_file_free(in);
    storage_file_free(out);

    if(!ok) {
        if(created) storage_common_remove(op->storage, dst);
        if(!op->cancel) fm_op_fail(op, error, src);
    } else {
        op->items_done++;
    }
    return ok;
}

typedef struct {
    const char* src_root;
    const char* dst_root;
    FuriString* dst;
} FmCopyTreeCtx;

static bool fm_copy_tree_cb(FmOp* op, const char* path, const FileInfo* info, void* context) {
    FmCopyTreeCtx* ctx = context;
    furi_string_printf(ctx->dst, "%s%s", ctx->dst_root, path + strlen(ctx->src_root));
    const char* dst = furi_string_get_cstr(ctx->dst);
    if(file_info_is_dir(info)) {
        fm_op_set_current(op, path);
        FS_Error error = storage_common_mkdir(op->storage, dst);
        if(error != FSE_OK) {
            fm_op_fail(op, error, path);
            return false;
        }
        op->items_done++;
        return true;
    }
    return fm_copy_file(op, path, dst);
}

/** Copy a folder to a path that must not exist yet. A partial copy is removed. */
static bool fm_copy_tree(FmOp* op, const char* src, const char* dst) {
    fm_op_set_current(op, src);
    FS_Error error = storage_common_mkdir(op->storage, dst);
    if(error != FSE_OK) {
        fm_op_fail(op, error, src);
        return false;
    }
    op->items_done++;
    FmCopyTreeCtx ctx = {.src_root = src, .dst_root = dst, .dst = furi_string_alloc()};
    bool ok = fm_walk(op, src, fm_copy_tree_cb, &ctx);
    furi_string_free(ctx.dst);
    if(!ok) {
        // Our own new folder: remove the half copy so it can't be mistaken for a full one
        storage_simply_remove_recursive(op->storage, dst);
    }
    return ok;
}

static void fm_op_transfer(FmOp* op) {
    const char* dest_dir = furi_string_get_cstr(op->dest_dir);
    bool move = op->type == FmOpMove;

    if(!move) {
        if(!fm_count_sources(op)) {
            op->cancelled = true;
            return;
        }
        uint64_t free_space = 0;
        if(storage_common_fs_info(op->storage, FM_ROOT, NULL, &free_space) == FSE_OK &&
           op->bytes_total + FM_SPACE_MARGIN > free_space) {
            op->abort_reason = "Not enough free space";
            return;
        }
    } else {
        op->items_total = op->source_count;
    }

    FuriString* parent = furi_string_alloc();
    for(size_t i = 0; i < op->source_count; i++) {
        if(op->cancel) break;
        const char* src = furi_string_get_cstr(op->sources[i]);
        FuriString* dst = op->dests[i];
        FileInfo info;
        fm_op_set_current(op, src);

        FS_Error error = storage_common_stat(op->storage, src, &info);
        if(error != FSE_OK) {
            fm_op_fail(op, error, src);
            continue;
        }
        bool is_dir = file_info_is_dir(&info);
        if(is_dir && fm_path_is_inside(dest_dir, src)) {
            // Copying a folder into itself would never end
            fm_op_fail(op, FSE_INVALID_PARAMETER, src);
            continue;
        }
        path_extract_dirname(src, parent);
        if(move && furi_string_equal_str(parent, dest_dir)) {
            op->skipped++; // Already there
            furi_string_set(dst, src);
            if(move) op->items_done++;
            continue;
        }
        if(!fm_unique_path(op->storage, dest_dir, fm_path_basename(src), is_dir, dst)) {
            furi_string_reset(dst);
            fm_op_fail(op, FSE_EXIST, src);
            continue;
        }

        bool ok;
        if(move) {
            error = storage_common_rename_safe(op->storage, src, furi_string_get_cstr(dst));
            ok = error == FSE_OK;
            if(!ok) fm_op_fail(op, error, src);
            op->items_done++;
        } else if(is_dir) {
            ok = fm_copy_tree(op, src, furi_string_get_cstr(dst));
        } else {
            ok = fm_copy_file(op, src, furi_string_get_cstr(dst));
        }
        if(ok) {
            op->ok++;
        } else {
            furi_string_reset(dst);
        }
    }
    furi_string_free(parent);
    if(op->cancel) op->cancelled = true;
}

/* ---- Delete ----------------------------------------------------------------------- */

/** Remove a folder and everything in it without recursion: always deletes the first
 * item of the deepest folder, so reading never runs over a folder being changed. */
static bool fm_remove_tree(FmOp* op, const char* root) {
    FuriString* dir = furi_string_alloc_set(root);
    FuriString* child = furi_string_alloc();
    char* name = malloc(FM_DIR_NAME_MAX);
    File* file = storage_file_alloc(op->storage);
    bool ok = true;

    while(ok) {
        if(op->cancel) {
            ok = false;
            break;
        }
        // Never walk out of the folder being deleted
        if(!fm_path_is_inside(furi_string_get_cstr(dir), root)) {
            fm_op_fail(op, FSE_INTERNAL, furi_string_get_cstr(dir));
            ok = false;
            break;
        }
        FileInfo info;
        if(!storage_dir_open(file, furi_string_get_cstr(dir))) {
            fm_op_fail(op, storage_file_get_error(file), furi_string_get_cstr(dir));
            storage_dir_close(file);
            ok = false;
            break;
        }
        bool has_child = storage_dir_read(file, &info, name, FM_DIR_NAME_MAX);
        storage_dir_close(file);

        if(has_child) {
            path_concat(furi_string_get_cstr(dir), name, child);
            if(file_info_is_dir(&info)) {
                furi_string_set(dir, child); // Go in, empty it first
                continue;
            }
            fm_op_set_current(op, furi_string_get_cstr(child));
            FS_Error error = storage_common_remove(op->storage, furi_string_get_cstr(child));
            if(error != FSE_OK) {
                fm_op_fail(op, error, furi_string_get_cstr(child));
                ok = false;
                break;
            }
            op->items_done++;
        } else {
            // Empty: remove it and go back up
            FS_Error error = storage_common_remove(op->storage, furi_string_get_cstr(dir));
            if(error != FSE_OK) {
                fm_op_fail(op, error, furi_string_get_cstr(dir));
                ok = false;
                break;
            }
            op->items_done++;
            if(furi_string_equal_str(dir, root)) break;
            path_extract_dirname(furi_string_get_cstr(dir), child);
            furi_string_set(dir, child);
        }
    }

    storage_file_free(file);
    free(name);
    furi_string_free(child);
    furi_string_free(dir);
    return ok;
}

static void fm_op_delete(FmOp* op) {
    if(!fm_count_sources(op)) {
        op->cancelled = true;
        return;
    }
    for(size_t i = 0; i < op->source_count && !op->cancel; i++) {
        const char* src = furi_string_get_cstr(op->sources[i]);
        FileInfo info;
        fm_op_set_current(op, src);
        FS_Error error = storage_common_stat(op->storage, src, &info);
        if(error == FSE_NOT_EXIST) {
            op->skipped++; // Already gone
            continue;
        } else if(error != FSE_OK) {
            fm_op_fail(op, error, src);
            continue;
        }
        bool ok;
        if(file_info_is_dir(&info)) {
            ok = fm_remove_tree(op, src);
        } else {
            error = storage_common_remove(op->storage, src);
            ok = error == FSE_OK;
            if(ok) {
                op->items_done++;
            } else {
                fm_op_fail(op, error, src);
            }
        }
        if(ok) op->ok++;
    }
    if(op->cancel) op->cancelled = true;
}

/* ---- Search ----------------------------------------------------------------------- */

static bool fm_search_cb(FmOp* op, const char* path, const FileInfo* info, void* context) {
    const char* root = context;
    const char* relative = path + strlen(root);
    while(*relative == '/')
        relative++;
    op->items_done++;
    if(op->items_done % 16 == 0) fm_op_set_current(op, path);

    if(!op->show_hidden && (relative[0] == '.' || strstr(relative, "/."))) return true;
    if(!strcasestr(fm_path_basename(relative), furi_string_get_cstr(op->query))) return true;

    if(op->results.count >= FM_SEARCH_MAX ||
       !fm_list_add(&op->results, root, relative, file_info_is_dir(info), info->size, 0)) {
        op->results.truncated = true;
        return false; // Enough results: stop scanning
    }
    return true;
}

static void fm_op_search(FmOp* op) {
    const char* root = furi_string_get_cstr(op->dest_dir);
    bool ok = fm_walk(op, root, fm_search_cb, (void*)root);
    if(op->cancel) {
        op->cancelled = true;
    } else if(!ok && op->results.truncated) {
        op->failed = 0; // Stopped on purpose
        op->error = FSE_OK;
    }
}

/* ---- Sizes ------------------------------------------------------------------------ */

static bool fm_size_cb(FmOp* op, const char* path, const FileInfo* info, void* context) {
    uint64_t* size = context;
    op->items_done++;
    if(op->items_done % 16 == 0) fm_op_set_current(op, path);
    if(file_info_is_dir(info)) {
        op->dirs++;
    } else {
        op->files++;
        *size += info->size;
    }
    return true;
}

/** Size of one item (folders: everything inside) */
static bool fm_item_size(FmOp* op, const char* path, uint64_t* size, bool* is_dir) {
    FileInfo info;
    FS_Error error = storage_common_stat(op->storage, path, &info);
    if(error != FSE_OK) {
        fm_op_fail(op, error, path);
        return false;
    }
    *is_dir = file_info_is_dir(&info);
    if(!*is_dir) {
        op->files++;
        *size += info.size;
        return true;
    }
    op->dirs++;
    return fm_walk(op, path, fm_size_cb, size);
}

static void fm_op_size(FmOp* op) {
    op->items_total = op->source_count;
    for(size_t i = 0; i < op->source_count && !op->cancel; i++) {
        bool is_dir;
        if(fm_item_size(op, furi_string_get_cstr(op->sources[i]), &op->size, &is_dir)) op->ok++;
    }
    if(op->cancel) op->cancelled = true;
}

static void fm_op_analyze(FmOp* op) {
    FmList root;
    fm_list_init(&root);
    FS_Error error = fm_list_load(&root, op->storage, FM_ROOT, true, false);
    if(error != FSE_OK) {
        fm_op_fail(op, error, FM_ROOT);
        fm_list_clear(&root);
        return;
    }
    op->items_total = root.count;
    uint64_t loose_files = 0;
    FuriString* path = furi_string_alloc();
    for(size_t i = 0; i < root.count && !op->cancel; i++) {
        FmEntry* entry = &root.entries[i];
        if(!fm_entry_is_dir(entry)) {
            loose_files += entry->size;
            op->files++;
            op->size += entry->size;
            continue;
        }
        path_concat(FM_ROOT, entry->name, path);
        fm_op_set_current(op, furi_string_get_cstr(path));
        uint64_t size = 0;
        bool is_dir;
        uint32_t items = op->items_done;
        fm_item_size(op, furi_string_get_cstr(path), &size, &is_dir);
        op->items_done = items + 1;
        op->size += size;
        // Added as a file so the size is kept, then marked as a folder.
        // Sizes above 4 GB are clamped for the list (a single folder rarely gets there).
        if(fm_list_add(
               &op->results,
               FM_ROOT,
               entry->name,
               false,
               size > UINT32_MAX ? UINT32_MAX : size,
               0)) {
            FmEntry* added = &op->results.entries[op->results.count - 1];
            added->flags |= FmEntryFlagDir;
            added->type = FmFileTypeFolder;
        }
    }
    if(loose_files) {
        fm_list_add(
            &op->results,
            FM_ROOT,
            "(files in root)",
            false,
            loose_files > UINT32_MAX ? UINT32_MAX : (uint32_t)loose_files,
            0);
    }
    furi_string_free(path);
    fm_list_clear(&root);
    if(op->cancel) op->cancelled = true;
}

/* ---- Thread ----------------------------------------------------------------------- */

static int32_t fm_op_thread(void* context) {
    FmOp* op = context;
    op->storage = furi_record_open(RECORD_STORAGE);

    switch(op->type) {
    case FmOpCopy:
    case FmOpMove:
        op->buffer = malloc(FM_COPY_BUF_SIZE);
        fm_op_transfer(op);
        free(op->buffer);
        op->buffer = NULL;
        break;
    case FmOpDelete:
        fm_op_delete(op);
        break;
    case FmOpSearch:
        fm_op_search(op);
        break;
    case FmOpSize:
        fm_op_size(op);
        break;
    case FmOpAnalyze:
        fm_op_analyze(op);
        break;
    }

    furi_record_close(RECORD_STORAGE);
    op->storage = NULL;
    op->running = false;
    FURI_LOG_I(
        TAG,
        "Op %d done: ok %lu, failed %lu, skipped %lu%s",
        op->type,
        op->ok,
        op->failed,
        op->skipped,
        op->cancelled ? ", cancelled" : "");
    if(op->callback) op->callback(op->context);
    return 0;
}

void fm_op_start(FmOp* op, FmOpDoneCallback callback, void* context) {
    furi_check(!op->thread);
    op->callback = callback;
    op->context = context;
    op->running = true;
    op->thread = furi_thread_alloc_ex("FmWorker", FM_OP_STACK_SIZE, fm_op_thread, op);
    furi_thread_start(op->thread);
}
