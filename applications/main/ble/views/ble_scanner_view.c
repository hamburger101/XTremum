#include "ble_scanner_view.h"

#include <gui/elements.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>

#define ROW_HEIGHT   (10)
#define ROWS_VISIBLE (5)
#define LIST_TOP     (13)
#define LABEL_MAX    (22)

typedef struct {
    char label[LABEL_MAX];
    int8_t rssi;
    uint8_t index; /**< Index in BleDeviceList */
    uint8_t address[GAP_MAC_ADDR_SIZE];
    uint8_t address_type;
} BleScannerRow;

typedef struct {
    BleScannerRow rows[BLE_DEVICE_LIST_MAX];
    uint8_t count;
    uint8_t selected;
    uint8_t offset;
    uint8_t total; /**< Devices seen, including filtered out ones */
    bool scanning;
    uint32_t seconds_left;
    uint8_t anim;
} BleScannerViewModel;

struct BleScannerView {
    View* view;
    BleScannerViewCallback callback;
    void* context;
};

static void ble_scanner_view_draw(Canvas* canvas, void* _model) {
    BleScannerViewModel* model = _model;
    canvas_clear(canvas);
    canvas_set_color(canvas, ColorBlack);

    // Header
    canvas_set_font(canvas, FontPrimary);
    char header[32];
    if(model->scanning) {
        static const char* const dots[] = {"", ".", "..", "..."};
        snprintf(header, sizeof(header), "Scanning%s", dots[model->anim % 4]);
    } else {
        snprintf(header, sizeof(header), "Stopped");
    }
    canvas_draw_str(canvas, 0, 9, header);

    canvas_set_font(canvas, FontSecondary);
    char status[24];
    if(model->scanning && model->seconds_left) {
        snprintf(
            status,
            sizeof(status),
            "%u  %lu:%02lu",
            model->total,
            model->seconds_left / 60,
            model->seconds_left % 60);
    } else if(!model->scanning) {
        snprintf(status, sizeof(status), "%u  [>] Scan", model->total);
    } else {
        snprintf(status, sizeof(status), "%u found", model->total);
    }
    canvas_draw_str_aligned(canvas, 127, 1, AlignRight, AlignTop, status);
    canvas_draw_line(canvas, 0, 11, 127, 11);

    if(model->count == 0) {
        canvas_draw_str_aligned(
            canvas,
            64,
            38,
            AlignCenter,
            AlignCenter,
            model->scanning ? "Looking for devices..." :
                              (model->total ? "All devices filtered" : "No devices found"));
        return;
    }

    for(uint8_t i = 0; i < ROWS_VISIBLE && (model->offset + i) < model->count; i++) {
        const BleScannerRow* row = &model->rows[model->offset + i];
        uint8_t y = LIST_TOP + i * ROW_HEIGHT;
        bool selected = (model->offset + i) == model->selected;
        if(selected) {
            canvas_set_color(canvas, ColorBlack);
            elements_slightly_rounded_box(canvas, 0, y, 123, ROW_HEIGHT);
            canvas_set_color(canvas, ColorWhite);
        } else {
            canvas_set_color(canvas, ColorBlack);
        }
        char rssi[6];
        if(row->rssi == BLE_DEVICE_RSSI_NONE) {
            strlcpy(rssi, "--", sizeof(rssi));
        } else {
            snprintf(rssi, sizeof(rssi), "%d", row->rssi);
        }
        canvas_draw_str_aligned(canvas, 121, y + 1, AlignRight, AlignTop, rssi);
        // Label, trimmed so it does not run into the RSSI column
        char label[LABEL_MAX];
        strlcpy(label, row->label, sizeof(label));
        while(strlen(label) > 0 && canvas_string_width(canvas, label) > 100) {
            label[strlen(label) - 1] = '\0';
        }
        canvas_draw_str(canvas, 2, y + 8, label);
    }
    canvas_set_color(canvas, ColorBlack);
    elements_scrollbar_pos(canvas, 127, LIST_TOP, 64 - LIST_TOP, model->selected, model->count);
}

static bool ble_scanner_view_input(InputEvent* event, void* context) {
    BleScannerView* instance = context;
    if(event->type != InputTypeShort && event->type != InputTypeRepeat) return false;

    bool consumed = false;
    bool select = false;
    bool restart = false;
    with_view_model(
        instance->view,
        BleScannerViewModel * model,
        {
            if(event->key == InputKeyUp && model->count) {
                model->selected = model->selected ? model->selected - 1 : model->count - 1;
                consumed = true;
            } else if(event->key == InputKeyDown && model->count) {
                model->selected = (model->selected + 1) % model->count;
                consumed = true;
            } else if(event->key == InputKeyOk && event->type == InputTypeShort) {
                select = model->count > 0;
                consumed = true;
            } else if(event->key == InputKeyRight && event->type == InputTypeShort) {
                restart = !model->scanning;
                consumed = true;
            }
            // Keep selection visible
            if(model->selected < model->offset) {
                model->offset = model->selected;
            } else if(model->selected >= model->offset + ROWS_VISIBLE) {
                model->offset = model->selected - ROWS_VISIBLE + 1;
            }
        },
        consumed);

    if(instance->callback) {
        if(select) instance->callback(BleScannerViewEventSelect, instance->context);
        if(restart) instance->callback(BleScannerViewEventRestart, instance->context);
    }
    return consumed;
}

