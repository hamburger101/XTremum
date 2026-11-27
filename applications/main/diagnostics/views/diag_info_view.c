#include "diag_info_view.h"

#include <furi.h>
#include <gui/elements.h>
#include <stdlib.h>
#include <string.h>

#define DIAG_HEADER_H   (10)
#define DIAG_ROW_H      (9)
#define DIAG_ROWS       (6)
#define DIAG_GRAPH_MAX  (120)
#define DIAG_GRAPH_ROWS (3)

struct DiagInfoView {
    View* view;
    DiagInfoViewCallback ok_callback;
    void* ok_context;
};

typedef struct {
    FuriString* title;
    FuriString* hint;
    FuriString* text;
    FuriString* scratch;
    FuriString* value;
    size_t lines;
    size_t offset;
    uint8_t graph[DIAG_GRAPH_MAX];
    size_t graph_count;
} DiagInfoModel;

static size_t diag_info_count_lines(const char* text) {
    if(!text[0]) return 0;
    size_t lines = 1;
    for(const char* p = text; *p; p++) {
        if(*p == '\n') lines++;
    }
    return lines;
}

static void diag_info_draw_graph(Canvas* canvas, DiagInfoModel* model, int32_t y, size_t width) {
    const int32_t height = DIAG_GRAPH_ROWS * DIAG_ROW_H - 2;
    const int32_t x0 = 2;
    const int32_t w = width - 4;
    canvas_draw_frame(canvas, x0, y + 1, w, height);
    // 50% guide
    for(int32_t x = x0 + 2; x < x0 + w - 1; x += 4) {
        canvas_draw_dot(canvas, x, y + 1 + height / 2);
    }
    size_t count = MIN(model->graph_count, (size_t)(w - 2));
    for(size_t i = 0; i < count; i++) {
        uint8_t value = model->graph[model->graph_count - count + i];
        int32_t bar = (value * (height - 2)) / 100;
        int32_t x = x0 + w - 1 - (int32_t)count + i;
        if(bar > 0) canvas_draw_line(canvas, x, y + height - 1, x, y + height - bar);
    }
}

static void diag_info_draw_row(
    Canvas* canvas,
    DiagInfoModel* model,
    const char* line,
    size_t len,
    int32_t y,
    size_t width) {
    int32_t baseline = y + 8;
    if(!len) return;

    if(line[0] == '\x01') return; // Under a graph

    if(line[0] == '~') {
        diag_info_draw_graph(canvas, model, y, width);
        return;
    }

    if(line[0] == '%') {
        int percent = atoi(line + 1);
        percent = CLAMP(percent, 100, 0);
        canvas_draw_frame(canvas, 2, y + 2, width - 4, 6);
        canvas_draw_box(canvas, 2, y + 2, ((width - 4) * percent) / 100, 6);
        return;
    }

    if(line[0] == '#') {
        furi_string_set_strn(model->scratch, line + 1, len - 1);
        elements_string_fit_width(canvas, model->scratch, width - 8);
        canvas_draw_str(canvas, 1, baseline, furi_string_get_cstr(model->scratch));
        int32_t end = canvas_string_width(canvas, furi_string_get_cstr(model->scratch)) + 4;
        if(end < (int32_t)width - 2) {
            canvas_draw_line(canvas, end, y + 5, width - 2, y + 5);
        }
        return;
    }

    int32_t x = 2;
    if(line[0] == '!') {
        // Marked line: inverted "!" in front
        canvas_draw_box(canvas, 1, y + 1, 5, 8);
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_line(canvas, 3, y + 2, 3, y + 5);
        canvas_draw_dot(canvas, 3, y + 7);
        canvas_set_color(canvas, ColorBlack);
        line++;
        len--;
        x = 8;
    }

    const char* tab = memchr(line, '\t', len);
    if(tab) {
        size_t label_len = tab - line;
        furi_string_set_strn(model->value, tab + 1, len - label_len - 1);
        elements_string_fit_width(canvas, model->value, (width - x) * 2 / 3);
        size_t value_width = canvas_string_width(canvas, furi_string_get_cstr(model->value));
        canvas_draw_str_aligned(
            canvas,
            width - 2,
            baseline,
            AlignRight,
            AlignBottom,
            furi_string_get_cstr(model->value));
        furi_string_set_strn(model->scratch, line, label_len);
        int32_t room = (int32_t)width - 2 - x - (int32_t)value_width - 4;
        if(room > 8) {
            elements_string_fit_width(canvas, model->scratch, room);
            canvas_draw_str(canvas, x, baseline, furi_string_get_cstr(model->scratch));
        }
    } else {
        furi_string_set_strn(model->scratch, line, len);
        elements_string_fit_width(canvas, model->scratch, width - 2 - x);
        canvas_draw_str(canvas, x, baseline, furi_string_get_cstr(model->scratch));
    }
}

