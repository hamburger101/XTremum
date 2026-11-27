#include "../diag_app_i.h"

#include <toolbox/crc32_calc.h>
#include <toolbox/version.h>

// Power I2C bus devices (lib/drivers)
#define DIAG_I2C_CHARGER (0xD6) // BQ25896
#define DIAG_I2C_GAUGE   (0xAA) // BQ27220

#define DIAG_WRITE_CHUNK  (4 * 1024)
#define DIAG_WRITE_CHUNKS (8)

/* ---- Explanations -------------------------------------------------------------------- */

static const char* const diag_help_sd_missing =
    "Apps, settings, saved signals and the main menu layout live on the SD card. "
    "Without it most apps can't load or save anything.";
static const char* const diag_fix_sd_missing =
    "Insert a microSD card (FAT32 or exFAT). If one is inserted, take it out and put it "
    "back, or use Settings > Storage > Mount SD Card. Try another card if it is still "
    "not found.";
static const char* const diag_fix_sd_error =
    "Settings > Storage > Unmount, then take the card out and put it back. If it keeps "
    "failing, back the card up on a computer and check it there. Formatting erases "
    "everything on it.";
static const char* const diag_help_sd_space =
    "Apps can't save files when the card is full. Updates need about 30 MB free.";
static const char* const diag_fix_sd_space =
    "Delete or move files you don't need with File Manager or qFlipper. File Manager > "
    "Left > Storage Usage shows what takes the space.";
static const char* const diag_help_sd_rw =
    "The card did not read or store test data correctly. Files you save may be lost or "
    "damaged.";
static const char* const diag_fix_sd_rw =
    "Back up the card on a computer now. Then check it there (Windows: chkdsk /f, "
    "macOS: Disk Utility > First Aid, Linux: fsck.vfat) or replace it.";
static const char* const diag_help_fsck =
    "The Flipper can't scan a card for lost clusters or bad sectors; there is no repair "
    "tool on the device.";
static const char* const diag_fix_fsck =
    "Put the card in a computer and run chkdsk /f (Windows), Disk Utility > First Aid "
    "(macOS) or fsck.vfat (Linux). Back it up first.";

static const char* const diag_help_gauge =
    "The battery monitor chip did not answer or reported an error. Charge level, health "
    "and temperature can't be trusted.";
static const char* const diag_fix_gauge =
    "Restart the Flipper (hold Left + Back). If it stays, charge it to 100%. An error "
    "that never goes away points to a hardware fault.";
static const char* const diag_help_charger =
    "The charging chip did not answer on its bus. The Flipper may not charge.";
static const char* const diag_fix_charger =
    "Restart the Flipper and try another USB cable and charger. If it still fails, it "
    "needs repair.";
static const char* const diag_help_health =
    "Health is the capacity the battery still holds compared with a new one, as "
    "measured by the fuel gauge. Batteries lose capacity with age and charge cycles.";
static const char* const diag_fix_health =
    "Expect a shorter battery life. The gauge needs a few full charge and discharge "
    "cycles to measure well; if it stays low, the battery can be replaced.";
static const char* const diag_help_temp =
    "Li-ion batteries should be charged between 0 and 45 C (32 to 113 F).";
static const char* const diag_fix_temp =
    "Let the Flipper cool down or warm up before charging, and keep it out of the sun. "
    "If it is hot while idle, unplug it and stop using it.";
static const char* const diag_help_low_battery =
    "The battery is nearly empty; the Flipper turns off when it runs out.";
static const char* const diag_fix_low_battery = "Charge it over USB.";
static const char* const diag_help_not_charging =
    "This is normal when the battery is full, too warm or too cold, or a charge limit "
    "is set. Otherwise the cable may only carry data, or the charger gives too little "
    "power.";
static const char* const diag_fix_not_charging =
    "Try another cable and a 5 V charger that gives at least 1 A.";

static const char* const diag_help_radio =
    "The second processor core runs Bluetooth. Without it Bluetooth, the mobile app and "
    "the BLE section don't work.";
static const char* const diag_fix_radio =
    "Restart the Flipper. If it persists, install the XTremum update package again with "
    "qFlipper; it also reinstalls the radio stack.";
static const char* const diag_help_light_stack =
    "The light radio stack can't scan for Bluetooth devices, so the BLE Scanner won't "
    "work.";
static const char* const diag_fix_light_stack =
    "Install the XTremum update package, which includes the full radio stack.";

static const char* const diag_help_ram =
    "RAM is shared by all running apps and services. When it runs out, the Flipper "
    "crashes and restarts. Measured with Diagnostics open.";
static const char* const diag_fix_ram =
    "Close background tools and reboot (hold Left + Back). Turn off heap tracing in "
    "Settings > System if it is on.";
static const char* const diag_help_fragment =
    "Free RAM is split into small pieces. Apps that need one large block may fail to "
    "start.";
