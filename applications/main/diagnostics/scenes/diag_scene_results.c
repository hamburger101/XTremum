#include "../diag_app_i.h"

#define DIAG_RESULTS_SAVE    (0)
#define DIAG_RESULTS_SUMMARY (1)
#define DIAG_RESULTS_FIRST   (2)

static void diag_scene_results_callback(void* context, uint32_t index) {
    DiagApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static const char* diag_status_tag(DiagStatus status) {
    static const char* const tags[DiagStatusCount] = {"FAIL", "WARN", "NOTE", "N/A", "OK"};
    return status < DiagStatusCount ? tags[status] : "?";
}

void diag_scene_results_on_enter(void* context) {
    DiagApp* app = context;
    Submenu* submenu = app->submenu;
    const DiagCheckList* list = &app->checks;
    submenu_reset(submenu);

    furi_string_printf(
        app->page_text,
        "%u problem%s, %u warning%s",
        list->counts[DiagStatusProblem],
        list->counts[DiagStatusProblem] == 1 ? "" : "s",
        list->counts[DiagStatusWarning],
        list->counts[DiagStatusWarning] == 1 ? "" : "s");
    submenu_set_header(submenu, furi_string_get_cstr(app->page_text));

    submenu_add_item(
        submenu, "Save Report to SD", DIAG_RESULTS_SAVE, diag_scene_results_callback, app);
    submenu_add_item(
        submenu, "What the results mean", DIAG_RESULTS_SUMMARY, diag_scene_results_callback, app);

    uint8_t order[DIAG_CHECKS_MAX];
    diag_checks_sorted(list, order);
    for(size_t i = 0; i < list->count; i++) {
        const DiagCheck* check = &list->items[order[i]];
        furi_string_printf(app->page_text, "%s  %s", diag_status_tag(check->status), check->name);
        submenu_add_item(
            submenu,
            furi_string_get_cstr(app->page_text),
            DIAG_RESULTS_FIRST + i,
            diag_scene_results_callback,
            app);
    }
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, DiagSceneResults));
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewSubmenu);
}

bool diag_scene_results_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        // Not back to the spinner: that would run the checks again
        scene_manager_search_and_switch_to_previous_scene(
            app->scene_manager, app->run_mode == DiagRunFull ? DiagSceneStart : DiagSceneHardware);
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event >= DiagEventTick) return true; // Stray tick from a closed screen
    scene_manager_set_scene_state(app->scene_manager, DiagSceneResults, event.event);

    if(event.event == DIAG_RESULTS_SAVE) {
        FuriString* path = furi_string_alloc();
        if(diag_report_save(app, path)) {
            furi_string_printf(
                app->text,
                "Report saved:\n%s\n\nOpen it with qFlipper, File Manager, or on a computer. It "
                "lists every result with explanations, plus all the diagnostic pages.",
                furi_string_get_cstr(path));
        } else {
            furi_string_printf(
                app->text,
                "Could not save the report.\n\n%s\n\nCheck that an SD card is inserted and has "
                "free space.",
                storage_sd_status(app->storage) == FSE_OK ? "Writing failed." : "No SD card.");
        }
        furi_string_free(path);
        diag_app_show_text(app);
    } else if(event.event == DIAG_RESULTS_SUMMARY) {
        furi_string_set(
            app->text,
            "FAIL: a real problem was found.\n"
            "WARN: something needs attention.\n"
            "NOTE: worth knowing, not a fault.\n"
            "N/A: could not be measured, not supported, or not tested yet. This is not a "
            "fault.\n"
            "OK: checked and fine.\n\n"
            "Select any line for what was measured, what it means and what to do.\n\n"
            "Manual tests (display, buttons, vibration, speaker, LED) count once you run them "
            "in Hardware Tests.");
        diag_app_show_text(app);
    } else if(event.event >= DIAG_RESULTS_FIRST) {
        size_t index = event.event - DIAG_RESULTS_FIRST;
        uint8_t order[DIAG_CHECKS_MAX];
        diag_checks_sorted(&app->checks, order);
        if(index < app->checks.count) {
            diag_check_describe(&app->checks.items[order[index]], app->text);
            diag_app_show_text(app);
        }
    }
    return true;
}

void diag_scene_results_on_exit(void* context) {
    DiagApp* app = context;
    submenu_reset(app->submenu);
}
