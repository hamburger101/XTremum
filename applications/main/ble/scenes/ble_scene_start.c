#include "../ble_app_i.h"

typedef enum {
    BleStartIndexScanner,
    BleStartIndexDeviceInfo,
    BleStartIndexSettings,
    BleStartIndexSpam,
} BleStartIndex;

static void ble_scene_start_submenu_callback(void* context, uint32_t index) {
    BleApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void ble_scene_start_on_enter(void* context) {
    BleApp* app = context;
    Submenu* submenu = app->submenu;

    submenu_set_header(submenu, "BLE");
    submenu_add_item(
        submenu, "BLE Scanner", BleStartIndexScanner, ble_scene_start_submenu_callback, app);
    submenu_add_item(
        submenu,
        "BLE Device Information",
        BleStartIndexDeviceInfo,
        ble_scene_start_submenu_callback,
        app);
    submenu_add_item(
        submenu, "BLE Settings", BleStartIndexSettings, ble_scene_start_submenu_callback, app);
    submenu_add_item(
        submenu, "BLE Spam", BleStartIndexSpam, ble_scene_start_submenu_callback, app);

    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, BleSceneStart));
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewSubmenu);
}

bool ble_scene_start_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        scene_manager_set_scene_state(app->scene_manager, BleSceneStart, event.event);
        consumed = true;
        switch(event.event) {
        case BleStartIndexScanner:
            // Fresh scan every time the scanner is opened from the menu
            ble_app_scan_stop(app);
            ble_device_list_reset(app->devices);
            ble_scanner_view_reset(app->scanner_view);
            app->selected_device = -1;
            scene_manager_next_scene(app->scene_manager, BleSceneScanner);
            break;
        case BleStartIndexDeviceInfo:
            scene_manager_next_scene(app->scene_manager, BleSceneDeviceList);
            break;
        case BleStartIndexSettings:
            scene_manager_next_scene(app->scene_manager, BleSceneSettings);
            break;
        case BleStartIndexSpam:
            scene_manager_next_scene(app->scene_manager, BleSceneBeacon);
            break;
        default:
            consumed = false;
            break;
        }
    }

    return consumed;
}

void ble_scene_start_on_exit(void* context) {
    BleApp* app = context;
    submenu_reset(app->submenu);
}