static const char* const diag_fix_fragment = "Reboot the Flipper.";
static const char* const diag_help_stack =
    "A thread that runs out of stack crashes the Flipper. The number is the least "
    "stack it had left since it started.";
static const char* const diag_fix_stack =
    "Note which app was running and report it to its developer. Rebooting resets the "
    "count.";

static const char* const diag_help_clock = "Files, logs and reports get wrong dates.";
static const char* const diag_fix_clock =
    "Connect to qFlipper or the mobile app; they set the clock automatically.";
static const char* const diag_help_rtc = "The real-time clock did not advance during the test.";
static const char* const diag_fix_rtc =
    "Restart the Flipper. If it keeps happening, the clock crystal may be faulty.";
static const char* const diag_help_crash =
    "The Flipper restarted after an error. 'furi_check failed' or 'NULL pointer' usually "
    "mean a bug in the app that was running, 'out of memory' means RAM ran out. Crashes "
    "are saved from this XTremum version on.";
static const char* const diag_fix_crash =
    "Open Logs & Crashes to see when and what. If it always happens in the same app, "
    "update or remove that app. If it happens everywhere, reinstall the firmware.";
static const char* const diag_help_debug =
    "Debug mode shows developer options and keeps the debug port on, which uses a bit "
    "more battery.";
static const char* const diag_fix_debug = "Settings > System > Debug: OFF.";
static const char* const diag_help_heap_trace =
    "Every memory allocation is tracked. This makes the Flipper slower and uses more RAM.";
static const char* const diag_fix_heap_trace = "Settings > System > Heap Trace: None.";
static const char* const diag_help_log_level =
    "Detailed logging slows things down a little. It is only useful with a serial "
    "console connected.";
static const char* const diag_fix_log_level = "Settings > System > Log Level: Default.";
static const char* const diag_help_belong =
    "This firmware was built for different hardware. Some features may not work.";
static const char* const diag_fix_belong =
    "Install the XTremum update package made for your Flipper Zero (f7).";
static const char* const diag_help_logged =
    "The firmware logged errors while Diagnostics was open. Some come from the checks "
    "themselves when hardware doesn't answer.";
static const char* const diag_fix_logged = "See Logs & Crashes for the messages.";

static const char* const diag_help_fw_crc =
    "A CRC32 of the firmware in internal flash, compared with the last full check of "
    "the same build. A change means the flash content changed without an update.";
static const char* const diag_fix_fw_crc =
    "Reinstall the firmware with qFlipper or the update package. If it happens again, "
    "the flash may be failing.";
static const char* const diag_help_dirty =
    "This firmware was built from sources with uncommitted changes. That is expected for "
    "your own builds.";

static const char* const diag_help_nfc = "The NFC chip (ST25R3916) did not answer.";
static const char* const diag_fix_nfc =
    "Restart the Flipper. If NFC still doesn't work, the chip or its connection is faulty.";
static const char* const diag_help_enclave =
    "The secure enclave keeps keys used by U2F and to encrypt some saved files. Some "
    "keys are missing or invalid.";
static const char* const diag_fix_enclave =
    "U2F may need to be set up again. Factory keys can't be restored by the user; "
    "contact support if this appeared on its own.";

static const char* const diag_help_untested =
    "This part has no self-test in the firmware, or testing it here would change its "
    "state.";

typedef struct {
    const char* name;
    const char* not_run;
    const char* fail;
    const char* fix;
} DiagManualInfo;

static const DiagManualInfo diag_manual_info[DiagManualCount] = {
    {"Display",
     "Not tested: Hardware Tests > Display",
     "You saw a fault in the test patterns.",
     "Dead lines or pixels usually mean a damaged display or ribbon cable. Dim or faded "
     "areas can be the contrast: Settings > LCD and Notifications > LCD Contrast."},
    {"Buttons",
     "Not tested: Hardware Tests > Buttons",
     "Not every button was detected.",
     "Press the button firmly; dirt under the cap can stop it. A button that never "
     "registers needs repair."},
    {"Vibration",
     "Not tested: Hardware Tests > Vibration",
     "No vibration was felt.",
     "The test turns vibration on even if it is off in the settings, so the setting "
     "isn't the cause. The motor or its connection is faulty."},
    {"Speaker",
     "Not tested: Hardware Tests > Speaker",
     "No tones were heard.",
     "The test plays at 30% volume even in Stealth mode. Hold the Flipper closer; if "
     "it is still silent, the speaker is faulty."},
    {"LED & backlight",
     "Not tested: Hardware Tests > LED & Backlight",
     "The LED or the backlight didn't light up.",
     "Check Settings > LCD and Notifications > LED Brightness and Backlight. If they are "
     "up and nothing lights, it is a hardware fault."},
};

const char* diag_manual_name(DiagManual manual) {
    return manual < DiagManualCount ? diag_manual_info[manual].name : "";
}

/* ---- List ------------------------------------------------------------------------------ */

