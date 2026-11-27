#pragma once

#include <gui/view.h>
#include "../helpers/fm_list.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FmStorageView FmStorageView;

/** Called when OK is pressed (start / redo the folder analysis) */
typedef void (*FmStorageAnalyzeCallback)(void* context);

FmStorageView* fm_storage_view_alloc(void);
void fm_storage_view_free(FmStorageView* view);
View* fm_storage_view_get_view(FmStorageView* view);

void fm_storage_view_set_analyze_callback(
    FmStorageView* view,
    FmStorageAnalyzeCallback callback,
    void* context);

/** Card totals. valid = false shows "SD card not available". */
void fm_storage_view_set_totals(FmStorageView* view, bool valid, uint64_t total, uint64_t free);

/** Per-folder sizes from an analysis (copied; sorted biggest first). NULL clears them. */
void fm_storage_view_set_items(FmStorageView* view, const FmList* items);

#ifdef __cplusplus
}
#endif
