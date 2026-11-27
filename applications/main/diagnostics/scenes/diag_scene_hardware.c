#include "../diag_app_i.h"

typedef enum {
    DiagHardwareSelfTest,
    DiagHardwareDisplay,
    DiagHardwareButtons,
    DiagHardwareVibro,
    DiagHardwareSpeaker,
    DiagHardwareLed,
    DiagHardwareBattery,
    DiagHardwareGpio,
} DiagHardwareItem;

static void diag_scene_hardware_callback(void* context, uint32_t index) {
    DiagApp* app = context;
    view_dispatcher_send_custom_event(app->view_dispatcher, index);
}

static void diag_scene_hardware_add_manual(
    DiagApp* app,
    const char* label,
    DiagManual manual,
    DiagHardwareItem item) {
    const char* result = app->manual[manual] == DiagManualPass ? " (passed)" :
                         app->manual[manual] == DiagManualFail ? " (FAILED)" :
                                                                 "";
    furi_string_printf(app->page_text, "%s%s", label, result);
    submenu_add_item(
        app->submenu,
        furi_string_get_cstr(app->page_text),
        item,
        diag_scene_hardware_callback,
        app);
}

void diag_scene_hardware_on_enter(void* context) {
    DiagApp* app = context;
    Submenu* submenu = app->submenu;
    submenu_reset(submenu);
    submenu_set_header(submenu, "Hardware Tests");
    submenu_add_item(
        submenu, "Self-Test (automatic)", DiagHardwareSelfTest, diag_scene_hardware_callback, app);
    diag_scene_hardware_add_manual(app, "Display", DiagManualDisplay, DiagHardwareDisplay);
    diag_scene_hardware_add_manual(app, "Buttons", DiagManualButtons, DiagHardwareButtons);
    diag_scene_hardware_add_manual(app, "Vibration", DiagManualVibro, DiagHardwareVibro);
    diag_scene_hardware_add_manual(app, "Speaker", DiagManualSpeaker, DiagHardwareSpeaker);
    diag_scene_hardware_add_manual(app, "LED & Backlight", DiagManualLed, DiagHardwareLed);
    submenu_add_item(
        submenu, "Battery & Charging", DiagHardwareBattery, diag_scene_hardware_callback, app);
    submenu_add_item(submenu, "GPIO Status", DiagHardwareGpio, diag_scene_hardware_callback, app);
    submenu_set_selected_item(
        submenu, scene_manager_get_scene_state(app->scene_manager, DiagSceneHardware));
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewSubmenu);
}

bool diag_scene_hardware_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type != SceneManagerEventTypeCustom) return false;
    if(event.event >= DiagEventTick) return true; // Stray tick from a closed screen
    scene_manager_set_scene_state(app->scene_manager, DiagSceneHardware, event.event);

    switch(event.event) {
    case DiagHardwareSelfTest:
        app->run_mode = DiagRunHardware;
        scene_manager_next_scene(app->scene_manager, DiagSceneRun);
        break;
    case DiagHardwareDisplay:
        scene_manager_next_scene(app->scene_manager, DiagSceneDisplayTest);
        break;
    case DiagHardwareButtons:
        scene_manager_next_scene(app->scene_manager, DiagSceneButtonTest);
        break;
    case DiagHardwareVibro:
    case DiagHardwareSpeaker:
    case DiagHardwareLed:
        app->manual_current = event.event == DiagHardwareVibro   ? DiagManualVibro :
                              event.event == DiagHardwareSpeaker ? DiagManualSpeaker :
                                                                   DiagManualLed;
        scene_manager_next_scene(app->scene_manager, DiagSceneAsk);
        break;
    case DiagHardwareBattery:
    case DiagHardwareGpio:
        app->page = event.event == DiagHardwareBattery ? DiagPageBattery : DiagPageGpio;
        scene_manager_next_scene(app->scene_manager, DiagScenePage);
        break;
    default:
        return false;
    }
    return true;
}

void diag_scene_hardware_on_exit(void* context) {
    DiagApp* app = context;
    submenu_reset(app->submenu);
}
