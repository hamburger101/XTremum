#include "../diag_app_i.h"

void diag_scene_run_on_enter(void* context) {
    DiagApp* app = context;
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewLoading);
    // Let the spinner show first; the checks run on the next event
    view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventRun);
}

bool diag_scene_run_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type == SceneManagerEventTypeBack) return true; // Wait for the checks
    if(event.type != SceneManagerEventTypeCustom || event.event != DiagEventRun) return false;

    diag_checks_run(app, &app->checks, app->run_mode);
    app->checks_valid = true;
    if(app->run_mode == DiagRunFull) diag_history_add(app);
    scene_manager_set_scene_state(app->scene_manager, DiagSceneResults, 0);
    scene_manager_next_scene(app->scene_manager, DiagSceneResults);
    return true;
}

void diag_scene_run_on_exit(void* context) {
    UNUSED(context);
}
