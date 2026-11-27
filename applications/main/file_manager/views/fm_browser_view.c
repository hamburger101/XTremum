#include "fm_browser_view.h"

#include <gui/elements.h>
#include <assets_icons.h>

#define FM_HEADER_H (11)
#define FM_ROW_H    (10)
#define FM_ROWS     (5)
#define FM_ICON_X   (4)
#define FM_NAME_X   (16)
#define FM_SIZE_X   (121) // Right edge of the size column

struct FmBrowserView {
    View* view;
    FmBrowserCallback callback;
    void* context;
    void* locked_model;
};

typedef struct {
    FmList* list;
    bool has_parent;
    bool loading;
    size_t cursor; /**< Row, including the ".." row */
    size_t offset;
    FuriString* title;
    FuriString* empty_text;
    FuriString* scratch;
} FmBrowserModel;

static size_t fm_browser_rows(const FmBrowserModel* model) {
    return (model->list ? model->list->count : 0) + (model->has_parent ? 1 : 0);
}

static void fm_browser_fix_cursor(FmBrowserModel* model) {
    size_t rows = fm_browser_rows(model);
    if(rows == 0) {
        model->cursor = 0;
        model->offset = 0;
        return;
    }
    if(model->cursor >= rows) model->cursor = rows - 1;
    if(model->cursor < model->offset) model->offset = model->cursor;
    if(model->cursor >= model->offset + FM_ROWS) model->offset = model->cursor - FM_ROWS + 1;
    if(rows > FM_ROWS && model->offset > rows - FM_ROWS) model->offset = rows - FM_ROWS;
    if(rows <= FM_ROWS) model->offset = 0;
}

/** Keep the end of the text (the current folder) and cut the start: "..> subghz > remotes" */
static void fm_browser_fit_left(Canvas* canvas, FuriString* text, size_t width) {
    if(canvas_string_width(canvas, furi_string_get_cstr(text)) <= width) return;
    size_t dots = canvas_string_width(canvas, "..");
    while(furi_string_size(text) > 1 &&
          canvas_string_width(canvas, furi_string_get_cstr(text)) + dots > width) {
        furi_string_right(text, 1);
    }
    furi_string_replace_at(text, 0, 0, "..");
}

static void fm_browser_draw_header(Canvas* canvas, FmBrowserModel* model) {
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, FM_HEADER_H);
    canvas_set_color(canvas, ColorWhite);
    canvas_set_font(canvas, FontSecondary);

    char badge[16] = {0};
    if(model->list && model->list->marked) {
        snprintf(badge, sizeof(badge), "[%u]", model->list->marked);
    } else if(model->list && model->list->truncated) {
        snprintf(badge, sizeof(badge), "%u+", model->list->count);
    }
    size_t badge_width = badge[0] ? canvas_string_width(canvas, badge) + 4 : 0;
    if(badge[0]) canvas_draw_str_aligned(canvas, 126, 2, AlignRight, AlignTop, badge);

    furi_string_set(model->scratch, model->title);
    fm_browser_fit_left(canvas, model->scratch, 124 - badge_width);
    canvas_draw_str(canvas, 2, 9, furi_string_get_cstr(model->scratch));
    canvas_set_color(canvas, ColorBlack);
}

static void
    fm_browser_draw_row(Canvas* canvas, FmBrowserModel* model, size_t row, int32_t y, size_t width) {
    bool selected = row == model->cursor;
    if(selected) {
        elements_slightly_rounded_box(canvas, 0, y, width, FM_ROW_H);
        canvas_set_color(canvas, ColorWhite);
    }

    if(model->has_parent && row == 0) {
        canvas_draw_icon(canvas, FM_ICON_X, y, &I_back_10px);
        canvas_draw_str(canvas, FM_NAME_X, y + 8, "..");
    } else {
        const FmEntry* entry = &model->list->entries[row - (model->has_parent ? 1 : 0)];
        if(fm_entry_is_marked(entry)) {
            canvas_draw_box(canvas, 1, y + 2, 2, FM_ROW_H - 4);
        }
        canvas_draw_icon(canvas, FM_ICON_X, y, fm_file_type_icon(entry->type));

        size_t name_right = width - 3;
        if(!fm_entry_is_dir(entry)) {
            char size[12];
            fm_format_size(entry->size, size, sizeof(size));
            canvas_draw_str_aligned(canvas, width - 3, y + 1, AlignRight, AlignTop, size);
            name_right = width - 3 - canvas_string_width(canvas, size) - 3;
        }
        furi_string_set(model->scratch, fm_path_basename(entry->name));
        elements_string_fit_width(canvas, model->scratch, name_right - FM_NAME_X);
        canvas_draw_str(canvas, FM_NAME_X, y + 8, furi_string_get_cstr(model->scratch));
    }
    canvas_set_color(canvas, ColorBlack);
}

