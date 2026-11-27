#include "../ble_app_i.h"

static void ble_scene_unpair_confirm_dialog_callback(DialogExResult result, void* context) {
    BleApp* app = context;
    if(result == DialogExResultLeft) {
        view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventDialogLeft);
    } else if(result == DialogExResultRight) {
        view_dispatcher_send_custom_event(app->view_dispatcher, BleCustomEventDialogRight);
    }
}

void ble_scene_unpair_confirm_on_enter(void* context) {
    BleApp* app = context;
    DialogEx* dialog = app->dialog_ex;

    dialog_ex_set_header(dialog, "Unpair All Devices?", 64, 3, AlignCenter, AlignTop);
    dialog_ex_set_text(
        dialog, "All previously paired\ndevices will be removed", 64, 22, AlignCenter, AlignTop);
    dialog_ex_set_left_button_text(dialog, "Cancel");
    dialog_ex_set_right_button_text(dialog, "Unpair");
    dialog_ex_set_context(dialog, app);
    dialog_ex_set_result_callback(dialog, ble_scene_unpair_confirm_dialog_callback);
    view_dispatcher_switch_to_view(app->view_dispatcher, BleViewDialogEx);
}

bool ble_scene_unpair_confirm_on_event(void* context, SceneManagerEvent event) {
    BleApp* app = context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        if(event.event == BleCustomEventDialogRight) {
            // Mirrors Settings > Bluetooth > Unpair All Devices
            // (bt_settings_scene_forget_dev_confirm.c), keep both in sync
            bt_keys_storage_set_default_path(app->bt);
            bt_forget_bonded_devices(app->bt);
            const char* keys_paths[] = {
                EXT_PATH("apps_data/bad_kb/.bt_hid.keys"),
                EXT_PATH("apps_data/hid_ble/.bt_hid.keys"),
                EXT_PATH("apps_data/air_mouse/.bt_hid.keys"),
                EXT_PATH("apps_data/vgm_air_mouse/.bt_hid.keys"),
                EXT_PATH("apps_data/pc_monitor/.bt_serial.keys"),
                EXT_PATH("apps_data/totp/.bt_hid_00.keys"),
            };
            Storage* storage = furi_record_open(RECORD_STORAGE);
            for(size_t i = 0; i < COUNT_OF(keys_paths); i++) {
                storage_simply_remove(storage, keys_paths[i]);
            }
            furi_record_close(RECORD_STORAGE);
            notification_message(app->notifications, &sequence_success);
        }
        scene_manager_previous_scene(app->scene_manager);
        consumed = true;
    }

    return consumed;
}

void ble_scene_unpair_confirm_on_exit(void* context) {
    BleApp* app = context;
    dialog_ex_reset(app->dialog_ex);
}
