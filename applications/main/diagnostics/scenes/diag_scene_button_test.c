#include "../diag_app_i.h"

static void diag_scene_button_test_callback(DiagTestViewEvent event, void* context) {
    DiagApp* app = context;
    if(event == DiagTestViewEventExit) {
        view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventTestExit);
    } else if(event == DiagTestViewEventButtonsDone) {
        view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventTestButtonsDone);
    }
}

void diag_scene_button_test_on_enter(void* context) {
    DiagApp* app = context;
    app->manual[DiagManualButtons] = DiagManualNotRun; // Each run stands on its own
    diag_test_view_set_mode(app->test, DiagTestModeButtons);
    diag_test_view_set_callback(app->test, diag_scene_button_test_callback, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewTest);
}

bool diag_scene_button_test_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        return true; // Back is one of the buttons under test; holding it leaves
    }
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event == DiagEventTestButtonsDone) {
        app->manual[DiagManualButtons] = DiagManualPass;
        return true;
    }
    if(event.event == DiagEventTestExit) {
        if(diag_test_view_get_seen(app->test) == 0x3F) {
            app->manual[DiagManualButtons] = DiagManualPass;
            scene_manager_previous_scene(app->scene_manager);
        } else {
            // Some buttons never registered: ask whether they were pressed
            app->manual_current = DiagManualButtons;
            scene_manager_next_scene(app->scene_manager, DiagSceneAsk);
        }
        return true;
    }
    return false;
}

void diag_scene_button_test_on_exit(void* context) {
    DiagApp* app = context;
    diag_test_view_set_callback(app->test, NULL, NULL);
}