static void fm_browser_draw(Canvas* canvas, void* _model) {
    FmBrowserModel* model = _model;
    canvas_clear(canvas);
    fm_browser_draw_header(canvas, model);
    canvas_set_font(canvas, FontSecondary);

    if(model->loading) {
        canvas_draw_icon(canvas, 40, 33, &I_loading_10px);
        canvas_draw_str(canvas, 54, 41, "Loading...");
        return;
    }

    size_t rows = fm_browser_rows(model);
    if(rows == 0) {
        elements_multiline_text_aligned(
            canvas, 64, 38, AlignCenter, AlignCenter, furi_string_get_cstr(model->empty_text));
        return;
    }

    bool scrollbar = rows > FM_ROWS;
    size_t width = scrollbar ? 124 : 128;
    for(size_t i = 0; i < FM_ROWS; i++) {
        size_t row = model->offset + i;
        if(row >= rows) break;
        fm_browser_draw_row(canvas, model, row, FM_HEADER_H + 1 + i * FM_ROW_H, width);
    }
    if(scrollbar) {
        elements_scrollbar_pos(
            canvas, 128, FM_HEADER_H + 1, 64 - FM_HEADER_H - 1, model->cursor, rows);
    }

    // Empty folder with only ".."
    if(rows == 1 && model->has_parent) {
        elements_multiline_text_aligned(
            canvas, 64, 44, AlignCenter, AlignCenter, furi_string_get_cstr(model->empty_text));
    }
}

static bool fm_browser_input(InputEvent* event, void* context) {
    FmBrowserView* view = context;
    bool consumed = false;
    bool send = false;
    FmBrowserEvent browser_event = FmBrowserEventOpen;

    if(event->key == InputKeyUp || event->key == InputKeyDown) {
        if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
            with_view_model(
                view->view,
                FmBrowserModel * model,
                {
                    size_t rows = fm_browser_rows(model);
                    if(rows && !model->loading) {
                        bool wrap = event->type == InputTypeShort;
                        if(event->key == InputKeyUp) {
                            if(model->cursor > 0) {
                                model->cursor--;
                            } else if(wrap) {
                                model->cursor = rows - 1;
                            }
                        } else {
                            if(model->cursor + 1 < rows) {
                                model->cursor++;
                            } else if(wrap) {
                                model->cursor = 0;
                            }
                        }
                        fm_browser_fix_cursor(model);
                    }
                },
                true);
        }
        return true;
    }

    bool has_parent = false;
    bool on_parent = false;
    bool loading = false;
    with_view_model(
        view->view,
        FmBrowserModel * model,
        {
            has_parent = model->has_parent;
            on_parent = model->has_parent && model->cursor == 0;
            loading = model->loading;
        },
        false);
    if(loading) return event->key != InputKeyBack;

    if(event->type == InputTypeShort) {
        switch(event->key) {
        case InputKeyOk:
            browser_event = on_parent ? FmBrowserEventParent : FmBrowserEventOpen;
            send = consumed = true;
            break;
        case InputKeyRight:
            browser_event = FmBrowserEventMark;
            send = !on_parent;
            consumed = true;
            break;
        case InputKeyLeft:
            browser_event = FmBrowserEventMenu;
            send = consumed = true;
            break;
        case InputKeyBack:
            if(has_parent) {
                browser_event = FmBrowserEventParent;
                send = consumed = true;
            }
            break;
        default:
            break;
        }
    } else if(event->type == InputTypeLong) {
        if(event->key == InputKeyOk) {
            browser_event = FmBrowserEventActions;
            send = !on_parent;
            consumed = true;
        } else if(event->key == InputKeyBack) {
            browser_event = FmBrowserEventExit;
            send = consumed = true;
        }
    } else if(event->key != InputKeyBack) {
        consumed = true;
    }

    if(send && view->callback) view->callback(browser_event, view->context);
    return consumed;
}

