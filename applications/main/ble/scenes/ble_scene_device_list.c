#include "../ble_app_i.h"

#include <stdlib.h>

// Device picker for "BLE Device Information": devices from the last scan

static void ble_scene_device_list_submenu_callback(void* context, uint32_t index) {
    BleApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventDeviceListBase + index);
}

static void
    ble_scene_device_list_button_callback(GuiButtonType result, InputType type, void* context) {
    BleApp* app = context;
    if(result == GuiButtonTypeCenter && type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventScanNow);
    }
}

// Insertion sort by RSSI, strongest first (qsort is not in the app API)
static void ble_scene_device_list_sort(uint8_t* order, size_t count, const BleDeviceList* list) {
    for(size_t i = 1; i < count; i++) {
        uint8_t key = order[i];
        int j = i - 1;
        while(j >= 0 && list->devices[order[j]].rssi < list->devices[key].rssi) {
            order[j + 1] = order[j];
            j--;
        }
        order[j + 1] = key;
    }
}

void ble_scene_device_list_on_enter(void* context) {
    BleApp* app = context;

    if(app->devices->count == 0) {
        widget_reset(app->widget);
        widget_add_string_element(
            app->widget, 64, 2, AlignCenter, AlignTop, FontPrimary, "Device Information");
        widget_add_string_multiline_element(
            app->widget,
            64,
            30,
            AlignCenter,
            AlignCenter,
            FontSecondary,
            furi_hal_bt_is_scan_supported() ?
                "No devices yet.\nScan to discover nearby\nBLE devices." :
                "Scanning needs the full\nBLE radio stack.");
        if(furi_hal_bt_is_scan_supported()) {
            widget_add_button_element(
                app->widget,
                GuiButtonTypeCenter,
                "Scan",
                ble_scene_device_list_button_callback,
                app);
        }
        view_dispatcher_switch_to_view(app->view_dispatcher, BleViewWidget);
        return;
    }

    // Strongest first
    uint8_t order[BLE_DEVICE_LIST_MAX];
    for(size_t i = 0; i < app->devices->count; i++) {
        order[i] = i;
    }
    ble_scene_device_list_sort(order, app->devices->count, app->devices);

    Submenu* submenu = app->submenu;
    furi_string_printf(app->text, "Devices (%u)", app->devices->count);
    submenu_set_header(submenu, furi_string_get_cstr(app->text));
    char label[40];
    char name[BLE_DEVICE_NAME_MAX];
    for(size_t i = 0; i < app->devices->count; i++) {
        const BleDevice* device = &app->devices->devices[order[i]];
        ble_device_get_label(device, name, sizeof(name));
        if(device->rssi == BLE_DEVICE_RSSI_NONE) {
            snprintf(label, sizeof(label), "-- %s", name);
        } else {
            snprintf(label, sizeof(label), "%d %s", device->rssi, name);
        }
        submenu_add_item(submenu, label, order[i], ble_scene_device_list_submenu_callback, app);
    }
    if(app->selected_device >= 0) {
        submenu_set_selected_item(submenu, app->selected_device);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewSubmenu);
}

bool ble_scene_device_list_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == BleCustomEventScanNow) {
            ble_app_scan_stop(app);
            ble_device_list_reset(app->devices);
            ble_scanner_view_reset(app->scanner_view);
            app->selected_device = -1;
            scene_manager_next_scene(app->scene_manager, BleSceneScanner);
            consumed = true;
        } else if(event.event >= BleCustomEventDeviceListBase) {
            ble_app_select_device(app, event.event - BleCustomEventDeviceListBase);
            scene_manager_next_scene(app->scene_manager, BleSceneDeviceInfo);
            consumed = true;
        }
    }

    return consumed;
}

void ble_scene_device_list_on_exit(void* context) {
    BleApp* app = context;
    submenu_reset(app->submenu);
    widget_reset(app->widget);
}
