#pragma once

#include "fm_list.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Most search results kept */
#define FM_SEARCH_MAX (200)

typedef enum {
    FmOpCopy, /**< Copy sources into dest (never overwrites: name clashes get "name (1)") */
    FmOpMove, /**< Move sources into dest (same rule) */
    FmOpDelete, /**< Delete sources (folders recursively) */
    FmOpSearch, /**< Find names containing query under root */
    FmOpSize, /**< Total size / item count of the sources */
    FmOpAnalyze, /**< Size of every item in the SD card root */
} FmOpType;

typedef void (*FmOpDoneCallback)(void* context);

/** A file operation that runs on its own thread. Counters can be read while it runs. */
typedef struct {
    FmOpType type;

    // Input (set before fm_op_start)
    FuriString** sources;
    FuriString** dests; /**< Copy/Move: where each source ended up ("" if it failed) */
    size_t source_count;
    FuriString* dest_dir; /**< Copy/Move target folder, Search root */
    FuriString* query;
    bool show_hidden;

    // Progress (written by the worker)
    volatile bool counting; /**< Still measuring the work to do */
    volatile uint32_t items_done;
    volatile uint32_t items_total;
    volatile uint64_t bytes_done;
    volatile uint64_t bytes_total;
    volatile bool cancel;
    volatile bool running;

    // Result
    uint32_t ok;
    uint32_t failed;
    uint32_t skipped;
    uint32_t files; /**< Size: number of files */
    uint32_t dirs; /**< Size: number of folders */
    uint64_t size; /**< Size: total bytes */
    bool cancelled;
    FS_Error error; /**< First error */
    const char* abort_reason; /**< Set when the operation was refused before starting */
    FuriString* error_name; /**< Item the first error happened on */
    FmList results; /**< Search results / analyzed root items */

    // Internal
    FuriMutex* mutex;
    FuriString* current; /**< Item being processed, guarded by mutex */
    FuriThread* thread;
    Storage* storage;
    uint8_t* buffer;
    FmOpDoneCallback callback;
    void* context;
} FmOp;

FmOp* fm_op_alloc(FmOpType type);

/** Stop (if running), wait for the thread and free everything */
void fm_op_free(FmOp* op);

void fm_op_add_source(FmOp* op, const char* path);

/** Start the worker. callback is called from the worker thread when it is done. */
void fm_op_start(FmOp* op, FmOpDoneCallback callback, void* context);

/** Ask the worker to stop as soon as it safely can */
void fm_op_cancel(FmOp* op);

/** Copy the name of the item being processed */
void fm_op_get_current(FmOp* op, FuriString* out);

#ifdef __cplusplus
}
#endif
