#include "../diag_app_i.h"

static void diag_scene_history_callback(void* context, uint32_t index) {
    DiagApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

void diag_scene_history_on_enter(void* context) {
    DiagApp* app = context;
    Submenu* submenu = app->submenu;
    submenu_reset(submenu);
    submenu_set_header(submenu, "Full Check History");

    diag_history_load(app);
    if(!app->history_count) {
        submenu_add_item(submenu, "No checks yet", 0, NULL, app);
    }
    char time[24];
    // Newest first
    for(size_t i = app->history_count; i > 0; i--) {
        const DiagHistoryEntry* entry = &app->history[i - 1];
        diag_format_time(entry->timestamp, time, sizeof(time));
        furi_string_printf(
            app->page_text,
            "%s  %uF %uW",
            time + 5, // Without the year
            entry->problems,
            entry->warnings);
        submenu_add_item(
            submenu, furi_string_get_cstr(app->page_text), i - 1, diag_scene_history_callback, app);
    }
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, DiagSceneHistory));
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewSubmenu);
}

bool diag_scene_history_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event >= app->history_count) return true;
    scene_manager_set_scene_state(app->scene_manager, DiagSceneHistory, event.event);

    const DiagHistoryEntry* entry = &app->history[event.event];
    char time[24], heap[16], sd[16];
    diag_format_time(entry->timestamp, time, sizeof(time));
    diag_format_size(entry->free_heap, heap, sizeof(heap));
    diag_format_size((uint64_t)entry->sd_free_kb * 1024, sd, sizeof(sd));
    furi_string_printf(
        app->text,
        "Full Check %s\n\n"
        "Problems: %u\nWarnings: %u\n\n"
        "Firmware build: %s\n"
        "Flash CRC32: %08lX\n"
        "Free RAM: %s\n"
        "SD free: %s\n",
        time,
        entry->problems,
        entry->warnings,
        entry->build,
        entry->fw_crc,
        heap,
        entry->sd_free_kb ? sd : "n/a");
    if(entry->battery || entry->health) {
        furi_string_cat_printf(
            app->text, "Battery: %u%%, health %u%%\n", entry->battery, entry->health);
    } else {
        furi_string_cat(app->text, "Battery: n/a\n");
    }
    furi_string_cat(
        app->text,
        "\nThe last 30 Full Checks are kept. Save a report from the results screen for all "
        "the details.");
    diag_app_show_text(app);
    return true;
}

void diag_scene_history_on_exit(void* context) {
    DiagApp* app = context;
    submenu_reset(app->submenu);
}
