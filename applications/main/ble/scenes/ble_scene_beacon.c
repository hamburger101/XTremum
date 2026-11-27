#include "../ble_app_i.h"

// "BLE Spam": controlled single test beacon configuration (see helpers/ble_beacon.h)

typedef enum {
    BleBeaconItemType,
    BleBeaconItemField1,
    BleBeaconItemField2, // Only for iBeacon
} BleBeaconItem;

static void ble_scene_beacon_rebuild(BleApp* app, uint32_t selected);

static void ble_scene_beacon_type_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->beacon.type = index;
    variable_item_set_current_value_text(item, ble_beacon_type_names[index]);
    // Fields depend on the type: rebuild the list from the main thread
    view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventRefresh);
}

static void ble_scene_beacon_interval_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.beacon_interval = index;
    variable_item_set_current_value_text(item, ble_beacon_interval_names[index]);
}

static void ble_scene_beacon_power_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.beacon_power = index;
    variable_item_set_current_value_text(item, ble_beacon_power_names[index]);
}

static void ble_scene_beacon_time_changed(VariableItem* item) {
    BleApp* app = variable_item_get_context(item);
    uint8_t index = variable_item_get_current_value_index(item);
    app->settings.beacon_time = index;
    variable_item_set_current_value_text(item, ble_beacon_time_names[index]);
}

static void ble_scene_beacon_enter_callback(void* context, uint32_t index) {
    BleApp* app = context;
    // Offset so a row index can't be mistaken for another scene's event
    view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventBeaconItemBase + index);
}

static void ble_scene_beacon_hex(FuriString* out, const uint8_t* data, size_t len, size_t max) {
    furi_string_reset(out);
    for(size_t i = 0; i < len && i < max; i++) {
        furi_string_cat_printf(out, "%02X", data[i]);
    }
    if(len > max) furi_string_cat(out, "..");
}

// Number of field rows for the current type
static uint8_t ble_scene_beacon_field_count(BleApp* app) {
    return app->beacon.type == BleBeaconTypeIBeacon ? 2 : 1;
}

static void ble_scene_beacon_rebuild(BleApp* app, uint32_t selected) {
    VariableItemList* list = app->var_item_list;
    VariableItem* item;
    variable_item_list_reset(list);
    variable_item_list_set_header(list, "BLE Spam: Test Beacon");

    item = variable_item_list_add(
        list, "Type", BleBeaconTypeCount, ble_scene_beacon_type_changed, app);
    variable_item_set_current_value_index(item, app->beacon.type);
    variable_item_set_current_value_text(item, ble_beacon_type_names[app->beacon.type]);

    switch(app->beacon.type) {
    case BleBeaconTypeName:
        item = variable_item_list_add(list, "Name", 1, NULL, app);
        variable_item_set_current_value_text(item, app->beacon.name);
        break;
    case BleBeaconTypeIBeacon:
        item = variable_item_list_add(list, "UUID", 1, NULL, app);
        ble_scene_beacon_hex(app->text, app->beacon.uuid, 16, 4);
        variable_item_set_current_value_text(item, furi_string_get_cstr(app->text));
        item = variable_item_list_add(list, "Major/Minor", 1, NULL, app);
        furi_string_printf(
            app->text,
            "%u/%u",
            (app->beacon.major_minor[0] << 8) | app->beacon.major_minor[1],
            (app->beacon.major_minor[2] << 8) | app->beacon.major_minor[3]);
        variable_item_set_current_value_text(item, furi_string_get_cstr(app->text));
        break;
    case BleBeaconTypeEddystoneUrl:
        item = variable_item_list_add(list, "URL", 1, NULL, app);
        variable_item_set_current_value_text(item, app->beacon.url);
        break;
    case BleBeaconTypeManufacturer:
        item = variable_item_list_add(list, "Data", 1, NULL, app);
        ble_scene_beacon_hex(app->text, app->beacon.mfg_data, BLE_BEACON_MFG_DATA_SIZE, 4);
        variable_item_set_current_value_text(item, furi_string_get_cstr(app->text));
        break;
    default:
        break;
    }

    item = variable_item_list_add(
        list, "Interval", BLE_BEACON_INTERVAL_COUNT, ble_scene_beacon_interval_changed, app);
    variable_item_set_current_value_index(item, app->settings.beacon_interval);
    variable_item_set_current_value_text(
        item, ble_beacon_interval_names[app->settings.beacon_interval]);

    item = variable_item_list_add(
        list, "TX Power", BLE_BEACON_POWER_COUNT, ble_scene_beacon_power_changed, app);
    variable_item_set_current_value_index(item, app->settings.beacon_power);
    variable_item_set_current_value_text(item, ble_beacon_power_names[app->settings.beacon_power]);

    item = variable_item_list_add(
        list, "Auto Stop", BLE_BEACON_TIME_COUNT, ble_scene_beacon_time_changed, app);
    variable_item_set_current_value_index(item, app->settings.beacon_time);
    variable_item_set_current_value_text(item, ble_beacon_time_names[app->settings.beacon_time]);

    variable_item_list_add(list, "Start Advertising", 1, NULL, app);

    variable_item_list_set_enter_callback(list, ble_scene_beacon_enter_callback, app);
    variable_item_list_set_selected_item(list, selected);
}

void ble_scene_beacon_on_enter(void* context) {
    BleApp* app = context;
    ble_scene_beacon_rebuild(
        app, scene_manager_get_scene_state(app->scene_manager, BleSceneBeacon));
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewVarItemList);
}

bool ble_scene_beacon_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == BleCustomEventRefresh) {
        ble_scene_beacon_rebuild(app, BleBeaconItemType);
        return true;
    }

    if(event.event < BleCustomEventBeaconItemBase) return false;
    uint8_t fields = ble_scene_beacon_field_count(app);
    uint32_t index = event.event - BleCustomEventBeaconItemBase;
    uint32_t start_index = 1 + fields + 3; // Type, fields, Interval, TX Power, Auto Stop
    scene_manager_set_scene_state(app->scene_manager, BleSceneBeacon, index);

    if(index == BleBeaconItemField1 || (fields == 2 && index == BleBeaconItemField2)) {
        consumed = true;
        switch(app->beacon.type) {
        case BleBeaconTypeName:
            app->beacon_field = BleBeaconFieldName;
            scene_manager_next_scene(app->scene_manager, BleSceneBeaconText);
            break;
        case BleBeaconTypeEddystoneUrl:
            app->beacon_field = BleBeaconFieldUrl;
            scene_manager_next_scene(app->scene_manager, BleSceneBeaconText);
            break;
        case BleBeaconTypeIBeacon:
            app->beacon_field = index == BleBeaconItemField1 ? BleBeaconFieldUuid :
                                                               BleBeaconFieldMajorMinor;
            scene_manager_next_scene(app->scene_manager, BleSceneBeaconBytes);
            break;
        case BleBeaconTypeManufacturer:
            app->beacon_field = BleBeaconFieldMfgData;
            scene_manager_next_scene(app->scene_manager, BleSceneBeaconBytes);
            break;
        default:
            consumed = false;
            break;
        }
    } else if(index == start_index) {
        scene_manager_next_scene(app->scene_manager, BleSceneBeaconRun);
        consumed = true;
    }

    return consumed;
}

void ble_scene_beacon_on_exit(void* context) {
    BleApp* app = context;
    ble_settings_save(&app->settings);
    variable_item_list_reset(app->var_item_list);
}
