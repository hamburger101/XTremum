#include <furi_hal.h>
#include <storage/storage.h>
#include <toolbox/version.h>

#include "../desktop_i.h"

#define DesktopFaultEventExit 0x00FF00FF

// XTremum: the RTC only holds the last crash message and it is cleared below, so keep a
// record on the SD card for the Diagnostics app. One line per crash:
// <unix time the crash screen was closed>\t<firmware git hash>\t<message>
#define DESKTOP_CRASH_LOG_PATH EXT_PATH(".int/crash_log.txt")
#define DESKTOP_CRASH_LOG_MAX  (4 * 1024)

static void desktop_scene_fault_save(const char* message) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    File* file = storage_file_alloc(storage);
    if(storage_file_open(file, DESKTOP_CRASH_LOG_PATH, FSAM_WRITE, FSOM_OPEN_APPEND)) {
        if(storage_file_size(file) > DESKTOP_CRASH_LOG_MAX) {
            // Start a new log rather than let it grow forever
            storage_file_close(file);
            storage_file_open(file, DESKTOP_CRASH_LOG_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
        }
        FuriString* line = furi_string_alloc_printf(
            "%lu\t%s\t%.80s", furi_hal_rtc_get_timestamp(), version_get_githash(NULL), message);
        // One line per crash: no tabs or line breaks from the message itself
        size_t start = furi_string_size(line) - strnlen(message, 80);
        for(size_t i = start; i < furi_string_size(line); i++) {
            if((uint8_t)furi_string_get_char(line, i) < ' ') furi_string_set_char(line, i, ' ');
        }
        furi_string_cat_str(line, "\n");
        storage_file_write(file, furi_string_get_cstr(line), furi_string_size(line));
        furi_string_free(line);
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_record_close(RECORD_STORAGE);
}

void desktop_scene_fault_callback(void* context) {
    Desktop* desktop = (Desktop*)context;
    view_dispatcher_send_custom_event(desktop->view_dispatcher, DesktopFaultEventExit);
}

void desktop_scene_fault_on_enter(void* context) {
    Desktop* desktop = (Desktop*)context;

    Popup* popup = desktop->popup;
    popup_set_context(popup, desktop);
    popup_set_header(
        popup,
        "Flipper crashed\n and was rebooted",
        64,
        14 + STATUS_BAR_Y_SHIFT,
        AlignCenter,
        AlignCenter);

    char* message = (char*)furi_hal_rtc_get_fault_data();
    popup_set_text(popup, message, 64, 37 + STATUS_BAR_Y_SHIFT, AlignCenter, AlignCenter);
    popup_set_callback(popup, desktop_scene_fault_callback);

    view_dispatcher_switch_to_view(desktop->view_dispatcher, DesktopViewIdPopup);
}

bool desktop_scene_fault_on_event(void* context, SceneManagerEvent event) {
    Desktop* desktop = (Desktop*)context;
    bool consumed = false;

    if(event.type == SceneManagerEventTypeCustom) {
        switch(event.event) {
        case DesktopFaultEventExit:
            scene_manager_previous_scene(desktop->scene_manager);
            consumed = true;
            break;
        default:
            break;
        }
    }

    return consumed;
}

void desktop_scene_fault_on_exit(void* context) {
    Desktop* desktop = (Desktop*)context;
    furi_assert(desktop);

    Popup* popup = desktop->popup;
    popup_reset(popup);

    const char* message = (const char*)furi_hal_rtc_get_fault_data();
    if(message) desktop_scene_fault_save(message);
    furi_hal_rtc_set_fault_data(0);
}