void diag_checks_reset(DiagCheckList* list) {
    for(size_t i = 0; i < list->count; i++) {
        furi_string_free(list->items[i].detail);
    }
    memset(list, 0, sizeof(DiagCheckList));
}

static DiagCheck* diag_check_add(
    DiagCheckList* list,
    DiagStatus status,
    const char* name,
    const char* meaning,
    const char* fix,
    const char* format,
    ...) __attribute__((format(printf, 6, 7)));

static DiagCheck* diag_check_add(
    DiagCheckList* list,
    DiagStatus status,
    const char* name,
    const char* meaning,
    const char* fix,
    const char* format,
    ...) {
    if(list->count >= DIAG_CHECKS_MAX) return NULL;
    DiagCheck* check = &list->items[list->count++];
    check->status = status;
    check->name = name;
    check->meaning = meaning;
    check->fix = status == DiagStatusOk ? NULL : fix;
    va_list args;
    va_start(args, format);
    check->detail = furi_string_alloc_vprintf(format, args);
    va_end(args);
    list->counts[status]++;
    return check;
}

const char* diag_status_name(DiagStatus status) {
    static const char* const names[DiagStatusCount] = {"PROBLEM", "WARNING", "NOTE", "N/A", "OK"};
    return status < DiagStatusCount ? names[status] : "?";
}

void diag_checks_sorted(const DiagCheckList* list, uint8_t* order) {
    size_t n = 0;
    for(DiagStatus status = 0; status < DiagStatusCount; status++) {
        for(size_t i = 0; i < list->count; i++) {
            if(list->items[i].status == status) order[n++] = i;
        }
    }
}

/* ---- Storage ------------------------------------------------------------------------- */

static bool diag_sd_read_test(DiagApp* app, FuriString* detail) {
    File* dir = storage_file_alloc(app->storage);
    bool ok = storage_dir_open(dir, STORAGE_EXT_PATH_PREFIX);
    uint32_t entries = 0;
    if(ok) {
        FileInfo info;
        char name[64];
        while(entries < 1000 && storage_dir_read(dir, &info, name, sizeof(name))) {
            entries++;
        }
        FS_Error error = storage_file_get_error(dir);
        if(error != FSE_OK && error != FSE_NOT_EXIST) {
            ok = false;
            furi_string_printf(detail, "Listing failed: %s", storage_error_get_desc(error));
        } else {
            furi_string_printf(detail, "Listed %lu items in the card's root", entries);
        }
    } else {
        furi_string_printf(
            detail,
            "Can't open the card: %s",
            storage_error_get_desc(storage_file_get_error(dir)));
    }
    storage_dir_close(dir);
    storage_file_free(dir);
    return ok;
}

/** Writes 32 KB to its own temp file, reads it back and removes it */
static DiagStatus
    diag_sd_write_test(DiagApp* app, FuriString* detail, uint32_t* write_kbs, uint32_t* read_kbs) {
    uint64_t total = 0, free_space = 0;
    if(storage_common_fs_info(app->storage, STORAGE_EXT_PATH_PREFIX, &total, &free_space) !=
       FSE_OK) {
        furi_string_set(detail, "Can't read free space");
        return DiagStatusProblem;
    }
    if(free_space < 256 * 1024) {
        furi_string_set(detail, "Skipped: less than 256 KB free");
        return DiagStatusUnavailable;
    }

    uint8_t* buffer = malloc(DIAG_WRITE_CHUNK);
    File* file = storage_file_alloc(app->storage);
    DiagStatus status = DiagStatusOk;
    const char* failed = NULL;
    uint32_t write_ms = 0, read_ms = 0;

    do {
        uint32_t start = furi_get_tick();
        if(!storage_file_open(file, DIAG_WRITE_TEST, FSAM_WRITE, FSOM_CREATE_ALWAYS)) {
            failed = "can't create test file";
            break;
        }
        for(size_t chunk = 0; chunk < DIAG_WRITE_CHUNKS && !failed; chunk++) {
            for(size_t i = 0; i < DIAG_WRITE_CHUNK; i++)
                buffer[i] = (uint8_t)(i * 7 + chunk * 31);
            if(storage_file_write(file, buffer, DIAG_WRITE_CHUNK) != DIAG_WRITE_CHUNK) {
                failed = "write failed";
            }
        }
        if(!storage_file_sync(file) && !failed) failed = "sync failed";
        storage_file_close(file);
        write_ms = furi_get_tick() - start;
        if(failed) break;

        start = furi_get_tick();
        if(!storage_file_open(file, DIAG_WRITE_TEST, FSAM_READ, FSOM_OPEN_EXISTING)) {
            failed = "can't reopen test file";
            break;
        }
        for(size_t chunk = 0; chunk < DIAG_WRITE_CHUNKS && !failed; chunk++) {
            if(storage_file_read(file, buffer, DIAG_WRITE_CHUNK) != DIAG_WRITE_CHUNK) {
                failed = "read back failed";
                break;
            }
            for(size_t i = 0; i < DIAG_WRITE_CHUNK; i++) {
                if(buffer[i] != (uint8_t)(i * 7 + chunk * 31)) {
                    failed = "data read back differs";
                    break;
                }
            }
        }
        storage_file_close(file);
        read_ms = furi_get_tick() - start;
    } while(false);

    // Only ever our own temp file
    storage_common_remove(app->storage, DIAG_WRITE_TEST);
    storage_file_free(file);
    free(buffer);

    uint32_t kb = DIAG_WRITE_CHUNK * DIAG_WRITE_CHUNKS / 1024;
    if(failed) {
        furi_string_printf(detail, "32 KB test: %s", failed);
        status = DiagStatusProblem;
    } else {
        *write_kbs = kb * 1000 / MAX(write_ms, 1UL);
        *read_kbs = kb * 1000 / MAX(read_ms, 1UL);
        furi_string_printf(
            detail,
            "32 KB written and verified (write %lu KB/s, read %lu KB/s)",
            *write_kbs,
            *read_kbs);
    }
    return status;
}

