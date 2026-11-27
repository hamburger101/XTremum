#include "ble_app_i.h"

#include <string.h>

#define TAG "BleApp"

#define BLE_APP_TICK_MS    (250)
#define BLE_DRAIN_PER_TICK (BLE_SCAN_QUEUE_SIZE)

// Runs in the BLE event thread: only copy the report and return
static void ble_app_scan_callback(const GapScanReport* report, void* context) {
    BleApp* app = context;
    furi_message_queue_put(app->scan_queue, report, 0);
}

static void ble_app_drain_scan_queue(BleApp* app) {
    GapScanReport report;
    for(size_t i = 0; i < BLE_DRAIN_PER_TICK; i++) {
        if(furi_message_queue_get(app->scan_queue, &report, 0) != FuriStatusOk) break;
        ble_device_list_update(app->devices, &report);
    }
}

bool ble_app_scan_start(BleApp* app, bool reset) {
    if(app->scanning) return true;
    if(!furi_hal_bt_is_scan_supported()) return false;

    if(reset) {
        ble_device_list_reset(app->devices);
        ble_scanner_view_reset(app->scanner_view);
        app->selected_device = -1;
    }
    furi_message_queue_reset(app->scan_queue);

    GapScanParams params;
    ble_settings_get_scan_params(&app->settings, &params);
    if(!furi_hal_bt_start_scan(&params, ble_app_scan_callback, app)) {
        FURI_LOG_E(TAG, "Scan start failed");
        return false;
    }
    app->scanning = true;
    app->scan_started = furi_get_tick();
    notification_message(app->notifications, &sequence_blink_start_cyan);
    return true;
}

void ble_app_scan_stop(BleApp* app) {
    // Always stop at HAL level: the callback points into this app
    furi_hal_bt_stop_scan();
    if(app->scanning) {
        notification_message(app->notifications, &sequence_blink_stop);
    }
    app->scanning = false;
    // Keep reports that already arrived
    ble_app_drain_scan_queue(app);
}

uint32_t ble_app_scan_seconds_left(BleApp* app) {
    uint32_t limit = ble_settings_get_scan_time_s(&app->settings);
    if(!limit || !app->scanning) return 0;
    uint32_t elapsed = (furi_get_tick() - app->scan_started) / furi_kernel_get_tick_frequency();
    return elapsed >= limit ? 0 : limit - elapsed;
}

void ble_app_select_device(BleApp* app, int32_t index) {
    if(index < 0 || (size_t)index >= app->devices->count) {
        app->selected_device = -1;
        return;
    }
    app->selected_device = index;
    memcpy(app->selected_address, app->devices->devices[index].address, GAP_MAC_ADDR_SIZE);
    app->selected_address_type = app->devices->devices[index].address_type;
}

const BleDevice* ble_app_get_selected_device(BleApp* app) {
    if(app->selected_device < 0) return NULL;
    // The slot may have been reused for another device: look it up by address
    int32_t index =
        ble_device_list_find(app->devices, app->selected_address, app->selected_address_type);
    if(index < 0) return NULL;
    app->selected_device = index;
    return &app->devices->devices[index];
}

static void ble_app_tick_callback(void* context) {
    BleApp* app = context;
    if(app->scanning) {
        ble_app_drain_scan_queue(app);
        if(!furi_hal_bt_is_scanning()) {
            // Stopped underneath us (profile change, radio restart)
            FURI_LOG_W(TAG, "Scan stopped externally");
            ble_app_scan_stop(app);
        } else if(ble_settings_get_scan_time_s(&app->settings) && !ble_app_scan_seconds_left(app)) {
            ble_app_scan_stop(app);
            notification_message(app->notifications, &sequence_single_vibro);
        }
    }
    scene_manager_handle_tick_event(app->scene_manager);
}

static bool ble_app_custom_event_callback(void* context, uint32_t event) {
    BleApp* app = context;
    return scene_manager_handle_custom_event(app->scene_manager, event);
}

static bool ble_app_back_event_callback(void* context) {
    BleApp* app = context;
    return scene_manager_handle_back_event(app->scene_manager);
}

