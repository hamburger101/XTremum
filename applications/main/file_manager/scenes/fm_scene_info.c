#include "../fm_app_i.h"

// Shows app->text (built by the action that opened this screen)
void fm_scene_info_on_enter(void* context) {
    FmApp* app = context;
    widget_reset(app->widget);
    widget_add_text_scroll_element(app->widget, 0, 0, 128, 64, furi_string_get_cstr(app->text));
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewWidget);
}

bool fm_scene_info_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void fm_scene_info_on_exit(void* context) {
    FmApp* app = context;
    widget_reset(app->widget);
}