bool diag_storage_test(DiagApp* app, FuriString* result) {
    FuriString* detail = furi_string_alloc();
    furi_string_reset(result);
    bool ok = false;
    if(storage_sd_status(app->storage) != FSE_OK) {
        furi_string_set(result, "!No SD card to test");
    } else {
        ok = diag_sd_read_test(app, detail);
        furi_string_cat_printf(result, "%sRead test\t%s", ok ? "" : "!", ok ? "OK" : "FAILED");
        if(ok) {
            uint32_t write_kbs = 0, read_kbs = 0;
            DiagStatus status = diag_sd_write_test(app, detail, &write_kbs, &read_kbs);
            ok = status != DiagStatusProblem;
            furi_string_cat_printf(
                result,
                "\n%sWrite test\t%s",
                ok ? "" : "!",
                status == DiagStatusOk          ? "OK" :
                status == DiagStatusUnavailable ? "skipped" :
                                                  "FAILED");
            if(status == DiagStatusOk) {
                furi_string_cat_printf(
                    result, "\nWrite speed\t%lu KB/s\nRead speed\t%lu KB/s", write_kbs, read_kbs);
            } else {
                furi_string_cat_printf(result, "\n%s", furi_string_get_cstr(detail));
            }
        } else {
            furi_string_cat_printf(result, "\n%s", furi_string_get_cstr(detail));
        }
    }
    furi_string_free(detail);
    return ok;
}

static void diag_check_storage(DiagApp* app, DiagCheckList* list, bool quick) {
    FS_Error sd = storage_sd_status(app->storage);
    if(sd != FSE_OK) {
        if(sd == FSE_NOT_READY) {
            diag_check_add(
                list,
                DiagStatusProblem,
                "SD card",
                diag_help_sd_missing,
                diag_fix_sd_missing,
                "Not inserted or not mounted");
        } else {
            diag_check_add(
                list,
                DiagStatusProblem,
                "SD card",
                diag_help_sd_missing,
                diag_fix_sd_error,
                "Error: %s",
                storage_error_get_desc(sd));
        }
        if(!quick) {
            diag_check_add(
                list,
                DiagStatusUnavailable,
                "SD read/write test",
                NULL,
                NULL,
                "Not possible without a working SD card");
        }
        return;
    }

    SDInfo info;
    if(storage_sd_info(app->storage, &info) == FSE_OK) {
        char size[16];
        diag_format_size((uint64_t)info.kb_total * 1024, size, sizeof(size));
        diag_check_add(
            list,
            DiagStatusOk,
            "SD card",
            NULL,
            NULL,
            "Mounted, %s, %s",
            sd_api_get_fs_type_text(info.fs_type),
            size);

        char free_text[16];
        diag_format_size((uint64_t)info.kb_free * 1024, free_text, sizeof(free_text));
        uint32_t free_pct = info.kb_total ? (uint32_t)(info.kb_free * 100ULL / info.kb_total) : 0;
        DiagStatus status = info.kb_free < 1024 ? DiagStatusProblem :
                            free_pct < 5        ? DiagStatusWarning :
                                                  DiagStatusOk;
        diag_check_add(
            list,
            status,
            "SD free space",
            diag_help_sd_space,
            diag_fix_sd_space,
            "%s free (%lu%%)",
            free_text,
            free_pct);
    } else {
        diag_check_add(
            list,
            DiagStatusUnavailable,
            "SD card info",
            NULL,
            NULL,
            "Card mounted, but its details could not be read");
    }

    if(quick) return;

    FuriString* detail = furi_string_alloc();
    bool read_ok = diag_sd_read_test(app, detail);
    diag_check_add(
        list,
        read_ok ? DiagStatusOk : DiagStatusProblem,
        "SD read test",
        diag_help_sd_rw,
        diag_fix_sd_rw,
        "%s",
        furi_string_get_cstr(detail));
    if(read_ok) {
        uint32_t write_kbs = 0, read_kbs = 0;
        DiagStatus status = diag_sd_write_test(app, detail, &write_kbs, &read_kbs);
        diag_check_add(
            list,
            status,
            "SD write test",
            status == DiagStatusProblem ? diag_help_sd_rw : NULL,
            status == DiagStatusProblem ? diag_fix_sd_rw : NULL,
            "%s",
            furi_string_get_cstr(detail));
    }
    furi_string_free(detail);

    diag_check_add(
        list,
        DiagStatusUnavailable,
        "Full filesystem check",
        diag_help_fsck,
        diag_fix_fsck,
        "Not possible on the Flipper");
}