static BleApp* ble_app_alloc(void) {
    BleApp* app = malloc(sizeof(BleApp));
    memset(app, 0, sizeof(BleApp));

    app->gui = furi_record_open(RECORD_GUI);
    app->notifications = furi_record_open(RECORD_NOTIFICATION);
    app->bt = furi_record_open(RECORD_BT);

    ble_settings_load(&app->settings);
    bt_get_settings(app->bt, &app->bt_settings);
    ble_beacon_config_defaults(&app->beacon);
    ble_beacon_session_init(&app->beacon_session);

    app->devices = malloc(sizeof(BleDeviceList));
    ble_device_list_reset(app->devices);
    app->scan_queue = furi_message_queue_alloc(BLE_SCAN_QUEUE_SIZE, sizeof(GapScanReport));
    app->selected_device = -1;
    app->text = furi_string_alloc();

    app->view_dispatcher = view_dispatcher_alloc();
    app->scene_manager = scene_manager_alloc(&ble_scene_handlers, app);
    view_dispatcher_set_event_callback_context(app->view_dispatcher, app);
    view_dispatcher_set_custom_event_callback(app->view_dispatcher, ble_app_custom_event_callback);
    view_dispatcher_set_navigation_event_callback(
        app->view_dispatcher, ble_app_back_event_callback);
    view_dispatcher_set_tick_event_callback(
        app->view_dispatcher, ble_app_tick_callback, BLE_APP_TICK_MS);

    app->submenu = submenu_alloc();
    view_dispatcher_add_view(app->view_dispatcher, BleViewSubmenu, submenu_get_view(app->submenu));
    app->var_item_list = variable_item_list_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, BleViewVarItemList, variable_item_list_get_view(app->var_item_list));
    app->widget = widget_alloc();
    view_dispatcher_add_view(app->view_dispatcher, BleViewWidget, widget_get_view(app->widget));
    app->text_input = text_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, BleViewTextInput, text_input_get_view(app->text_input));
    app->byte_input = byte_input_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, BleViewByteInput, byte_input_get_view(app->byte_input));
    app->dialog_ex = dialog_ex_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, BleViewDialogEx, dialog_ex_get_view(app->dialog_ex));
    app->scanner_view = ble_scanner_view_alloc();
    view_dispatcher_add_view(
        app->view_dispatcher, BleViewScanner, ble_scanner_view_get_view(app->scanner_view));

    view_dispatcher_attach_to_gui(app->view_dispatcher, app->gui, ViewDispatcherTypeFullscreen);
    return app;
}

static void ble_app_free(BleApp* app) {
    // Radio first: nothing may call back into this app after it exits
    ble_app_scan_stop(app);
    ble_beacon_session_stop(&app->beacon_session);
    notification_message(app->notifications, &sequence_blink_stop);
    ble_settings_save(&app->settings);

    view_dispatcher_remove_view(app->view_dispatcher, BleViewSubmenu);
    view_dispatcher_remove_view(app->view_dispatcher, BleViewVarItemList);
    view_dispatcher_remove_view(app->view_dispatcher, BleViewWidget);
    view_dispatcher_remove_view(app->view_dispatcher, BleViewTextInput);
    view_dispatcher_remove_view(app->view_dispatcher, BleViewByteInput);
    view_dispatcher_remove_view(app->view_dispatcher, BleViewDialogEx);
    view_dispatcher_remove_view(app->view_dispatcher, BleViewScanner);
    submenu_free(app->submenu);
    variable_item_list_free(app->var_item_list);
    widget_free(app->widget);
    text_input_free(app->text_input);
    byte_input_free(app->byte_input);
    dialog_ex_free(app->dialog_ex);
    ble_scanner_view_free(app->scanner_view);

    scene_manager_free(app->scene_manager);
    view_dispatcher_free(app->view_dispatcher);

    furi_message_queue_free(app->scan_queue);
    free(app->devices);
    furi_string_free(app->text);

    furi_record_close(RECORD_BT);
    furi_record_close(RECORD_NOTIFICATION);
    furi_record_close(RECORD_GUI);
    free(app);
}

int32_t ble_app(void* p) {
    UNUSED(p);
    BleApp* app = ble_app_alloc();
    scene_manager_next_scene(app->scene_manager, BleSceneStart);
    view_dispatcher_run(app->view_dispatcher);
    ble_app_free(app);
    return 0;
}
