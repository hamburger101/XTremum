#include "../ble_app_i.h"

static void
    ble_scene_device_info_button_callback(GuiButtonType result, InputType type, void* context) {
    BleApp* app = context;
    if(result == GuiButtonTypeCenter && type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventRefresh);
    }
}

static void ble_scene_device_info_build(BleApp* app) {
    widget_reset(app->widget);
    const BleDevice* device = ble_app_get_selected_device(app);
    if(!device) {
        widget_add_string_multiline_element(
            app->widget,
            64,
            32,
            AlignCenter,
            AlignCenter,
            FontSecondary,
            "Device no longer in list.\nRun BLE Scanner again.");
        return;
    }
    ble_device_describe(device, app->text);
    widget_add_text_scroll_element(app->widget, 0, 0, 128, 52, furi_string_get_cstr(app->text));
    // Live values (RSSI, last seen) update while the scanner is running
    widget_add_button_element(
        app->widget, GuiButtonTypeCenter, "Refresh", ble_scene_device_info_button_callback, app);
}

void ble_scene_device_info_on_enter(void* context) {
    BleApp* app = context;
    ble_scene_device_info_build(app);
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewWidget);
}

bool ble_scene_device_info_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom && event.event == BleCustomEventRefresh) {
        ble_scene_device_info_build(app);
        consumed = true;
    }

    return consumed;
}

void ble_scene_device_info_on_exit(void* context) {
    BleApp* app = context;
    widget_reset(app->widget);
}
