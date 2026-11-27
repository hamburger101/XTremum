#include "../diag_app_i.h"

void diag_scene_text_on_enter(void* context) {
    DiagApp* app = context;
    text_box_reset(app->text_box);
    text_box_set_font(app->text_box, TextBoxFontText);
    text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
    text_box_set_focus(app->text_box, TextBoxFocusStart);
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewText);
}

bool diag_scene_text_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void diag_scene_text_on_exit(void* context) {
    DiagApp* app = context;
    text_box_reset(app->text_box);
}
