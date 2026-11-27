#pragma once

#include <gui/view.h>
#include "../helpers/fm_list.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FmBrowserView FmBrowserView;

typedef enum {
    FmBrowserEventOpen, /**< OK on an item */
    FmBrowserEventParent, /**< Back, or OK on ".." */
    FmBrowserEventActions, /**< Long OK: actions for the item / selection */
    FmBrowserEventMark, /**< Right: select / unselect the item */
    FmBrowserEventMenu, /**< Left: app menu */
    FmBrowserEventExit, /**< Long Back */
} FmBrowserEvent;

typedef void (*FmBrowserCallback)(FmBrowserEvent event, void* context);

FmBrowserView* fm_browser_view_alloc(void);
void fm_browser_view_free(FmBrowserView* view);
View* fm_browser_view_get_view(FmBrowserView* view);

void fm_browser_view_set_callback(FmBrowserView* view, FmBrowserCallback callback, void* context);

/** Show a list. The list stays owned by the caller; change it only between
 * fm_browser_view_lock() and fm_browser_view_unlock(). */
void fm_browser_view_set_list(FmBrowserView* view, FmList* list, bool has_parent);

/** Lock the shown list for changes, returns it */
FmList* fm_browser_view_lock(FmBrowserView* view);

/** Unlock after changes and redraw */
void fm_browser_view_unlock(FmBrowserView* view);

/** Header text (breadcrumb or search title) */
void fm_browser_view_set_title(FmBrowserView* view, const char* title);

/** Text shown when the list is empty, e.g. "Empty folder" */
void fm_browser_view_set_empty_text(FmBrowserView* view, const char* text);

/** Show "Loading..." instead of the list */
void fm_browser_view_set_loading(FmBrowserView* view, bool loading);

/** Selected entry index, -1 for ".." or an empty list */
int32_t fm_browser_view_get_selected(FmBrowserView* view);

/** Select an entry index (-1 selects the first row) */
void fm_browser_view_set_selected(FmBrowserView* view, int32_t index);

/** Move the cursor one row down (after marking) */
void fm_browser_view_move_down(FmBrowserView* view);

#ifdef __cplusplus
}
#endif