static void diag_info_view_draw(Canvas* canvas, void* _model) {
    DiagInfoModel* model = _model;
    canvas_clear(canvas);
    canvas_set_font(canvas, FontSecondary);

    // Header bar, as in the other XTremum apps
    canvas_set_color(canvas, ColorBlack);
    canvas_draw_box(canvas, 0, 0, 128, DIAG_HEADER_H);
    canvas_set_color(canvas, ColorWhite);
    size_t hint_width = 0;
    if(!furi_string_empty(model->hint)) {
        canvas_draw_str_aligned(
            canvas, 126, 1, AlignRight, AlignTop, furi_string_get_cstr(model->hint));
        hint_width = canvas_string_width(canvas, furi_string_get_cstr(model->hint)) + 4;
    }
    furi_string_set(model->scratch, model->title);
    elements_string_fit_width(canvas, model->scratch, 124 - hint_width);
    canvas_draw_str(canvas, 2, 8, furi_string_get_cstr(model->scratch));
    canvas_set_color(canvas, ColorBlack);

    bool scrollbar = model->lines > DIAG_ROWS;
    size_t width = scrollbar ? 124 : 128;
    const char* line = furi_string_get_cstr(model->text);
    size_t index = 0;
    while(line && index < model->offset + DIAG_ROWS) {
        const char* end = strchr(line, '\n');
        size_t len = end ? (size_t)(end - line) : strlen(line);
        if(index >= model->offset) {
            diag_info_draw_row(
                canvas,
                model,
                line,
                len,
                DIAG_HEADER_H + (index - model->offset) * DIAG_ROW_H,
                width);
        }
        index++;
        line = end ? end + 1 : NULL;
    }

    if(scrollbar) {
        elements_scrollbar_pos(
            canvas,
            128,
            DIAG_HEADER_H + 1,
            64 - DIAG_HEADER_H - 1,
            model->offset,
            model->lines - DIAG_ROWS + 1);
    }
}

static bool diag_info_view_input(InputEvent* event, void* context) {
    DiagInfoView* info = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    if(event->key == InputKeyOk) {
        if(event->type == InputTypeShort && info->ok_callback) {
            info->ok_callback(info->ok_context);
            return true;
        }
        return false;
    }

    int32_t step = 0;
    if(event->key == InputKeyUp) step = -1;
    if(event->key == InputKeyDown) step = 1;
    if(event->key == InputKeyLeft) step = -DIAG_ROWS;
    if(event->key == InputKeyRight) step = DIAG_ROWS;
    if(!step) return false;

    with_view_model(
        info->view,
        DiagInfoModel * model,
        {
            int32_t max = model->lines > DIAG_ROWS ? (int32_t)(model->lines - DIAG_ROWS) : 0;
            int32_t offset = (int32_t)model->offset + step;
            model->offset = CLAMP(offset, max, 0);
        },
        true);
    return true;
}

DiagInfoView* diag_info_view_alloc(void) {
    DiagInfoView* info = malloc(sizeof(DiagInfoView));
    info->ok_callback = NULL;
    info->ok_context = NULL;
    info->view = view_alloc();
    view_allocate_model(info->view, ViewModelTypeLocking, sizeof(DiagInfoModel));
    view_set_context(info->view, info);
    view_set_draw_callback(info->view, diag_info_view_draw);
    view_set_input_callback(info->view, diag_info_view_input);
    with_view_model(
        info->view,
        DiagInfoModel * model,
        {
            model->title = furi_string_alloc();
            model->hint = furi_string_alloc();
            model->text = furi_string_alloc();
            model->scratch = furi_string_alloc();
            model->value = furi_string_alloc();
            model->lines = 0;
            model->offset = 0;
            model->graph_count = 0;
        },
        false);
    return info;
}

void diag_info_view_free(DiagInfoView* info) {
    with_view_model(
        info->view,
        DiagInfoModel * model,
        {
            furi_string_free(model->title);
            furi_string_free(model->hint);
            furi_string_free(model->text);
            furi_string_free(model->scratch);
            furi_string_free(model->value);
        },
        false);
    view_free(info->view);
    free(info);
}

View* diag_info_view_get_view(DiagInfoView* info) {
    return info->view;
}

void diag_info_view_set_title(DiagInfoView* info, const char* title, const char* hint) {
    with_view_model(
        info->view,
        DiagInfoModel * model,
        {
            furi_string_set(model->title, title);
            furi_string_set(model->hint, hint ? hint : "");
        },
        true);
}

void diag_info_view_set_text(DiagInfoView* info, const char* text) {
    with_view_model(
        info->view,
        DiagInfoModel * model,
        {
            furi_string_set(model->text, text);
            model->lines = diag_info_count_lines(text);
            size_t max = model->lines > DIAG_ROWS ? model->lines - DIAG_ROWS : 0;
            if(model->offset > max) model->offset = max;
        },
        true);
}

void diag_info_view_reset(DiagInfoView* info) {
    with_view_model(
        info->view,
        DiagInfoModel * model,
        {
            furi_string_reset(model->text);
            model->lines = 0;
            model->offset = 0;
            model->graph_count = 0;
        },
        true);
    info->ok_callback = NULL;
    info->ok_context = NULL;
}

void diag_info_view_set_graph(DiagInfoView* info, const uint8_t* samples, size_t count) {
    with_view_model(
        info->view,
        DiagInfoModel * model,
        {
            count = MIN(count, (size_t)DIAG_GRAPH_MAX);
            memcpy(model->graph, samples, count);
            model->graph_count = count;
        },
        true);
}

void diag_info_view_set_ok_callback(
    DiagInfoView* info,
    DiagInfoViewCallback callback,
    void* context) {
    info->ok_callback = callback;
    info->ok_context = context;
}
