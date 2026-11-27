#include "../ble_app_i.h"

#include <string.h>

static void ble_scene_beacon_text_callback(void* context) {
    BleApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventInputDone);
}

void ble_scene_beacon_text_on_enter(void* context) {
    BleApp* app = context;
    TextInput* text_input = app->text_input;

    size_t size;
    if(app->beacon_field == BleBeaconFieldUrl) {
        text_input_set_header_text(text_input, "Eddystone URL");
        strlcpy(app->text_buffer, app->beacon.url, sizeof(app->text_buffer));
        size = BLE_BEACON_URL_MAX + 1;
    } else {
        text_input_set_header_text(text_input, "Advertised Name");
        strlcpy(app->text_buffer, app->beacon.name, sizeof(app->text_buffer));
        size = BLE_BEACON_NAME_MAX + 1;
    }
    text_input_set_result_callback(
        text_input, ble_scene_beacon_text_callback, app, app->text_buffer, size, false);
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewTextInput);
}

bool ble_scene_beacon_text_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == BleCustomEventInputDone) {
        consumed = true;
        if(app->beacon_field == BleBeaconFieldUrl) {
            BleBeaconConfig test = app->beacon;
            strlcpy(test.url, app->text_buffer, sizeof(test.url));
            test.type = BleBeaconTypeEddystoneUrl;
            uint8_t payload[EXTRA_BEACON_MAX_DATA_SIZE];
            if(ble_beacon_build(&test, payload) == 0) {
                // Doesn't fit 17 encoded bytes or has invalid characters: keep editing
                text_input_set_header_text(app->text_input, "URL too long/invalid");
                return true;
            }
            strlcpy(app->beacon.url, app->text_buffer, sizeof(app->beacon.url));
        } else if(app->text_buffer[0]) {
            strlcpy(app->beacon.name, app->text_buffer, sizeof(app->beacon.name));
        }
        scene_manager_previous_scene(app->scene_manager);
    }

    return consumed;
}

void ble_scene_beacon_text_on_exit(void* context) {
    BleApp* app = context;
    text_input_reset(app->text_input);
}
