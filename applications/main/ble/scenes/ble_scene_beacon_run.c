#include "../ble_app_i.h"

// Characters of FontSecondary that fit across the screen
#define BLE_BEACON_RUN_LINE_MAX (21)

static void
    ble_scene_beacon_run_button_callback(GuiButtonType result, InputType type, void* context) {
    BleApp* app = context;
    if(result == GuiButtonTypeCenter && type == InputTypeShort) {
        view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventStopBeacon);
    }
}

static uint32_t ble_scene_beacon_run_seconds_left(BleApp* app) {
    uint32_t limit = ble_settings_get_beacon_time_s(&app->settings);
    uint32_t elapsed = (furi_get_tick() - app->beacon_started) / furi_kernel_get_tick_frequency();
    return elapsed >= limit ? 0 : limit - elapsed;
}

static void ble_scene_beacon_run_draw(BleApp* app) {
    widget_reset(app->widget);
    widget_add_string_element(
        app->widget, 64, 0, AlignCenter, AlignTop, FontPrimary, "Advertising");

    FuriString* text = furi_string_alloc();
    ble_beacon_summary(&app->beacon, app->text);
    // Long names / URLs would run off both sides of the 128 px screen
    if(furi_string_size(app->text) > BLE_BEACON_RUN_LINE_MAX) {
        furi_string_left(app->text, BLE_BEACON_RUN_LINE_MAX - 3);
        furi_string_cat(app->text, "...");
    }
    char address[18];
    ble_beacon_session_format_address(&app->beacon_session, address, sizeof(address));
    uint32_t left = ble_scene_beacon_run_seconds_left(app);
    furi_string_printf(
        text,
        "%s\n%s\n%s, %s\nStops in %lu:%02lu",
        furi_string_get_cstr(app->text),
        address,
        ble_beacon_interval_names[app->settings.beacon_interval],
        ble_beacon_power_names[app->settings.beacon_power],
        left / 60,
        left % 60);
    widget_add_string_multiline_element(
        app->widget, 64, 12, AlignCenter, AlignTop, FontSecondary, furi_string_get_cstr(text));
    furi_string_free(text);

    widget_add_button_element(
        app->widget, GuiButtonTypeCenter, "Stop", ble_scene_beacon_run_button_callback, app);
}

static void ble_scene_beacon_run_error(BleApp* app) {
    widget_reset(app->widget);
    widget_add_string_element(
        app->widget, 64, 2, AlignCenter, AlignTop, FontPrimary, "Can't Advertise");
    widget_add_string_multiline_element(
        app->widget,
        64,
        36,
        AlignCenter,
        AlignCenter,
        FontSecondary,
        "Check the payload.\nThe radio may be busy:\ntry again later.");
}

void ble_scene_beacon_run_on_enter(void* context) {
    BleApp* app = context;

    if(ble_beacon_session_start(
           &app->beacon_session,
           &app->beacon,
           ble_settings_get_beacon_interval_ms(&app->settings),
           ble_settings_get_beacon_power(&app->settings))) {
        app->beacon_started = furi_get_tick();
        notification_message(app->notifications, &sequence_blink_start_blue);
        ble_scene_beacon_run_draw(app);
    } else {
        // Restore previous state of the extra beacon right away
        ble_beacon_session_stop(&app->beacon_session);
        ble_scene_beacon_run_error(app);
    }
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewWidget);
}

bool ble_scene_beacon_run_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeTick) {
        if(app->beacon_session.running) {
            if(ble_scene_beacon_run_seconds_left(app) == 0) {
                // Time limit reached: always stop on our own
                scene_manager_previous_scene(app->scene_manager);
            } else {
                ble_scene_beacon_run_draw(app);
            }
        }
        consumed = true;
    } else if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == BleCustomEventStopBeacon) {
            scene_manager_previous_scene(app->scene_manager);
            consumed = true;
        }
    }

    return consumed;
}

void ble_scene_beacon_run_on_exit(void* context) {
    BleApp* app = context;
    // Every way out of this scene stops the beacon
    if(app->beacon_session.running) {
        notification_message(app->notifications, &sequence_blink_stop);
    }
    ble_beacon_session_stop(&app->beacon_session);
    widget_reset(app->widget);
}
