#include "diag_test_view.h"

#include <furi.h>
#include <gui/elements.h>
#include <input/input.h>
#include <stdio.h>
#include <assets_icons.h>

#define DIAG_LABEL_MS    (1500)
#define DIAG_BUTTONS     (6)
#define DIAG_BUTTONS_ALL ((1 << DIAG_BUTTONS) - 1)

typedef enum {
    DiagPatternBlack,
    DiagPatternWhite,
    DiagPatternChecker,
    DiagPatternCheckerLarge,
    DiagPatternVertical,
    DiagPatternHorizontal,
    DiagPatternFrame,
    DiagPatternGrid,
    DiagPatternText,
    DiagPatternCount,
} DiagPattern;

static const char* const diag_pattern_names[DiagPatternCount] = {
    "All pixels on",
    "All pixels off",
    "Checkerboard",
    "Large checkerboard",
    "Vertical lines",
    "Horizontal lines",
    "Edges and corners",
    "Grid",
    "Fonts",
};

struct DiagTestView {
    View* view;
    DiagTestViewCallback callback;
    void* context;
};

typedef struct {
    DiagTestMode mode;
    // Display
    uint8_t pattern;
    uint32_t label_tick;
    // Buttons
    uint8_t pressed;
    uint8_t seen;
    bool done;
    uint16_t presses[DIAG_BUTTONS];
    char last[24];
} DiagTestModel;

/* ---- Display patterns ------------------------------------------------------------- */

static void diag_test_draw_pattern(Canvas* canvas, DiagTestModel* model) {
    canvas_set_color(canvas, ColorBlack);
    switch(model->pattern) {
    case DiagPatternBlack:
        canvas_draw_box(canvas, 0, 0, 128, 64);
        break;
    case DiagPatternWhite:
        break;
    case DiagPatternChecker:
    case DiagPatternCheckerLarge: {
        int32_t size = model->pattern == DiagPatternChecker ? 1 : 8;
        for(int32_t y = 0; y < 64; y += size) {
            for(int32_t x = 0; x < 128; x += size) {
                if(((x / size) + (y / size)) % 2) canvas_draw_box(canvas, x, y, size, size);
            }
        }
        break;
    }
    case DiagPatternVertical:
        for(int32_t x = 0; x < 128; x += 2)
            canvas_draw_line(canvas, x, 0, x, 63);
        break;
    case DiagPatternHorizontal:
        for(int32_t y = 0; y < 64; y += 2)
            canvas_draw_line(canvas, 0, y, 127, y);
        break;
    case DiagPatternFrame:
        canvas_draw_frame(canvas, 0, 0, 128, 64);
        canvas_draw_frame(canvas, 2, 2, 124, 60);
        canvas_draw_line(canvas, 0, 0, 127, 63);
        canvas_draw_line(canvas, 0, 63, 127, 0);
        canvas_draw_circle(canvas, 64, 32, 20);
        break;
    case DiagPatternGrid:
        for(int32_t x = 0; x < 128; x += 8)
            canvas_draw_line(canvas, x, 0, x, 63);
        canvas_draw_line(canvas, 127, 0, 127, 63);
        for(int32_t y = 0; y < 64; y += 8)
            canvas_draw_line(canvas, 0, y, 127, y);
        canvas_draw_line(canvas, 0, 63, 127, 63);
        break;
    case DiagPatternText:
        canvas_set_font(canvas, FontPrimary);
        canvas_draw_str(canvas, 2, 11, "XTremum Display");
        canvas_set_font(canvas, FontSecondary);
        canvas_draw_str(canvas, 2, 22, "ABCDEFGHIJKLMNOPQRSTUVWXYZ");
        canvas_draw_str(canvas, 2, 31, "abcdefghijklmnopqrstuvwxyz");
        canvas_set_font(canvas, FontKeyboard);
        canvas_draw_str(canvas, 2, 41, "0123456789 !?#%&*()[]");
        canvas_set_font(canvas, FontBigNumbers);
        canvas_draw_str(canvas, 2, 62, "01234");
        break;
    default:
        break;
    }

    // Name of the pattern for a moment after switching, then nothing in the way
    if(furi_get_tick() - model->label_tick < DIAG_LABEL_MS) {
        char label[40];
        snprintf(
            label,
            sizeof(label),
            "%u/%u %s",
            model->pattern + 1,
            DiagPatternCount,
            diag_pattern_names[model->pattern]);
        canvas_set_font(canvas, FontSecondary);
        size_t width = canvas_string_width(canvas, label) + 6;
        canvas_set_color(canvas, ColorWhite);
        canvas_draw_box(canvas, 64 - width / 2, 25, width, 13);
        canvas_set_color(canvas, ColorBlack);
        canvas_draw_frame(canvas, 64 - width / 2, 25, width, 13);
        canvas_draw_str_aligned(canvas, 64, 32, AlignCenter, AlignCenter, label);
    }
}

