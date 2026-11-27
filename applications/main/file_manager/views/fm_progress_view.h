#pragma once

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct FmProgressView FmProgressView;

/** Called when the user asks to cancel (Back) */
typedef void (*FmProgressCancelCallback)(void* context);

FmProgressView* fm_progress_view_alloc(void);
void fm_progress_view_free(FmProgressView* view);
View* fm_progress_view_get_view(FmProgressView* view);

void fm_progress_view_set_cancel_callback(
    FmProgressView* view,
    FmProgressCancelCallback callback,
    void* context);

/** Update what is shown
 * @param title e.g. "Copying"
 * @param current item being processed
 * @param progress 0..1, or negative while the amount of work is unknown
 * @param detail e.g. "12/40 files, 3.1M/9.2M"
 * @param cancelling show that cancel was requested
 */
void fm_progress_view_update(
    FmProgressView* view,
    const char* title,
    const char* current,
    float progress,
    const char* detail,
    bool cancelling);

#ifdef __cplusplus
}
#endif
