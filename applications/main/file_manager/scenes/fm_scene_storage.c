#include "../fm_app_i.h"

void fm_scene_storage_on_enter(void* context) {
    FmApp* app = context;
    uint64_t total = 0;
    uint64_t free_space = 0;
    bool valid = storage_common_fs_info(app->storage, FM_ROOT, &total, &free_space) == FSE_OK;
    fm_storage_view_set_totals(app->storage_view, valid, total, free_space);
    fm_storage_view_set_items(app->storage_view, app->analysis_done ? &app->analysis : NULL);
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewStorage);
}

bool fm_scene_storage_on_event(void* context, SceneManagerEvent event) {
    FmApp* app = context;
    if(event.type == SceneManagerEventTypeCustom && event.event == FmEventAnalyze) {
        if(storage_sd_status(app->storage) == FSE_OK) {
            fm_app_start_op(app, fm_op_alloc(FmOpAnalyze));
        }
        return true;
    }
    return false;
}

void fm_scene_storage_on_exit(void* context) {
    UNUSED(context);
}
