#include "../ble_app_i.h"

typedef enum {
    BleSettingsIndexBluetooth,
    BleSettingsIndexScanMode,
    BleSettingsIndexScanDuty,
    BleSettingsIndexScanTime,
    BleSettingsIndexDuplicates,
    BleSettingsIndexMinRssi,
    BleSettingsIndexUnnamed,
    BleSettingsIndexSort,
    BleSettingsIndexRadioStack,
    BleSettingsIndexUnpair,
} BleSettingsIndex;

static const char* const ble_on_off[] = {"OFF", "ON"};

static void ble_scene_settings_bluetooth_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, ble_on_off[index]);
    // Same setting as Settings > Bluetooth, applied by the bt service
    app->bt_settings.enabled = index;
    bt_set_settings(app->bt, &app->bt_settings);
}

static void ble_scene_settings_scan_mode_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.active_scan = index;
    variable_item_set_current_value_text(item, index ? "Active" : "Passive");
}

static void ble_scene_settings_scan_duty_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.scan_duty = index;
    variable_item_set_current_value_text(item, ble_scan_duty_names[index]);
}

static void ble_scene_settings_scan_time_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.scan_time = index;
    variable_item_set_current_value_text(item, ble_scan_time_names[index]);
}

static void ble_scene_settings_duplicates_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.filter_duplicates = index;
    variable_item_set_current_value_text(item, ble_on_off[index]);
}

static void ble_scene_settings_min_rssi_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.min_rssi = index;
    variable_item_set_current_value_text(item, ble_min_rssi_names[index]);
}

static void ble_scene_settings_unnamed_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.hide_unnamed = !index;
    variable_item_set_current_value_text(item, index ? "Show" : "Hide");
}

static void ble_scene_settings_sort_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.sort = index;
    variable_item_set_current_value_text(item, ble_sort_names[index]);
}

static void ble_scene_settings_enter_callback(void* context, uint32_t index) {
    BleApp* app = context;
    if(index == BleSettingsIndexUnpair) {
        view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventUnpair);
    }
}

void ble_scene_settings_on_enter(void* context) {
    BleApp* app = context;
    VariableItemList* list = app->var_item_list;
    VariableItem* item;

    variable_item_list_set_header(list, "BLE Settings");

    bt_get_settings(app->bt, &app->bt_settings);
    item = variable_item_list_add(list, "Bluetooth", 2, ble_scene_settings_bluetooth_changed, app);
    variable_item_set_current_value_index(item, app->bt_settings.enabled);
    variable_item_set_current_value_text(item, ble_on_off[app->bt_settings.enabled]);

    item = variable_item_list_add(list, "Scan Mode", 2, ble_scene_settings_scan_mode_changed, app);
    variable_item_set_current_value_index(item, app->settings.active_scan);
    variable_item_set_current_value_text(item, app->settings.active_scan ? "Active" : "Passive");

    item = variable_item_list_add(
        list, "Scan Duty", BleScanDutyCount, ble_scene_settings_scan_duty_changed, app);
    variable_item_set_current_value_index(item, app->settings.scan_duty);
    variable_item_set_current_value_text(item, ble_scan_duty_names[app->settings.scan_duty]);

    item = variable_item_list_add(
        list, "Scan Time", BLE_SCAN_TIME_COUNT, ble_scene_settings_scan_time_changed, app);
    variable_item_set_current_value_index(item, app->settings.scan_time);
    variable_item_set_current_value_text(item, ble_scan_time_names[app->settings.scan_time]);

    item = variable_item_list_add(
        list, "Filter Duplicates", 2, ble_scene_settings_duplicates_changed, app);
    variable_item_set_current_value_index(item, app->settings.filter_duplicates);
    variable_item_set_current_value_text(item, ble_on_off[app->settings.filter_duplicates]);

    item = variable_item_list_add(
        list, "Min RSSI", BLE_MIN_RSSI_COUNT, ble_scene_settings_min_rssi_changed, app);
    variable_item_set_current_value_index(item, app->settings.min_rssi);
    variable_item_set_current_value_text(item, ble_min_rssi_names[app->settings.min_rssi]);

    item = variable_item_list_add(list, "Unnamed", 2, ble_scene_settings_unnamed_changed, app);
    variable_item_set_current_value_index(item, !app->settings.hide_unnamed);
    variable_item_set_current_value_text(item, app->settings.hide_unnamed ? "Hide" : "Show");

    item = variable_item_list_add(
        list, "Sort By", BleSortCount, ble_scene_settings_sort_changed, app);
    variable_item_set_current_value_index(item, app->settings.sort);
    variable_item_set_current_value_text(item, ble_sort_names[app->settings.sort]);

    // Read only: installed radio stack
    item = variable_item_list_add(list, "Radio Stack", 1, NULL, app);
    const BleGlueC2Info* c2 = ble_glue_get_c2_info();
    FuriHalBtStack stack = furi_hal_bt_get_radio_stack();
    furi_string_printf(
        app->text,
        "%s %u.%u",
        stack == FuriHalBtStackFull  ? "Full" :
        stack == FuriHalBtStackLight ? "Light" :
                                       "?",
        c2 ? c2->VersionMajor : 0,
        c2 ? c2->VersionMinor : 0);
    variable_item_set_current_value_text(item, furi_string_get_cstr(app->text));

    variable_item_list_add(list, "Unpair All Devices", 1, NULL, app);

    variable_item_list_set_enter_callback(list, ble_scene_settings_enter_callback, app);
    variable_item_list_set_selected_item(
        list, scene_manager_get_scene_state(app->scene_manager, BleSceneSettings));
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewVarItemList);
}

bool ble_scene_settings_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == BleCustomEventUnpair) {
        scene_manager_next_scene(app->scene_manager, BleSceneUnpairConfirm);
        consumed = true;
    }

    return consumed;
}

void ble_scene_settings_on_exit(void* context) {
    BleApp* app = context;
    scene_manager_set_scene_state(
        app->scene_manager,
        BleSceneSettings,
        variable_item_list_get_selected_item_index(app->var_item_list));
    ble_settings_save(&app->settings);
    variable_item_list_reset(app->var_item_list);
}
