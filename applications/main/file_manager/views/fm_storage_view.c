#include "fm_storage_view.h"

#include <gui/elements.h>
#include <assets_icons.h>

#define FM_STORAGE_ITEMS_MAX (24)
#define FM_STORAGE_NAME_MAX  (24)
#define FM_STORAGE_ROWS      (3)
#define FM_STORAGE_LIST_Y    (34)

struct FmStorageView {
    View* view;
    FmStorageAnalyzeCallback callback;
    void* context;
};

typedef struct {
    char name[FM_STORAGE_NAME_MAX];
    uint32_t size;
    bool is_dir;
} FmStorageItem;

typedef struct {
    bool valid;
    uint64_t total;
    uint64_t free;
    bool analyzed;
    FmStorageItem items[FM_STORAGE_ITEMS_MAX];
    size_t count;
    size_t offset;
} FmStorageModel;

static void fm_storage_draw(Canvas* canvas, void* _model) {
    FmStorageModel* model = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    canvas_set_font(canvas, FontPrimary);
    canvas_draw_str(canvas, 0, 10, "SD Card");
    canvas_set_font(canvas, FontSecondary);

    if(!model->valid) {
        elements_multiline_text_aligned(
            canvas, 64, 38, AlignCenter, AlignCenter, "SD card not available");
        return;
    }

    char total[12];
    char used[12];
    char free_text[12];
    uint64_t used_bytes = model->total > model->free ? model->total - model->free : 0;
    fm_format_size(model->total, total, sizeof(total));
    fm_format_size(used_bytes, used, sizeof(used));
    fm_format_size(model->free, free_text, sizeof(free_text));
    canvas_draw_str_aligned(canvas, 127, 2, AlignRight, AlignTop, total);

    // Usage bar
    float fraction = model->total ? (float)used_bytes / (float)model->total : 0;
    canvas_draw_rframe(canvas, 0, 13, 128, 9, 2);
    size_t fill = (size_t)(fraction * 124);
    if(fill == 0 && used_bytes) fill = 1;
    if(fill) canvas_draw_box(canvas, 2, 15, fill, 5);

    char line[40];
    snprintf(
        line, sizeof(line), "Used %s (%d%%)  Free %s", used, (int)(fraction * 100), free_text);
    canvas_draw_str(canvas, 0, 31, line);

    if(!model->analyzed) {
        canvas_draw_line(canvas, 0, 34, 127, 34);
        elements_multiline_text_aligned(
            canvas, 64, 47, AlignCenter, AlignCenter, "OK: see what uses the space");
        canvas_draw_str_aligned(canvas, 64, 55, AlignCenter, AlignTop, "(reads the whole card)");
        return;
    }
    if(!model->count) {
        canvas_draw_str_aligned(canvas, 64, 46, AlignCenter, AlignCenter, "Card is empty");
        return;
    }

    uint32_t biggest = model->items[0].size ? model->items[0].size : 1;
    for(size_t i = 0; i < FM_STORAGE_ROWS; i++) {
        size_t index = model->offset + i;
        if(index >= model->count) break;
        const FmStorageItem* item = &model->items[index];
        int32_t y = FM_STORAGE_LIST_Y + i * 10;
        char size[12];
        fm_format_size(item->size, size, sizeof(size));
        canvas_draw_icon(canvas, 0, y - 1, item->is_dir ? &I_dir_10px : &I_file_10px);
        FuriString* name = furi_string_alloc_set(item->name);
        size_t size_width = canvas_string_width(canvas, size);
        elements_string_fit_width(canvas, name, 118 - 12 - size_width - 4);
        canvas_draw_str(canvas, 12, y + 7, furi_string_get_cstr(name));
        furi_string_free(name);
        canvas_draw_str_aligned(canvas, 120, y, AlignRight, AlignTop, size);
        // Bar relative to the biggest item
        size_t bar = (size_t)((uint64_t)item->size * 108 / biggest);
        if(bar) canvas_draw_line(canvas, 12, y + 8, 12 + bar, y + 8);
    }
    if(model->count > FM_STORAGE_ROWS) {
        elements_scrollbar_pos(
            canvas, 128, FM_STORAGE_LIST_Y, 30, model->offset, model->count - FM_STORAGE_ROWS + 1);
    }
}

static bool fm_storage_input(InputEvent* event, void* context) {
    FmStorageView* view = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) {
        return event->key != InputKeyBack;
    }
    bool consumed = true;
    switch(event->key) {
    case InputKeyUp:
    case InputKeyDown:
        with_view_model(
            view->view,
            FmStorageModel * model,
            {
                if(event->key == InputKeyUp && model->offset > 0) model->offset--;
                if(event->key == InputKeyDown && model->offset + FM_STORAGE_ROWS < model->count)
                    model->offset++;
            },
            true);
        break;
    case InputKeyOk:
        if(event->type == InputTypeShort && view->callback) view->callback(view->context);
        break;
    case InputKeyBack:
        consumed = false;
        break;
    default:
        break;
    }
    return consumed;
}

FmStorageView* fm_storage_view_alloc(void) {
    FmStorageView* view = malloc(sizeof(FmStorageView));
    memset(view, 0, sizeof(FmStorageView));
    view->view = view_alloc();
    view_allocate_model(view->view, ViewModelTypeLocking, sizeof(FmStorageModel));
    view_set_context(view->view, view);
    view_set_draw_callback(view->view, fm_storage_draw);
    view_set_input_callback(view->view, fm_storage_input);
    return view;
}

void fm_storage_view_free(FmStorageView* view) {
    view_free(view->view);
    free(view);
}

View* fm_storage_view_get_view(FmStorageView* view) {
    return view->view;
}

void fm_storage_view_set_analyze_callback(
    FmStorageView* view,
    FmStorageAnalyzeCallback callback,
    void* context) {
    view->callback = callback;
    view->context = context;
}

void fm_storage_view_set_totals(FmStorageView* view, bool valid, uint64_t total, uint64_t free) {
    with_view_model(
        view->view,
        FmStorageModel * model,
        {
            model->valid = valid;
            model->total = total;
            model->free = free;
        },
        true);
}

void fm_storage_view_set_items(FmStorageView* view, const FmList* items) {
    with_view_model(
        view->view,
        FmStorageModel * model,
        {
            model->count = 0;
            model->offset = 0;
            model->analyzed = items != NULL;
            for(size_t i = 0; items && i < items->count && i < FM_STORAGE_ITEMS_MAX; i++) {
                FmStorageItem* item = &model->items[model->count++];
                strlcpy(item->name, items->entries[i].name, sizeof(item->name));
                item->size = items->entries[i].size;
                item->is_dir = fm_entry_is_dir(&items->entries[i]);
            }
        },
        true);
}