/* ---- Power --------------------------------------------------------------------------- */

static bool diag_i2c_ready(uint8_t address) {
    furi_hal_i2c_acquire(&furi_hal_i2c_handle_power);
    bool ready = furi_hal_i2c_is_device_ready(&furi_hal_i2c_handle_power, address, 50);
    furi_hal_i2c_release(&furi_hal_i2c_handle_power);
    return ready;
}

static void diag_check_power(DiagApp* app, DiagCheckList* list, bool quick) {
    PowerInfo power;
    power_get_info(app->power, &power);

    if(!power.gauge_is_ok) {
        diag_check_add(
            list,
            DiagStatusProblem,
            "Fuel gauge",
            diag_help_gauge,
            diag_fix_gauge,
            "Not ready: no answer or an error reported");
    } else if(!quick) {
        diag_check_add(list, DiagStatusOk, "Fuel gauge", NULL, NULL, "Responding");
    }

    if(!quick) {
        bool charger = diag_i2c_ready(DIAG_I2C_CHARGER);
        diag_check_add(
            list,
            charger ? DiagStatusOk : DiagStatusProblem,
            "Charger chip",
            diag_help_charger,
            diag_fix_charger,
            "%s",
            charger ? "Responding" : "Not responding");
        if(!power.gauge_is_ok) {
            bool gauge = diag_i2c_ready(DIAG_I2C_GAUGE);
            diag_check_add(
                list,
                DiagStatusNotice,
                "Fuel gauge bus",
                diag_help_gauge,
                diag_fix_gauge,
                "%s",
                gauge ? "Chip answers on the bus but reports an error" :
                        "Chip does not answer on the bus");
        }
    }

    if(power.is_shutdown_requested) {
        diag_check_add(
            list,
            DiagStatusProblem,
            "Battery",
            diag_help_low_battery,
            diag_fix_low_battery,
            "Critically low: the gauge asks for shutdown");
    }

    if(!power.gauge_is_ok) {
        diag_check_add(
            list,
            DiagStatusUnavailable,
            "Battery readings",
            NULL,
            NULL,
            "Not available while the fuel gauge doesn't respond");
        return;
    }

    if(!power.health) {
        diag_check_add(
            list, DiagStatusUnavailable, "Battery health", diag_help_health, NULL, "Not reported");
    } else {
        DiagStatus status = power.health < 50 ? DiagStatusProblem :
                            power.health < 70 ? DiagStatusWarning :
                                                DiagStatusOk;
        diag_check_add(
            list,
            status,
            "Battery health",
            diag_help_health,
            diag_fix_health,
            "%u%% of design capacity (%lu of %lu mAh)",
            power.health,
            power.capacity_full,
            furi_hal_power_get_battery_design_capacity());
    }

    float temp = power.temperature_gauge;
    DiagStatus temp_status = temp > 55.0f                ? DiagStatusProblem :
                             temp > 45.0f || temp < 0.0f ? DiagStatusWarning :
                                                           DiagStatusOk;
    if(!quick || temp_status != DiagStatusOk) {
        diag_check_add(
            list,
            temp_status,
            "Battery temperature",
            diag_help_temp,
            diag_fix_temp,
            "%.1f C",
            (double)temp);
    }

    if(power.charge < 10 && !power.is_charging) {
        diag_check_add(
            list,
            DiagStatusWarning,
            "Battery charge",
            diag_help_low_battery,
            diag_fix_low_battery,
            "%u%%",
            power.charge);
    } else if(!quick) {
        diag_check_add(
            list,
            DiagStatusOk,
            "Battery charge",
            NULL,
            NULL,
            "%u%%%s",
            power.charge,
            power.is_charging ? ", charging" : "");
    }

    bool usb = power.voltage_vbus > 4.0f;
    if(!quick && usb && !power.is_charging && power.charge < 90 &&
       !furi_hal_power_is_charging_done()) {
        diag_check_add(
            list,
            DiagStatusNotice,
            "Charging",
            diag_help_not_charging,
            diag_fix_not_charging,
            "USB power present (%.2f V) but not charging",
            (double)power.voltage_vbus);
    }
}

/* ---- Radio, memory, system ----------------------------------------------------------- */

