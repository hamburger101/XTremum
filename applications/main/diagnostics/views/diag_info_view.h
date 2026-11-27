#pragma once

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Scrolling page of diagnostic values under an XTremum header bar.
 *
 * Text is one entry per line:
 *   "Label\tValue"  label on the left, value on the right
 *   "#Section"      section heading
 *   "%NN"           bar filled NN percent
 *   "~"             graph of the samples given with set_graph, 3 lines high
 *                   (the two lines after it are left empty: use "\x01")
 *   "!Text"         marked line (problem or warning)
 *   anything else   plain text
 */
typedef struct DiagInfoView DiagInfoView;

typedef void (*DiagInfoViewCallback)(void* context);

DiagInfoView* diag_info_view_alloc(void);
void diag_info_view_free(DiagInfoView* view);
View* diag_info_view_get_view(DiagInfoView* view);

/** Title, and a short hint on the right of the header (NULL: none) */
void diag_info_view_set_title(DiagInfoView* view, const char* title, const char* hint);

/** Replace the text, keeping the scroll position where possible */
void diag_info_view_set_text(DiagInfoView* view, const char* text);

/** Back to the top */
void diag_info_view_reset(DiagInfoView* view);

/** Copy graph samples, 0-100 each, oldest first */
void diag_info_view_set_graph(DiagInfoView* view, const uint8_t* samples, size_t count);

void diag_info_view_set_ok_callback(
    DiagInfoView* view,
    DiagInfoViewCallback callback,
    void* context);

#ifdef __cplusplus
}
#endif
