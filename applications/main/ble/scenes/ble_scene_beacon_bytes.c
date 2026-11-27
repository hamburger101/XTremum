#include "../ble_app_i.h"

#include <string.h>

static void ble_scene_beacon_bytes_callback(void* context) {
    BleApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventInputDone);
}

static uint8_t* ble_scene_beacon_bytes_target(BleApp* app, uint8_t* len, const char** header) {
    switch(app->beacon_field) {
    case BleBeaconFieldUuid:
        *len = sizeof(app->beacon.uuid);
        *header = "iBeacon UUID";
        return app->beacon.uuid;
    case BleBeaconFieldMajorMinor:
        *len = sizeof(app->beacon.major_minor);
        *header = "Major (2B) + Minor (2B)";
        return app->beacon.major_minor;
    case BleBeaconFieldMfgData:
    default:
        *len = sizeof(app->beacon.mfg_data);
        *header = "Data (Company 0xFFFF)";
        return app->beacon.mfg_data;
    }
}

void ble_scene_beacon_bytes_on_enter(void* context) {
    BleApp* app = context;
    uint8_t len;
    const char* header;
    uint8_t* target = ble_scene_beacon_bytes_target(app, &len, &header);
    furi_check(len <= sizeof(app->byte_buffer));
    memcpy(app->byte_buffer, target, len);

    byte_input_set_header_text(app->byte_input, header);
    byte_input_set_result_callback(
        app->byte_input, ble_scene_beacon_bytes_callback, NULL, app, app->byte_buffer, len);
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewByteInput);
}

bool ble_scene_beacon_bytes_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == BleCustomEventInputDone) {
        uint8_t len;
        const char* header;
        uint8_t* target = ble_scene_beacon_bytes_target(app, &len, &header);
        memcpy(target, app->byte_buffer, len);
        scene_manager_previous_scene(app->scene_manager);
        consumed = true;
    }

    return consumed;
}

void ble_scene_beacon_bytes_on_exit(void* context) {
    BleApp* app = context;
    byte_input_set_result_callback(app->byte_input, NULL, NULL, NULL, NULL, 0);
    byte_input_set_header_text(app->byte_input, "");
}
