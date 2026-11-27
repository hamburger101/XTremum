#include "../fm_app_i.h"

void fm_scene_preview_on_enter(void* context) {
    FmApp* app = context;
    furi_check(app->target_count);
    const char* path = furi_string_get_cstr(app->targets[0]);

    bool hex = fm_app_file_preview(app, path);
    fm_app_add_recent(app, path);

    text_box_reset(app->text_box);
    text_box_set_font(app->text_box, hex ? TextBoxFontHex : TextBoxFontText);
    text_box_set_text(app->text_box, furi_string_get_cstr(app->text));
    text_box_set_focus(app->text_box, TextBoxFocusStart);
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewTextBox);
}

bool fm_scene_preview_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void fm_scene_preview_on_exit(void* context) {
    FmApp* app = context;
    text_box_reset(app->text_box);
    // The preview can be large: give the memory back
    furi_string_reset(app->text);
}
