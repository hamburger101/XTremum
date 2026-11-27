#include "../fm_app_i.h"

static void fm_scene_message_callback(DialogExResult result, void* context) {
    FmApp* app = context;
    if(result == DialogExResultCenter) {
        view_dispatcher_send_custom_event(app->view_dispatcher, FmEventDialogCenter);
    }
}

void fm_scene_message_on_enter(void* context) {
    FmApp* app = context;
    DialogEx* dialog = app->dialog_ex;
    dialog_ex_set_header(
        dialog, furi_string_get_cstr(app->message_header), 64, 0, AlignCenter, AlignTop);
    dialog_ex_set_text(
        dialog, furi_string_get_cstr(app->message_text), 64, 12, AlignCenter, AlignTop);
    dialog_ex_set_center_button_text(dialog, "OK");
    dialog_ex_set_result_callback(dialog, fm_scene_message_callback);
    dialog_ex_set_context(dialog, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewDialogEx);
}

bool fm_scene_message_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == FmEventDialogCenter) {
        if(app->exit_after_message || !scene_manager_previous_scene(app->scene_manager)) {
            scene_manager_stop(app->scene_manager);
            view_dispatcher_stop(app->view_dispatcher);
        }
        return true;
    }
    return false;
}

void fm_scene_message_on_exit(void* context) {
    FmApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
