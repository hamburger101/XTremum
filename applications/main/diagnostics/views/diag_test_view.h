#pragma once

#include <gui/view.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct DiagTestView DiagTestView;

typedef enum {
    DiagTestModeDisplay,
    DiagTestModeButtons,
} DiagTestMode;

typedef enum {
    DiagTestViewEventBacklight, /**< Display test: OK pressed */
    DiagTestViewEventExit, /**< Buttons test: Back held */
    DiagTestViewEventButtonsDone, /**< Buttons test: every button pressed and released */
} DiagTestViewEvent;

typedef void (*DiagTestViewCallback)(DiagTestViewEvent event, void* context);

DiagTestView* diag_test_view_alloc(void);
void diag_test_view_free(DiagTestView* view);
View* diag_test_view_get_view(DiagTestView* view);

/** Start a test from the beginning */
void diag_test_view_set_mode(DiagTestView* view, DiagTestMode mode);
void diag_test_view_set_callback(DiagTestView* view, DiagTestViewCallback callback, void* context);

/** Redraw (pattern names fade out) */
void diag_test_view_tick(DiagTestView* view);

/** Buttons test: bit per InputKey seen pressed and released */
uint8_t diag_test_view_get_seen(DiagTestView* view);

#ifdef __cplusplus
}
#endif