static void diag_check_radio(DiagCheckList* list, bool quick) {
    bool alive = furi_hal_bt_is_alive();
    if(!alive || !quick) {
        diag_check_add(
            list,
            alive ? DiagStatusOk : DiagStatusProblem,
            "Radio core",
            diag_help_radio,
            diag_fix_radio,
            "%s",
            alive ? "Running" : "Not running");
    }
    if(quick) return;
    FuriHalBtStack stack = furi_hal_bt_get_radio_stack();
    const BleGlueC2Info* c2 = ble_glue_get_c2_info();
    if(stack == FuriHalBtStackFull) {
        diag_check_add(
            list,
            DiagStatusOk,
            "Radio stack",
            NULL,
            NULL,
            "Full stack %u.%u.%u",
            c2 ? c2->VersionMajor : 0,
            c2 ? c2->VersionMinor : 0,
            c2 ? c2->VersionSub : 0);
    } else if(stack == FuriHalBtStackLight) {
        diag_check_add(
            list,
            DiagStatusNotice,
            "Radio stack",
            diag_help_light_stack,
            diag_fix_light_stack,
            "Light stack: BLE scanning unavailable");
    } else {
        diag_check_add(
            list,
            DiagStatusWarning,
            "Radio stack",
            diag_help_radio,
            diag_fix_radio,
            "Type unknown");
    }
}

static void diag_check_memory(DiagCheckList* list, bool quick) {
    char buf[16];
    size_t free_heap = memmgr_get_free_heap();
    diag_format_size(free_heap, buf, sizeof(buf));
    DiagStatus status = free_heap < 8 * 1024  ? DiagStatusProblem :
                        free_heap < 16 * 1024 ? DiagStatusWarning :
                                                DiagStatusOk;
    if(!quick || status != DiagStatusOk) {
        diag_check_add(list, status, "Free RAM", diag_help_ram, diag_fix_ram, "%s free", buf);
    }

    size_t lowest = memmgr_get_minimum_free_heap();
    if(lowest < 4 * 1024) {
        diag_format_size(lowest, buf, sizeof(buf));
        diag_check_add(
            list,
            DiagStatusWarning,
            "Lowest free RAM",
            diag_help_ram,
            diag_fix_ram,
            "Only %s was left at one point since boot",
            buf);
    } else if(!quick) {
        diag_format_size(lowest, buf, sizeof(buf));
        diag_check_add(
            list, DiagStatusOk, "Lowest free RAM", diag_help_ram, NULL, "%s since boot", buf);
    }

    if(quick) return;

    size_t block = memmgr_heap_get_max_free_block();
    diag_format_size(block, buf, sizeof(buf));
    diag_check_add(
        list,
        free_heap > 16 * 1024 && block < 8 * 1024 ? DiagStatusWarning : DiagStatusOk,
        "Largest free block",
        diag_help_fragment,
        diag_fix_fragment,
        "%s",
        buf);

    FuriThreadList* threads = furi_thread_list_alloc();
    if(furi_thread_enumerate(threads) && furi_thread_list_size(threads)) {
        const FuriThreadListItem* lowest_item = NULL;
        for(size_t i = 0; i < furi_thread_list_size(threads); i++) {
            const FuriThreadListItem* item = furi_thread_list_get_at(threads, i);
            if(!lowest_item || item->stack_min_free < lowest_item->stack_min_free) {
                lowest_item = item;
            }
        }
        uint32_t left = lowest_item->stack_min_free;
        diag_check_add(
            list,
            left < 128 ? DiagStatusWarning :
            left < 256 ? DiagStatusNotice :
                         DiagStatusOk,
            "Thread stacks",
            diag_help_stack,
            diag_fix_stack,
            "Least left: %s, %lu of %lu bytes",
            lowest_item->name ? lowest_item->name : "?",
            lowest_item->stack_min_free,
            lowest_item->stack_size);
    } else {
        diag_check_add(
            list, DiagStatusUnavailable, "Thread stacks", NULL, NULL, "Could not list threads");
    }
    furi_thread_list_free(threads);
}

