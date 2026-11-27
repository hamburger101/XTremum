#include "../fm_app_i.h"

static const char* const fm_sort_names[FmSortCount] = {
    [FmSortName] = "Name",
    [FmSortSize] = "Size",
    [FmSortDate] = "Date",
    [FmSortType] = "Type",
};

static const char* const fm_order_names[] = {"Ascending", "Descending"};
static const char* const fm_hidden_names[] = {"Hide", "Show"};

static void fm_scene_settings_sort_changed(VariableItem* item) {
    FmApp* app = variable_item_get_context(item);
    app->settings.sort = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, fm_sort_names[app->settings.sort]);
}

static void fm_scene_settings_order_changed(VariableItem* item) {
    FmApp* app = variable_item_get_context(item);
    app->settings.sort_desc = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, fm_order_names[app->settings.sort_desc]);
}

static void fm_scene_settings_hidden_changed(VariableItem* item) {
    FmApp* app = variable_item_get_context(item);
    app->settings.show_hidden = variable_item_get_current_value_index(item);
    variable_item_set_current_value_text(item, fm_hidden_names[app->settings.show_hidden]);
}

void fm_scene_settings_on_enter(void* context) {
    FmApp* app = context;
    VariableItemList* list = app->var_item_list;
    VariableItem* item;

    // Remember what was shown so a change can be applied when leaving
    scene_manager_set_scene_state(
        app->scene_manager,
        FmSceneSettings,
        app->settings.sort | (app->settings.sort_desc << 4) | (app->settings.show_hidden << 5));

    item =
        variable_item_list_add(list, "Sort by", FmSortCount, fm_scene_settings_sort_changed, app);
    variable_item_set_current_value_index(item, app->settings.sort);
    variable_item_set_current_value_text(item, fm_sort_names[app->settings.sort]);

    item = variable_item_list_add(list, "Order", 2, fm_scene_settings_order_changed, app);
    variable_item_set_current_value_index(item, app->settings.sort_desc);
    variable_item_set_current_value_text(item, fm_order_names[app->settings.sort_desc]);

    item = variable_item_list_add(list, "Hidden Files", 2, fm_scene_settings_hidden_changed, app);
    variable_item_set_current_value_index(item, app->settings.show_hidden);
    variable_item_set_current_value_text(item, fm_hidden_names[app->settings.show_hidden]);

    view_dispatcher_switch_to_view(app->view_dispatcher, FmViewVarItemList);
}

bool fm_scene_settings_on_event(void* context, SceneManagerEvent event) {
    UNUSED(context);
    UNUSED(event);
    return false;
}

void fm_scene_settings_on_exit(void* context) {
    FmApp* app = context;
    variable_item_list_reset(app->var_item_list);

    uint32_t before = scene_manager_get_scene_state(app->scene_manager, FmSceneSettings);
    uint32_t now = app->settings.sort | (app->settings.sort_desc << 4) |
                   (app->settings.show_hidden << 5);
    if(before == now) return;

    fm_settings_save(&app->settings);
    if(app->in_results) {
        FmList* list = fm_browser_view_lock(app->browser);
        fm_list_sort(list, app->settings.sort, app->settings.sort_desc);
        fm_browser_view_unlock(app->browser);
    } else {
        // Keep the cursor on the same item after re-reading the folder
        int32_t index = fm_browser_view_get_selected(app->browser);
        if(index >= 0 && (size_t)index < app->list.count) {
            furi_string_set(app->select_after_reload, app->list.entries[index].name);
        }
    }
    app->reload = true;
}
