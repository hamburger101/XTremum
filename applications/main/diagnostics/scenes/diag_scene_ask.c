#include "../diag_app_i.h"

// Safe defaults: short, and the speaker at 30% (forced, so Stealth mode doesn't hide it)
static const NotificationMessage diag_message_volume_30 = {
    .type = NotificationMessageTypeForceSpeakerVolumeSetting,
    .data.forced_settings.speaker_volume = 0.3f,
};

static const NotificationSequence diag_sequence_vibro = {
    &message_force_vibro_setting_on,
    &message_vibro_on,
    &message_delay_500,
    &message_vibro_off,
    NULL,
};

static const NotificationSequence diag_sequence_speaker = {
    &diag_message_volume_30,
    &message_note_c5,
    &message_delay_250,
    &message_note_e5,
    &message_delay_250,
    &message_note_g5,
    &message_delay_250,
    &message_sound_off,
    NULL,
};

static const NotificationSequence diag_sequence_led = {
    &message_red_255,
    &message_delay_500,
    &message_red_0,
    &message_green_255,
    &message_delay_500,
    &message_green_0,
    &message_blue_255,
    &message_delay_500,
    &message_blue_0,
    &message_display_backlight_off,
    &message_delay_500,
    &message_display_backlight_on,
    NULL,
};

typedef struct {
    const char* header;
    const char* question;
    const NotificationSequence* sequence;
} DiagAsk;

static const DiagAsk diag_asks[DiagManualCount] = {
    [DiagManualDisplay] =
        {"Display Test",
         "Did every pattern look\nright? No dead lines,\nspots or dim areas?",
         NULL},
    [DiagManualButtons] =
        {"Buttons Test", "Some buttons were not\ndetected. Did you press\nall of them?", NULL},
    [DiagManualVibro] =
        {"Vibration Test", "Vibrating for 0.5 s.\nDid you feel it?", &diag_sequence_vibro},
    [DiagManualSpeaker] =
        {"Speaker Test",
         "Playing 3 short tones\nat 30% volume.\nDid you hear them?",
         &diag_sequence_speaker},
    [DiagManualLed] =
        {"LED Test",
         "LED: red, green, blue,\nthen the screen blinks.\nDid you see all of it?",
         &diag_sequence_led},
};

static void diag_scene_ask_callback(DialogExResult result, void* context) {
    DiagApp* app = context;
    if(result == DialogExResultLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventDialogLeft);
    } else if(result == DialogExResultCenter) {
        view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventDialogCenter);
    } else if(result == DialogExResultRight) {
        view_dispatcher_send_custom_event(app->view_dispatcher, DiagEventDialogRight);
    }
}

static void diag_scene_ask_run(DiagApp* app) {
    const DiagAsk* ask = &diag_asks[app->manual_current];
    if(ask->sequence) notification_message(app->notifications, ask->sequence);
    app->ask_tick = furi_get_tick();
}

static void diag_scene_ask_done(DiagApp* app) {
    scene_manager_search_and_switch_to_previous_scene(app->scene_manager, DiagSceneHardware);
}

void diag_scene_ask_on_enter(void* context) {
    DiagApp* app = context;
    const DiagAsk* ask = &diag_asks[app->manual_current];
    DialogEx* dialog = app->dialog;
    dialog_ex_reset(dialog);
    dialog_ex_set_header(dialog, ask->header, 64, 0, AlignCenter, AlignTop);
    dialog_ex_set_text(dialog, ask->question, 64, 32, AlignCenter, AlignCenter);
    dialog_ex_set_left_button_text(dialog, "No");
    dialog_ex_set_right_button_text(dialog, "Yes");
    if(ask->sequence) dialog_ex_set_center_button_text(dialog, "Again");
    dialog_ex_set_context(dialog, app);
    dialog_ex_set_result_callback(dialog, diag_scene_ask_callback);
    view_dispatcher_switch_to_view(app->view_dispatcher, DiagViewDialog);
    diag_scene_ask_run(app);
}

bool diag_scene_ask_on_event(void* context, SceneManagerEvent event) {
    DiagApp* app = context;
    if(event.type == SceneManagerEventTypeBack) {
        diag_scene_ask_done(app); // Skip: nothing recorded
        return true;
    }
    if(event.type != SceneManagerEventTypeCustom) return false;

    DiagManual manual = app->manual_current;
    switch(event.event) {
    case DiagEventDialogCenter:
        // Don't queue another run while one is still playing (the LED one takes ~2 s)
        if(furi_get_tick() - app->ask_tick > furi_ms_to_ticks(2500)) diag_scene_ask_run(app);
        return true;
    case DiagEventDialogRight:
        // Buttons: "yes, I pressed them all" means some didn't register
        app->manual[manual] = manual == DiagManualButtons ? DiagManualFail : DiagManualPass;
        diag_scene_ask_done(app);
        return true;
    case DiagEventDialogLeft:
        if(manual != DiagManualButtons) app->manual[manual] = DiagManualFail;
        diag_scene_ask_done(app);
        return true;
    default:
        return false;
    }
}

void diag_scene_ask_on_exit(void* context) {
    DiagApp* app = context;
    dialog_ex_reset(app->dialog);
    // Leave nothing running
    notification_message(app->notifications, &sequence_reset_vibro);
    notification_message(app->notifications, &sequence_reset_sound);
    notification_message(app->notifications, &sequence_reset_rgb);
}