/* ---- Buttons ------------------------------------------------------------------------ */

typedef struct {
    InputKey key;
    int8_t x;
    int8_t y;
    const Icon* icon;
    const char* name;
} DiagButton;

static const DiagButton diag_buttons[DIAG_BUTTONS] = {
    {InputKeyUp, 20, 12, &I_ButtonUp_7x4, "Up"},
    {InputKeyDown, 20, 42, &I_ButtonDown_7x4, "Down"},
    {InputKeyRight, 35, 27, &I_ButtonRight_4x7, "Right"},
    {InputKeyLeft, 5, 27, &I_ButtonLeft_4x7, "Left"},
    {InputKeyOk, 20, 27, &I_ButtonCenter_7x7, "OK"},
    {InputKeyBack, 50, 46, &I_Pin_back_arrow_10x8, "Back"},
};

static int diag_button_index(InputKey key) {
    for(int i = 0; i < DIAG_BUTTONS; i++) {
        if(diag_buttons[i].key == key) return i;
    }
    return -1;
}

static void diag_test_draw_buttons(Canvas* canvas, DiagTestModel* model) {
    canvas_set_color(canvas, ColorBlack);
    for(int i = 0; i < DIAG_BUTTONS; i++) {
        const DiagButton* button = &diag_buttons[i];
        int32_t size = button->key == InputKeyBack ? 15 : 13;
        bool pressed = model->pressed & (1 << i);
        if(pressed) {
            canvas_draw_rbox(canvas, button->x, button->y, size, size, 2);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_draw_rframe(canvas, button->x, button->y, size, size, 2);
            if(model->seen & (1 << i)) {
                // Seen: double frame
                canvas_draw_rframe(canvas, button->x + 1, button->y + 1, size - 2, size - 2, 1);
            }
        }
        int32_t icon_x = button->x + (size - icon_get_width(button->icon)) / 2;
        int32_t icon_y = button->y + (size - icon_get_height(button->icon)) / 2;
        canvas_draw_icon(canvas, icon_x, icon_y, button->icon);
        canvas_set_color(canvas, ColorBlack);
    }

    uint8_t seen = 0;
    for(int i = 0; i < DIAG_BUTTONS; i++) {
        if(model->seen & (1 << i)) seen++;
    }
    char text[32];
    canvas_set_font(canvas, FontPrimary);
    if(model->done) {
        canvas_draw_str(canvas, 70, 10, "All buttons");
        canvas_draw_str(canvas, 70, 20, "work!");
    } else {
        snprintf(text, sizeof(text), "Seen %u/%u", seen, DIAG_BUTTONS);
        canvas_draw_str(canvas, 70, 10, text);
    }
    canvas_set_font(canvas, FontSecondary);
    if(!model->done) canvas_draw_str(canvas, 70, 20, "Press each one");
    if(model->last[0]) {
        canvas_draw_str(canvas, 70, 32, "Last:");
        canvas_draw_str(canvas, 70, 41, model->last);
    }
    canvas_draw_str(canvas, 70, 62, "Hold Back: exit");
}

static void diag_test_view_draw(Canvas* canvas, void* _model) {
    DiagTestModel* model = _model;
    canvas_clear(canvas);
    if(model->mode == DiagTestModeDisplay) {
        diag_test_draw_pattern(canvas, model);
    } else {
        diag_test_draw_buttons(canvas, model);
    }
}

