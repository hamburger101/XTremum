#include "../diag_app_i.h"

// Backlight off for a second; any button turns it back on early
static const NotificationSequence diag_sequence_backlight_blink = {
    &message_display_backlight_off,
    &message_delay_1000,
    &message_display_backlight_on,
    NULL,
};

static void diag_scene_display_test_callback(DiagTestViewEvent event, void* context) {
    DiagApp* app = context;
    if(event == DiagTestViewEventBacklight) {
        view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventTestBacklight);
    }
}

void diag_scene_display_test_on_enter(void* context) {
    DiagApp* app = context;
    diag_test_view_set_mode(app->test, DiagTestModeDisplay);
    diag_test_view_set_callback(app->test, diag_scene_display_test_callback, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewTest);
    diag_app_timer_start(app, 250);
}

bool diag_scene_display_test_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        app->manual_current = DiagManualDisplay;
        scene_manager_next_scene(app->scene_manager, DiagSceneAsk);
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == DiagEventTick) {
        diag_test_view_tick(app->test);
        return true;
    }
    if(event.event == DiagEventTestBacklight) {
        notification_message(app->notifications, &diag_sequence_backlight_blink);
        return true;
    }
    return false;
}

void diag_scene_display_test_on_exit(void* context) {
    DiagApp* app = context;
    diag_app_timer_stop(app);
    diag_test_view_set_callback(app->test, NULL, NULL);
    notification_message(app->notifications, &sequence_display_backlight_on);
}