static void diag_check_system(DiagApp* app, DiagCheckList* list, DiagRunMode mode) {
    bool quick = mode == DiagRunQuick;
    char buf[32];

    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    if(now.year < 2024) {
        diag_check_add(
            list,
            DiagStatusWarning,
            "Clock",
            diag_help_clock,
            diag_fix_clock,
            "Not set (%04u-%02u-%02u)",
            now.year,
            now.month,
            now.day);
    } else if(!quick) {
        diag_format_time(furi_hal_rtc_get_timestamp(), buf, sizeof(buf));
        diag_check_add(list, DiagStatusOk, "Clock", NULL, NULL, "Set: %s", buf);
    }

    uint32_t fault = furi_hal_rtc_get_fault_data();
    if(fault) {
        diag_check_add(
            list,
            DiagStatusWarning,
            "Last crash",
            diag_help_crash,
            diag_fix_crash,
            "Not yet acknowledged: %.60s",
            (const char*)fault);
    }

    if(mode == DiagRunHardware) return;

    if(!quick) {
        diag_crash_log_load(app);
        if(storage_sd_status(app->storage) != FSE_OK) {
            diag_check_add(
                list, DiagStatusUnavailable, "Crash log", NULL, NULL, "No SD card to read it from");
        } else if(!app->crash_count) {
            diag_check_add(list, DiagStatusOk, "Crash log", NULL, NULL, "No crashes saved");
        } else {
            const DiagCrash* last = &app->crashes[0];
            uint32_t age = furi_hal_rtc_get_timestamp() - last->timestamp;
            diag_format_time(last->timestamp, buf, sizeof(buf));
            diag_check_add(
                list,
                age < 7 * 86400 ? DiagStatusWarning : DiagStatusNotice,
                "Crash log",
                diag_help_crash,
                diag_fix_crash,
                "%u saved. Last: %s, %s",
                app->crash_count,
                buf,
                last->message);
        }
    }

    if(furi_hal_rtc_is_flag_set(FuriHalRtcFlagDebug)) {
        diag_check_add(
            list, DiagStatusNotice, "Debug mode", diag_help_debug, diag_fix_debug, "On");
    }
    if(furi_hal_rtc_get_heap_track_mode() != FuriHalRtcHeapTrackModeNone) {
        diag_check_add(
            list,
            DiagStatusWarning,
            "Heap tracing",
            diag_help_heap_trace,
            diag_fix_heap_trace,
            "On");
    }
    uint8_t level = furi_hal_rtc_get_log_level();
    if(level == FuriLogLevelDebug || level == FuriLogLevelTrace) {
        diag_check_add(
            list,
            DiagStatusNotice,
            "Log level",
            diag_help_log_level,
            diag_fix_log_level,
            "%s",
            level == FuriLogLevelDebug ? "Debug" : "Trace");
    }
    if(!furi_hal_version_do_i_belong_here()) {
        diag_check_add(
            list,
            DiagStatusWarning,
            "Hardware match",
            diag_help_belong,
            diag_fix_belong,
            "Firmware target f%u, device target %u",
            version_get_target(NULL),
            furi_hal_version_get_hw_target());
    }

    if(quick) return;

    diag_log_update(app->log);
    uint32_t errors = diag_log_errors(app->log);
    diag_check_add(
        list,
        errors ? DiagStatusNotice : DiagStatusOk,
        "Logged errors",
        diag_help_logged,
        diag_fix_logged,
        "%lu errors, %lu warnings since Diagnostics opened",
        errors,
        diag_log_warnings(app->log));
}

/* ---- Hardware ------------------------------------------------------------------------ */

void diag_firmware_fingerprint(DiagApp* app) {
    // Read only: the firmware image in internal flash
    const uint8_t* start = (const uint8_t*)FLASH_BASE;
    const uint8_t* end = furi_hal_flash_get_free_start_address();
    uint32_t tick = furi_get_tick();
    app->fw_crc = crc32_calc_buffer(0, start, end - start);
    app->fw_crc_ms = furi_get_tick() - tick;
    app->fw_crc_valid = true;
}

uint32_t diag_build_id(void) {
    // The image contains the build date, so a rebuild of the same commit is another build
    const char* hash = version_get_githash(NULL);
    const char* date = version_get_builddate(NULL);
    uint8_t dirty = version_get_dirty_flag(NULL);
    uint32_t id = crc32_calc_buffer(0, hash, strlen(hash));
    id = crc32_calc_buffer(id, date, strlen(date));
    id = crc32_calc_buffer(id, &dirty, 1);
    return id ? id : 1;
}

const DiagHistoryEntry* diag_history_reference(DiagApp* app) {
    uint32_t build_id = diag_build_id();
    for(size_t i = app->history_count; i > 0; i--) {
        const DiagHistoryEntry* entry = &app->history[i - 1];
        if(entry->fw_crc && entry->build_id == build_id) return entry;
    }
    return NULL;
}

static void diag_check_firmware(DiagApp* app, DiagCheckList* list, DiagRunMode mode) {
    diag_firmware_fingerprint(app);
    const DiagHistoryEntry* reference = diag_history_reference(app);
    char buf[32];
    if(!reference) {
        diag_check_add(
            list,
            DiagStatusOk,
            "Firmware flash",
            diag_help_fw_crc,
            NULL,
            "CRC32 %08lX. First check of this build%s",
            app->fw_crc,
            mode == DiagRunFull ? ", saved as reference" :
                                  "; Run Full Check to save it as reference");
    } else if(reference->fw_crc == app->fw_crc) {
        diag_format_time(reference->timestamp, buf, sizeof(buf));
        diag_check_add(
            list,
            DiagStatusOk,
            "Firmware flash",
            diag_help_fw_crc,
            NULL,
            "CRC32 %08lX, same as on %s",
            app->fw_crc,
            buf);
    } else {
        // A modified build rebuilt on the same day keeps its name but not its content
        bool dirty = version_get_dirty_flag(NULL);
        diag_format_time(reference->timestamp, buf, sizeof(buf));
        diag_check_add(
            list,
            dirty ? DiagStatusNotice : DiagStatusProblem,
            "Firmware flash",
            diag_help_fw_crc,
            diag_fix_fw_crc,
            "CRC32 %08lX, was %08lX on %s for the same build%s",
            app->fw_crc,
            reference->fw_crc,
            buf,
            dirty ? ". Normal if you rebuilt modified sources today" : "");
    }
    if(version_get_dirty_flag(NULL)) {
        diag_check_add(
            list,
            DiagStatusNotice,
            "Modified build",
            diag_help_dirty,
            NULL,
            "Built from changed sources (%s)",
            version_get_githash(NULL));
    }
}