static const char* diag_input_type_name(InputType type) {
    switch(type) {
    case InputTypeShort:
        return "short";
    case InputTypeLong:
        return "long";
    case InputTypeRepeat:
        return "repeat";
    case InputTypePress:
        return "down";
    case InputTypeRelease:
        return "up";
    default:
        return "?";
    }
}

static bool diag_test_view_input(InputEvent* event, void* context) {
    DiagTestView* test = context;
    DiagTestViewEvent send = 0;
    bool do_send = false;
    bool consumed = false;

    with_view_model(
        test->view,
        DiagTestModel * model,
        {
            if(model->mode == DiagTestModeDisplay) {
                if(event->type == InputTypeShort || event->type == InputTypeRepeat) {
                    if(event->key == InputKeyRight || event->key == InputKeyDown) {
                        model->pattern = (model->pattern + 1) % DiagPatternCount;
                        model->label_tick = furi_get_tick();
                        consumed = true;
                    } else if(event->key == InputKeyLeft || event->key == InputKeyUp) {
                        model->pattern =
                            (model->pattern + DiagPatternCount - 1) % DiagPatternCount;
                        model->label_tick = furi_get_tick();
                        consumed = true;
                    } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
                        send = DiagTestViewEventBacklight;
                        do_send = true;
                        consumed = true;
                    }
                }
            } else {
                // Every event is shown; only holding Back leaves
                consumed = true;
                int index = diag_button_index(event->key);
                if(index >= 0) {
                    if(event->type == InputTypePress) {
                        model->pressed |= 1 << index;
                        if(model->presses[index] < UINT16_MAX) model->presses[index]++;
                    } else if(event->type == InputTypeRelease) {
                        if(model->pressed & (1 << index)) model->seen |= 1 << index;
                        model->pressed &= ~(1 << index);
                    }
                    snprintf(
                        model->last,
                        sizeof(model->last),
                        "%s %s",
                        diag_buttons[index].name,
                        diag_input_type_name(event->type));
                }
                if(event->key == InputKeyBack && event->type == InputTypeLong) {
                    // A long press proves Back works; its release comes after we leave
                    model->seen |= 1 << diag_button_index(InputKeyBack);
                    send = DiagTestViewEventExit;
                    do_send = true;
                } else if(!model->done && model->seen == DIAG_BUTTONS_ALL) {
                    model->done = true;
                    send = DiagTestViewEventButtonsDone;
                    do_send = true;
                }
            }
        },
        true);

    if(do_send && test->callback) test->callback(send, test->context);
    return consumed;
}

DiagTestView* diag_test_view_alloc(void) {
    DiagTestView* test = malloc(sizeof(DiagTestView));
    test->callback = NULL;
    test->context = NULL;
    test->view = view_alloc();
    view_allocate_model(test->view, ViewModelTypeLocking, sizeof(DiagTestModel));
    view_set_context(test->view, test);
    view_set_draw_callback(test->view, diag_test_view_draw);
    view_set_input_callback(test->view, diag_test_view_input);
    diag_test_view_set_mode(test, DiagTestModeDisplay);
    return test;
}

void diag_test_view_free(DiagTestView* test) {
    view_free(test->view);
    free(test);
}

View* diag_test_view_get_view(DiagTestView* test) {
    return test->view;
}

void diag_test_view_set_mode(DiagTestView* test, DiagTestMode mode) {
    with_view_model(
        test->view,
        DiagTestModel * model,
        {
            memset(model, 0, sizeof(DiagTestModel));
            model->mode = mode;
            model->label_tick = furi_get_tick();
        },
        true);
}

void diag_test_view_set_callback(DiagTestView* test, DiagTestViewCallback callback, void* context) {
    test->callback = callback;
    test->context = context;
}

void diag_test_view_tick(DiagTestView* test) {
    with_view_model(test->view, DiagTestModel * model, { UNUSED(model); }, true);
}

uint8_t diag_test_view_get_seen(DiagTestView* test) {
    uint8_t seen = 0;
    with_view_model(test->view, DiagTestModel * model, { seen = model->seen; }, false);
    return seen;
}
