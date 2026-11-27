#include "../fm_app_i.h"

static const char* const fm_help_text = "\e#Browsing\n"
                                        "Up/Down: move\n"
                                        "OK: open folder /\n  preview file\n"
                                        "Back or \"..\": parent folder\n"
                                        "Hold Back: close app\n"
                                        "\e#Items\n"
                                        "Hold OK: actions (open\n  in app, info, copy,\n"
                                        "  cut, rename, delete,\n  favorites)\n"
                                        "Right: select / unselect\n"
                                        "  (bar on the left).\n"
                                        "  Actions then apply to\n  all selected items.\n"
                                        "\e#Menu (Left)\n"
                                        "Paste / move here, new\n"
                                        "folder, search, select\n"
                                        "all, favorites, recent\n"
                                        "files, storage usage,\n"
                                        "sort and hidden files.\n"
                                        "\e#Safety\n"
                                        "Nothing is overwritten:\n"
                                        "name clashes become\n"
                                        "\"name (1)\". Deleting\n"
                                        "always asks first.\n"
                                        "Cancelled copies are\n"
                                        "removed, the originals\n"
                                        "are never touched.\n";

void fm_scene_help_on_enter(void* context) {
    FmApp* app = context;
    widget_reset(app->widget);
    widget_add_text_scroll_element(app->widget, 0, 0, 128, 64, fm_help_text);
    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewWidget);
}

bool fm_scene_help_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void fm_scene_help_on_exit(void* context) {
    FmApp* app = context;
    widget_reset(app->widget);
}
