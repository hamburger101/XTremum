#include "fm_progress_view.h"

#include <gui/elements.h>

struct FmProgressView {
    View* view;
    FmProgressCancelCallback callback;
    void* context;
};

typedef struct {
    FuriString* title;
    FuriString* current;
    FuriString* detail;
    float progress;
    bool cancelling;
    uint8_t frame; /**< Animation for unknown progress */
} FmProgressModel;

static void fm_progress_draw(Canvas* canvas, void* _model) {
    FmProgressModel* model = _model;
    canvas_clear(canvas);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str_aligned(
        canvas, 64, 1, AlignCenter, AlignTop, furi_string_get_cstr(model->title));

    canvas_set_font(canvas, FontSecondary);
    FuriString* line = furi_string_alloc_set(model->current);
    elements_string_fit_width(canvas, line, 124);
    canvas_draw_str_aligned(canvas, 64, 15, AlignCenter, AlignTop, furi_string_get_cstr(line));
    furi_string_free(line);

    if(model->progress >= 0) {
        char percent[6];
        snprintf(percent, sizeof(percent), "%d%%", (int)(model->progress * 100));
        elements_progress_bar_with_text(canvas, 4, 26, 120, model->progress, percent);
    } else {
        // Measuring: a block moving back and forth
        canvas_draw_rframe(canvas, 4, 26, 120, 11, 2);
        uint8_t pos = model->frame % 32;
        if(pos >= 16) pos = 31 - pos;
        canvas_draw_box(canvas, 6 + pos * 6, 28, 20, 7);
    }

    canvas_draw_str_aligned(
        canvas, 64, 41, AlignCenter, AlignTop, furi_string_get_cstr(model->detail));
    canvas_draw_str_aligned(
        canvas,
        64,
        54,
        AlignCenter,
        AlignTop,
        model->cancelling ? "Stopping safely..." : "Back: cancel");
}

static bool fm_progress_input(InputEvent* event, void* context) {
    FmProgressView* view = context;
    if(event->key == InputKeyBack && event->type == InputTypeShort) {
        if(view->callback) view->callback(view->context);
    }
    return true; // Nothing else may leave this screen while working
}

FmProgressView* fm_progress_view_alloc(void) {
    FmProgressView* view = malloc(sizeof(FmProgressView));
    memset(view, 0, sizeof(FmProgressView));
    view->view = view_alloc();
    view_allocate_model(view->view, ViewModelTypeLocking, sizeof(FmProgressModel));
    view_set_context(view->view, view);
    view_set_draw_callback(view->view, fm_progress_draw);
    view_set_input_callback(view->view, fm_progress_input);
    with_view_model(
        view->view,
        FmProgressModel * model,
        {
            model->title = furi_string_alloc();
            model->current = furi_string_alloc();
            model->detail = furi_string_alloc();
            model->progress = -1;
        },
        false);
    return view;
}

void fm_progress_view_free(FmProgressView* view) {
    with_view_model(
        view->view,
        FmProgressModel * model,
        {
            furi_string_free(model->title);
            furi_string_free(model->current);
            furi_string_free(model->detail);
        },
        false);
    view_free(view->view);
    free(view);
}

View* fm_progress_view_get_view(FmProgressView* view) {
    return view->view;
}

void fm_progress_view_set_cancel_callback(
    FmProgressView* view,
    FmProgressCancelCallback callback,
    void* context) {
    view->callback = callback;
    view->context = context;
}

void fm_progress_view_update(
    FmProgressView* view,
    const char* title,
    const char* current,
    float progress,
    const char* detail,
    bool cancelling) {
    with_view_model(
        view->view,
        FmProgressModel * model,
        {
            furi_string_set(model->title, title);
            furi_string_set(model->current, current);
            furi_string_set(model->detail, detail);
            model->progress = progress > 1.0f ? 1.0f : progress;
            model->cancelling = cancelling;
            model->frame++;
        },
        true);
}
