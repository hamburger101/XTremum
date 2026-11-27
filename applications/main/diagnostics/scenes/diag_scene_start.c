#include "../diag_app_i.h"

typedef enum {
    DiagStartOverview,
    DiagStartStorage,
    DiagStartMemory,
    DiagStartSystem,
    DiagStartLogs,
    DiagStartHardware,
    DiagStartFullCheck,
    DiagStartHistory,
} DiagStartItem;

static void diag_scene_start_callback(void* context, uint32_t index) {
    DiagApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

/** Crashes saved by the desktop and what was logged while the app is open */
static void diag_scene_start_build_logs(DiagApp* app) {
    char buf[32];
    FuriString* text = app->text;
    furi_string_reset(text);

    diag_crash_log_load(app);
    furi_string_cat(text, "CRASHES (newest first)\n");
    if(storage_sd_status(app->storage) != FSE_OK) {
        furi_string_cat(text, "No SD card: the crash log is kept there.\n");
    } else if(!app->crash_count) {
        furi_string_cat(text, "None saved.\n");
    } else {
        for(size_t i = 0; i < app->crash_kept; i++) {
            const DiagCrash* crash = &app->crashes[i];
            diag_format_time(crash->timestamp, buf, sizeof(buf));
            furi_string_cat_printf(text, "%s [%s]\n %s\n", buf, crash->build, crash->message);
        }
        if(app->crash_count > app->crash_kept) {
            furi_string_cat_printf(
                text, "(%u older not shown)\n", app->crash_count - app->crash_kept);
        }
    }
    furi_string_cat(
        text,
        "Saved when the 'Flipper crashed' screen is closed, from this XTremum version on.\n\n");

    diag_log_update(app->log);
    furi_string_cat_printf(
        text,
        "LOGGED NOW: %lu errors, %lu warnings\n",
        diag_log_errors(app->log),
        diag_log_warnings(app->log));
    if(!diag_log_count(app->log)) {
        furi_string_cat(text, "None so far.\n");
    } else {
        for(size_t i = diag_log_count(app->log); i > 0; i--) {
            furi_string_cat_printf(text, "%s\n", diag_log_get(app->log, i - 1));
        }
    }
    if(diag_log_dropped(app->log)) {
        furi_string_cat_printf(
            text, "(%lu lines came too fast to keep)\n", diag_log_dropped(app->log));
    }
    furi_string_cat(
        text,
        "Only what the firmware logs while Diagnostics is open. The Flipper keeps no log "
        "file; for a full log use the CLI 'log' command in qFlipper.");
}

void diag_scene_start_on_enter(void* context) {
    DiagApp* app = context;
    Submenu* submenu = app->submenu;
    submenu_reset(submenu);
    submenu_set_header(submenu, "XTremum Diagnostics");
    submenu_add_item(
        submenu, "Device Overview", DiagStartOverview, diag_scene_start_callback, app);
    submenu_add_item(submenu, "Storage", DiagStartStorage, diag_scene_start_callback, app);
    submenu_add_item(submenu, "Memory", DiagStartMemory, diag_scene_start_callback, app);
    submenu_add_item(submenu, "System", DiagStartSystem, diag_scene_start_callback, app);
    submenu_add_item(submenu, "Logs & Crashes", DiagStartLogs, diag_scene_start_callback, app);
    submenu_add_item(submenu, "Hardware Tests", DiagStartHardware, diag_scene_start_callback, app);
    submenu_add_item(
        submenu, "Run Full Check", DiagStartFullCheck, diag_scene_start_callback, app);
    submenu_add_item(submenu, "Check History", DiagStartHistory, diag_scene_start_callback, app);
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, DiagSceneStart));
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewSubmenu);
}

bool diag_scene_start_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event >= DiagEventTick) return true; // Stray tick from a closed screen
    scene_manager_set_scene_state(app->scene_manager, DiagSceneStart, event.event);

    switch(event.event) {
    case DiagStartOverview:
    case DiagStartStorage:
    case DiagStartMemory:
    case DiagStartSystem: {
        static const DiagPage pages[] = {
            DiagPageOverview, DiagPageStorage, DiagPageMemory, DiagPageSystem};
        app->page = pages[event.event];
        scene_manager_next_scene(app->scene_manager, DiagScenePage);
        break;
    }
    case DiagStartLogs:
        diag_scene_start_build_logs(app);
        diag_app_show_text(app);
        break;
    case DiagStartHardware:
        scene_manager_next_scene(app->scene_manager, DiagSceneHardware);
        break;
    case DiagStartFullCheck:
        app->run_mode = DiagRunFull;
        scene_manager_next_scene(app->scene_manager, DiagSceneRun);
        break;
    case DiagStartHistory:
        scene_manager_next_scene(app->scene_manager, DiagSceneHistory);
        break;
    default:
        return false;
    }
    return true;
}

void diag_scene_start_on_exit(void* context) {
    DiagApp* app = context;
    submenu_reset(app->submenu);
}
