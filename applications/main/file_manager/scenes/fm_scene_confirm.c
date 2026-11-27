#include "../fm_app_i.h"

static void fm_scene_confirm_callback(DialogExResult result, void* context) {
    FmApp* app = context;
    if(result == DialogExResultLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, FmEventDialogLeft);
    } else if(result == DialogExResultRight) {
        view_dispatcher_send_custom_event(app->view_dispatcher, FmEventDialogRight);
    }
}

void fm_scene_confirm_on_enter(void* context) {
    FmApp* app = context;
    DialogEx* dialog = app->dialog_ex;

    bool any_dir = false;
    for(size_t i = 0; i < app->target_count && !any_dir; i++) {
        any_dir = storage_dir_exists(app->storage, furi_string_get_cstr(app->targets[i]));
    }
    if(app->target_count == 1) {
        furi_string_set(app->text, fm_path_basename(furi_string_get_cstr(app->targets[0])));
        if(furi_string_size(app->text) > 20) {
            furi_string_left(app->text, 18);
            furi_string_cat(app->text, "..");
        }
    } else {
        furi_string_printf(app->text, "%u items", app->target_count);
    }
    furi_string_cat(
        app->text,
        any_dir ? "\nand everything inside.\nThis can't be undone." : "\nThis can't be undone.");

    dialog_ex_set_header(dialog, "Delete?", 64, 0, AlignCenter, AlignTop);
    dialog_ex_set_text(dialog, furi_string_get_cstr(app->text), 64, 12, AlignCenter, AlignTop);
    dialog_ex_set_left_button_text(dialog, "Cancel");
    dialog_ex_set_right_button_text(dialog, "Delete");
    dialog_ex_set_result_callback(dialog, fm_scene_confirm_callback);
    dialog_ex_set_context(dialog, app);
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewDialogEx);
}

bool fm_scene_confirm_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;

    if(event.event == FmEventDialogLeft) {
        scene_manager_previous_scene(app->scene_manager);
        return true;
    }
    if(event.event == FmEventDialogRight) {
        FmOp* op = fm_op_alloc(FmOpDelete);
        for(size_t i = 0; i < app->target_count; i++) {
            fm_op_add_source(op, furi_string_get_cstr(app->targets[i]));
        }
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, app->in_results ? FmSceneResults : FmSceneBrowser);
        fm_app_start_op(app, op);
        return true;
    }
    return false;
}

void fm_scene_confirm_on_exit(void* context) {
    FmApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
