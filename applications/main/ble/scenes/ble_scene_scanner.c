#include "../ble_app_i.h"

static void ble_scene_scanner_view_callback(BleScannerViewEvent event, void* context) {
    BleApp* app = context;
    view_dispatcher_send_custom_event(
        app->view_dispatcher,
        event == BleScannerViewEventSelect ? BleCustomEventScannerSelect :
                                             BleCustomEventScannerRestart);
}

static void ble_scene_scanner_show_message(BleApp* app, const char* title, const char* text) {
    widget_reset(app->widget);
    widget_add_string_element(app->widget, 64, 2, AlignCenter, AlignTop, FontPrimary, title);
    widget_add_string_multiline_element(
        app->widget, 64, 38, AlignCenter, AlignCenter, FontSecondary, text);
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewWidget);
}

static void ble_scene_scanner_refresh(BleApp* app) {
    ble_scanner_view_update(
        app->scanner_view,
        app->devices,
        &app->settings,
        app->scanning,
        ble_app_scan_seconds_left(app));
}

void ble_scene_scanner_on_enter(void* context) {
    BleApp* app = context;

    if(!furi_hal_bt_is_scan_supported()) {
        ble_scene_scanner_show_message(
            app,
            "Not Supported",
            "Scanning needs the full\nBLE radio stack. Install\nthe XTremum update\npackage to get it.");
        return;
    }

    ble_scanner_view_set_callback(app->scanner_view, ble_scene_scanner_view_callback, app);
    // Returning from device info: keep the running scan and the list
    if(!app->scanning && app->devices->count == 0) {
        if(!ble_app_scan_start(app, true)) {
            ble_scene_scanner_show_message(
                app,
                "Scan Failed",
                "Could not start scanning.\nTry again, or restart\nthe Flipper.");
            return;
        }
    }
    ble_scene_scanner_refresh(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewScanner);
}

bool ble_scene_scanner_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeTick) {
        if(furi_hal_bt_is_scan_supported()) {
            ble_scene_scanner_refresh(app);
        }
        consumed = true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == BleCustomEventScannerSelect) {
            int32_t index = ble_scanner_view_get_selected(app->scanner_view);
            if(index >= 0) {
                ble_app_select_device(app, index);
                scene_manager_next_scene(app->scene_manager, BleSceneDeviceInfo);
            }
            consumed = true;
        } else if(event.event == BleCustomEventScannerRestart) {
            // Keep the list, add new devices to it
            if(!ble_app_scan_start(app, false)) {
                notification_message(app->notifications, &sequence_error);
            }
            ble_scene_scanner_refresh(app);
            consumed = true;
        }
    } else if(event.type == SceneManagerEventTypeBack) {
        // Leaving the scanner for the menu: stop the radio
        ble_app_scan_stop(app);
    }

    return consumed;
}

void ble_scene_scanner_on_exit(void* context) {
    BleApp* app = context;
    widget_reset(app->widget);
}