FmBrowserView* fm_browser_view_alloc(void) {
    FmBrowserView* view = malloc(sizeof(FmBrowserView));
    memset(view, 0, sizeof(FmBrowserView));
    view->view = view_alloc();
    view_allocate_model(view->view, ViewModelTypeLocking, sizeof(FmBrowserModel));
    view_set_context(view->view, view);
    view_set_draw_callback(view->view, fm_browser_draw);
    view_set_input_callback(view->view, fm_browser_input);
    with_view_model(
        view->view,
        FmBrowserModel * model,
        {
            model->title = furi_string_alloc_set("SD");
            model->empty_text = furi_string_alloc_set("Empty folder");
            model->scratch = furi_string_alloc();
        },
        false);
    return view;
}

void fm_browser_view_free(FmBrowserView* view) {
    with_view_model(
        view->view,
        FmBrowserModel * model,
        {
            furi_string_free(model->title);
            furi_string_free(model->empty_text);
            furi_string_free(model->scratch);
        },
        false);
    view_free(view->view);
    free(view);
}

View* fm_browser_view_get_view(FmBrowserView* view) {
    return view->view;
}

void fm_browser_view_set_callback(FmBrowserView* view, FmBrowserCallback callback, void* context) {
    view->callback = callback;
    view->context = context;
}

void fm_browser_view_set_list(FmBrowserView* view, FmList* list, bool has_parent) {
    with_view_model(
        view->view,
        FmBrowserModel * model,
        {
            model->list = list;
            model->has_parent = has_parent;
            fm_browser_fix_cursor(model);
        },
        true);
}

FmList* fm_browser_view_lock(FmBrowserView* view) {
    furi_check(!view->locked_model);
    FmBrowserModel* model = view_get_model(view->view);
    view->locked_model = model;
    return model->list;
}

void fm_browser_view_unlock(FmBrowserView* view) {
    FmBrowserModel* model = view->locked_model;
    furi_check(model);
    fm_browser_fix_cursor(model);
    view->locked_model = NULL;
    view_commit_model(view->view, true);
}

void fm_browser_view_set_title(FmBrowserView* view, const char* title) {
    with_view_model(
        view->view, FmBrowserModel * model, { furi_string_set(model->title, title); }, true);
}

void fm_browser_view_set_empty_text(FmBrowserView* view, const char* text) {
    with_view_model(
        view->view, FmBrowserModel * model, { furi_string_set(model->empty_text, text); }, true);
}

void fm_browser_view_set_loading(FmBrowserView* view, bool loading) {
    with_view_model(view->view, FmBrowserModel * model, { model->loading = loading; }, true);
}

int32_t fm_browser_view_get_selected(FmBrowserView* view) {
    int32_t index = -1;
    with_view_model(
        view->view,
        FmBrowserModel * model,
        {
            size_t rows = fm_browser_rows(model);
            if(rows && !(model->has_parent && model->cursor == 0)) {
                index = model->cursor - (model->has_parent ? 1 : 0);
            }
        },
        false);
    return index;
}

void fm_browser_view_set_selected(FmBrowserView* view, int32_t index) {
    with_view_model(
        view->view,
        FmBrowserModel * model,
        {
            model->cursor = index < 0 ? 0 : index + (model->has_parent ? 1 : 0);
            // Show the selection near the middle when jumping
            model->offset = model->cursor > FM_ROWS / 2 ? model->cursor - FM_ROWS / 2 : 0;
            fm_browser_fix_cursor(model);
        },
        true);
}

void fm_browser_view_move_down(FmBrowserView* view) {
    with_view_model(
        view->view,
        FmBrowserModel * model,
        {
            if(model->cursor + 1 < fm_browser_rows(model)) model->cursor++;
            fm_browser_fix_cursor(model);
        },
        true);
}