BleScannerView* ble_scanner_view_alloc(void) {
    BleScannerView* instance = malloc(sizeof(BleScannerView));
    instance->view = view_alloc();
    view_allocate_model(instance->view, ViewModelTypeLocking, sizeof(BleScannerViewModel));
    view_set_context(instance->view, instance);
    view_set_draw_callback(instance->view, ble_scanner_view_draw);
    view_set_input_callback(instance->view, ble_scanner_view_input);
    instance->callback = NULL;
    instance->context = NULL;
    return instance;
}

void ble_scanner_view_free(BleScannerView* instance) {
    furi_check(instance);
    view_free(instance->view);
    free(instance);
}

View* ble_scanner_view_get_view(BleScannerView* instance) {
    furi_check(instance);
    return instance->view;
}

void ble_scanner_view_set_callback(
    BleScannerView* instance,
    BleScannerViewCallback callback,
    void* context) {
    furi_check(instance);
    instance->callback = callback;
    instance->context = context;
}

static int ble_scanner_row_compare(
    const BleScannerRow* ra,
    const BleScannerRow* rb,
    const BleDeviceList* list,
    BleSort sort) {
    switch(sort) {
    case BleSortName: {
        const BleDevice* da = &list->devices[ra->index];
        const BleDevice* db = &list->devices[rb->index];
        // Named devices first, then by label
        if((da->name[0] != 0) != (db->name[0] != 0)) return da->name[0] ? -1 : 1;
        int cmp = strcasecmp(ra->label, rb->label);
        if(cmp) return cmp;
        break;
    }
    case BleSortFirstSeen: {
        uint32_t fa = list->devices[ra->index].first_seen;
        uint32_t fb = list->devices[rb->index].first_seen;
        if(fa != fb) return fa < fb ? -1 : 1;
        break;
    }
    default:
        break;
    }
    // Strongest signal first, stable on list index
    if(ra->rssi != rb->rssi) return rb->rssi - ra->rssi;
    return ra->index - rb->index;
}

// Insertion sort: at most BLE_DEVICE_LIST_MAX rows, and qsort is not in the app API
static void ble_scanner_sort_rows(
    BleScannerRow* rows,
    uint8_t count,
    const BleDeviceList* list,
    BleSort sort) {
    for(uint8_t i = 1; i < count; i++) {
        BleScannerRow key = rows[i];
        int j = i - 1;
        while(j >= 0 && ble_scanner_row_compare(&rows[j], &key, list, sort) > 0) {
            rows[j + 1] = rows[j];
            j--;
        }
        rows[j + 1] = key;
    }
}

void ble_scanner_view_update(
    BleScannerView* instance,
    const BleDeviceList* list,
    const BleSettings* settings,
    bool scanning,
    uint32_t seconds_left) {
    furi_check(instance);
    furi_check(list);
    furi_check(settings);

    int8_t min_rssi = ble_settings_get_min_rssi(settings);

    with_view_model(
        instance->view,
        BleScannerViewModel * model,
        {
            // Remember selected device to keep the cursor on it
            bool had_selection = model->count > 0;
            uint8_t selected_address[GAP_MAC_ADDR_SIZE] = {0};
            uint8_t selected_type = 0;
            if(had_selection) {
                memcpy(
                    selected_address,
                    model->rows[model->selected].address,
                    sizeof(selected_address));
                selected_type = model->rows[model->selected].address_type;
            }

            model->count = 0;
            for(size_t i = 0; i < list->count; i++) {
                const BleDevice* d = &list->devices[i];
                if(d->rssi < min_rssi) continue;
                if(settings->hide_unnamed && !d->name[0]) continue;
                BleScannerRow* row = &model->rows[model->count++];
                ble_device_get_label(d, row->label, sizeof(row->label));
                row->rssi = d->rssi;
                row->index = i;
                memcpy(row->address, d->address, sizeof(row->address));
                row->address_type = d->address_type;
            }

            ble_scanner_sort_rows(model->rows, model->count, list, settings->sort);

            uint8_t selected = 0;
            if(had_selection) {
                for(uint8_t i = 0; i < model->count; i++) {
                    if(model->rows[i].address_type == selected_type &&
                       memcmp(model->rows[i].address, selected_address, GAP_MAC_ADDR_SIZE) == 0) {
                        selected = i;
                        break;
                    }
                }
            }
            model->selected = selected;
            if(model->selected < model->offset) {
                model->offset = model->selected;
            } else if(model->selected >= model->offset + ROWS_VISIBLE) {
                model->offset = model->selected - ROWS_VISIBLE + 1;
            }
            if(model->offset + ROWS_VISIBLE > model->count) {
                model->offset = model->count > ROWS_VISIBLE ? model->count - ROWS_VISIBLE : 0;
            }

            model->total = list->count;
            model->scanning = scanning;
            model->seconds_left = seconds_left;
            model->anim++;
        },
        true);
}

void ble_scanner_view_reset(BleScannerView* instance) {
    furi_check(instance);
    with_view_model(
        instance->view,
        BleScannerViewModel * model,
        {
            model->count = 0;
            model->selected = 0;
            model->offset = 0;
            model->total = 0;
            model->scanning = false;
        },
        true);
}

int32_t ble_scanner_view_get_selected(BleScannerView* instance) {
    furi_check(instance);
    int32_t index = -1;
    with_view_model(
        instance->view,
        BleScannerViewModel * model,
        {
            if(model->count) index = model->rows[model->selected].index;
        },
        false);
    return index;
}