static void diag_check_hardware(DiagApp* app, DiagCheckList* list) {
    FuriHalNfcError nfc = furi_hal_nfc_is_hal_ready();
    if(nfc == FuriHalNfcErrorNone) {
        diag_check_add(list, DiagStatusOk, "NFC chip", NULL, NULL, "ST25R3916 responding");
    } else if(nfc == FuriHalNfcErrorBusy) {
        diag_check_add(list, DiagStatusUnavailable, "NFC chip", NULL, NULL, "In use, not tested");
    } else {
        diag_check_add(
            list, DiagStatusProblem, "NFC chip", diag_help_nfc, diag_fix_nfc, "Not responding");
    }

    // Key checks go through the radio core; without it the firmware's key loading
    // leaves its lock held, so don't even try
    if(furi_hal_bt_is_alive()) {
        uint8_t keys = 0, valid = 0;
        bool enclave = furi_hal_crypto_enclave_verify(&keys, &valid);
        diag_check_add(
            list,
            enclave ? DiagStatusOk : DiagStatusWarning,
            "Secure enclave",
            diag_help_enclave,
            diag_fix_enclave,
            "%u of %u keys valid",
            valid,
            keys);
    } else {
        diag_check_add(
            list,
            DiagStatusUnavailable,
            "Secure enclave",
            NULL,
            NULL,
            "Not checked: radio core not running");
    }

    // The RTC should count up within about a second
    uint32_t start = furi_hal_rtc_get_timestamp();
    bool ticking = false;
    for(size_t i = 0; i < 30 && !ticking; i++) {
        furi_delay_ms(50);
        ticking = furi_hal_rtc_get_timestamp() != start;
    }
    diag_check_add(
        list,
        ticking ? DiagStatusOk : DiagStatusProblem,
        "Real-time clock",
        diag_help_rtc,
        diag_fix_rtc,
        "%s",
        ticking ? "Counting" : "Did not advance in 1.5 s");

    for(DiagManual manual = 0; manual < DiagManualCount; manual++) {
        const DiagManualInfo* info = &diag_manual_info[manual];
        switch(app->manual[manual]) {
        case DiagManualPass:
            diag_check_add(list, DiagStatusOk, info->name, NULL, NULL, "Passed (your answer)");
            break;
        case DiagManualFail:
            diag_check_add(
                list, DiagStatusProblem, info->name, info->fail, info->fix, "Failed (your answer)");
            break;
        default:
            diag_check_add(
                list, DiagStatusUnavailable, info->name, NULL, NULL, "%s", info->not_run);
            break;
        }
    }

    static const struct {
        const char* name;
        const char* detail;
        const char* fix;
    } untested[] = {
        {"Sub-GHz radio",
         "Not probed: reading the chip would wake the radio",
         "Sub-GHz > Frequency Analyzer: press a remote nearby and watch the reading."},
        {"Infrared", "No self-test", "Infrared > Learn New Remote with a TV remote."},
        {"125 kHz RFID", "No self-test", "125 kHz RFID > Read with a card you know."},
        {"iButton", "No self-test", "iButton > Read with a key you know."},
        {"Battery cycle count", "Not provided by the firmware", NULL},
    };
    for(size_t i = 0; i < COUNT_OF(untested); i++) {
        diag_check_add(
            list,
            DiagStatusUnavailable,
            untested[i].name,
            diag_help_untested,
            untested[i].fix,
            "%s",
            untested[i].detail);
    }
}

/* ---- Run ----------------------------------------------------------------------------- */

void diag_checks_run(DiagApp* app, DiagCheckList* list, DiagRunMode mode) {
    diag_checks_reset(list);
    bool quick = mode == DiagRunQuick;

    diag_check_storage(app, list, quick);
    diag_check_power(app, list, quick);
    diag_check_radio(list, quick);
    if(mode != DiagRunHardware) diag_check_memory(list, quick);
    if(!quick) diag_check_firmware(app, list, mode);
    diag_check_system(app, list, mode);
    if(!quick) diag_check_hardware(app, list);
}
