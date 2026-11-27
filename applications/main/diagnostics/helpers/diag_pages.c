#include "../diag_app_i.h"

#include <datetime/datetime.h>
#include <locale/locale.h>
#include <toolbox/version.h>

/* ---- Formatting ----------------------------------------------------------------------- */

void diag_format_size(uint64_t bytes, char* out, size_t out_size) {
    if(bytes < 1024) {
        snprintf(out, out_size, "%lu B", (uint32_t)bytes);
    } else if(bytes < 1024 * 1024) {
        snprintf(out, out_size, "%.1f KB", (double)bytes / (double)1024);
    } else if(bytes < 1024ULL * 1024 * 1024) {
        snprintf(out, out_size, "%.1f MB", (double)bytes / (double)(1024 * 1024));
    } else {
        snprintf(out, out_size, "%.2f GB", (double)bytes / (double)(1024ULL * 1024 * 1024));
    }
}

void diag_format_time(uint32_t timestamp, char* out, size_t out_size) {
    DateTime datetime;
    datetime_timestamp_to_datetime(timestamp, &datetime);
    snprintf(
        out,
        out_size,
        "%04u-%02u-%02u %02u:%02u",
        datetime.year,
        datetime.month,
        datetime.day,
        datetime.hour,
        datetime.minute);
}

void diag_format_uptime(char* out, size_t out_size) {
    uint32_t seconds = furi_get_tick() / furi_kernel_get_tick_frequency();
    uint32_t days = seconds / 86400;
    seconds %= 86400;
    if(days) {
        snprintf(
            out,
            out_size,
            "%lud %02lu:%02lu:%02lu",
            days,
            seconds / 3600,
            (seconds / 60) % 60,
            seconds % 60);
    } else {
        snprintf(
            out, out_size, "%02lu:%02lu:%02lu", seconds / 3600, (seconds / 60) % 60, seconds % 60);
    }
}

static void diag_format_temperature(float celsius, char* out, size_t out_size) {
    if(locale_get_measurement_unit() == LocaleMeasurementUnitsImperial) {
        snprintf(out, out_size, "%.1f F", (double)locale_celsius_to_fahrenheit(celsius));
    } else {
        snprintf(out, out_size, "%.1f C", (double)celsius);
    }
}

static void diag_line(FuriString* out, const char* label, const char* format, ...)
    __attribute__((format(printf, 3, 4)));

static void diag_line(FuriString* out, const char* label, const char* format, ...) {
    if(!furi_string_empty(out)) furi_string_cat(out, "\n");
    furi_string_cat(out, label);
    furi_string_cat(out, "\t");
    va_list args;
    va_start(args, format);
    FuriString* value = furi_string_alloc_vprintf(format, args);
    va_end(args);
    furi_string_cat(out, value);
    furi_string_free(value);
}

static void diag_raw(FuriString* out, const char* text) {
    if(!furi_string_empty(out)) furi_string_cat(out, "\n");
    furi_string_cat(out, text);
}

static void diag_section(FuriString* out, const char* name) {
    if(!furi_string_empty(out)) furi_string_cat(out, "\n");
    furi_string_cat_printf(out, "#%s", name);
}

static void diag_bar(FuriString* out, uint32_t percent) {
    if(!furi_string_empty(out)) furi_string_cat(out, "\n");
    furi_string_cat_printf(out, "%%%lu", MIN(percent, 100UL));
}

static const char* diag_radio_stack_name(void) {
    switch(furi_hal_bt_get_radio_stack()) {
    case FuriHalBtStackFull:
        return "Full";
    case FuriHalBtStackLight:
        return "Light";
    default:
        return "Unknown";
    }
}

/* ---- Pages ---------------------------------------------------------------------------- */

const char* diag_page_title(DiagPage page) {
    static const char* const titles[DiagPageCount] = {
        "Device Overview",
        "Storage",
        "Memory",
        "System",
        "Battery & Charging",
        "GPIO (read only)",
    };
    return page < DiagPageCount ? titles[page] : "";
}

uint32_t diag_page_refresh(DiagPage page) {
    switch(page) {
    case DiagPageOverview:
    case DiagPageMemory:
    case DiagPageBattery:
        return 1000;
    case DiagPageGpio:
        return 500;
    default:
        return 0;
    }
}

const char* diag_page_ok_hint(DiagPage page) {
    switch(page) {
    case DiagPageStorage:
        return "OK: test";
    case DiagPageSystem:
        return "OK: verify";
    default:
        return NULL;
    }
}

static void diag_page_overview(DiagApp* app, FuriString* out) {
    char buf[32];

    diag_section(out, "Status");
    DiagCheckList* quick = malloc(sizeof(DiagCheckList));
    memset(quick, 0, sizeof(DiagCheckList));
    diag_checks_run(app, quick, DiagRunQuick);
    size_t problems = quick->counts[DiagStatusProblem];
    size_t warnings = quick->counts[DiagStatusWarning];
    if(!problems && !warnings) {
        diag_line(out, "Status", "OK");
    } else {
        diag_raw(out, "!Issues found:");
        for(size_t i = 0; i < quick->count; i++) {
            const DiagCheck* check = &quick->items[i];
            if(check->status != DiagStatusProblem && check->status != DiagStatusWarning) continue;
            diag_line(
                out, check->name, "%s", check->status == DiagStatusProblem ? "PROBLEM" : "Warning");
        }
        diag_raw(out, "Run Full Check for details");
    }
    diag_checks_reset(quick);
    free(quick);

    diag_format_uptime(buf, sizeof(buf));
    diag_line(out, "Uptime", "%s", buf);
    diag_format_time(furi_hal_rtc_get_timestamp(), buf, sizeof(buf));
    diag_line(out, "Clock", "%s", buf);

    PowerInfo power;
    power_get_info(app->power, &power);
    if(power.gauge_is_ok) {
        diag_line(out, "Battery", "%u%%%s", power.charge, power.is_charging ? ", charging" : "");
        if(power.health) {
            diag_line(out, "Battery health", "%u%%", power.health);
        } else {
            diag_line(out, "Battery health", "not reported");
        }
    } else {
        diag_line(out, "Battery", "gauge not responding");
    }
    diag_format_size(memmgr_get_free_heap(), buf, sizeof(buf));
    diag_line(out, "Free RAM", "%s", buf);

    FS_Error sd = storage_sd_status(app->storage);
    if(sd == FSE_OK) {
        uint64_t total = 0, free_space = 0;
        if(storage_common_fs_info(app->storage, STORAGE_EXT_PATH_PREFIX, &total, &free_space) ==
           FSE_OK) {
            diag_format_size(free_space, buf, sizeof(buf));
            diag_line(out, "SD card", "%s free", buf);
        } else {
            diag_line(out, "SD card", "mounted");
        }
    } else {
        diag_line(out, "SD card", "%s", sd == FSE_NOT_READY ? "not inserted" : "error");
    }
    diag_line(
        out,
        "Radio core",
        "%s, %s stack",
        furi_hal_bt_is_alive() ? "running" : "stopped",
        diag_radio_stack_name());
    diag_line(out, "Bluetooth", "%s", furi_hal_bt_is_active() ? "active" : "idle");
    diag_line(out, "USB power", "%s", power.voltage_vbus > 4.0f ? "connected" : "no");

    diag_section(out, "Firmware");
    diag_line(out, "Name", "%s", version_get_firmware_origin(NULL));
    diag_line(out, "Version", "%s", version_get_version(NULL));
    diag_line(out, "Built", "%s", version_get_builddate(NULL));
    diag_line(
        out,
        "Commit",
        "%s%s",
        version_get_githash(NULL),
        version_get_dirty_flag(NULL) ? " (modified)" : "");
    diag_line(out, "Branch", "%s", version_get_gitbranch(NULL));

    diag_section(out, "Hardware");
    diag_line(out, "Model", "%s", furi_hal_version_get_model_name());
    const char* name = furi_hal_version_get_name_ptr();
    diag_line(out, "Name", "%s", name ? name : "(not set)");
    diag_line(
        out,
        "HW version",
        "%u (target %u)",
        furi_hal_version_get_hw_version(),
        furi_hal_version_get_hw_target());
    diag_line(
        out,
        "Body / connect",
        "%u / %u",
        furi_hal_version_get_hw_body(),
        furi_hal_version_get_hw_connect());
    diag_line(out, "Region", "%s", furi_hal_version_get_hw_region_name());
    uint8_t display = furi_hal_version_get_hw_display();
    diag_line(
        out,
        "Display",
        "%s",
        display == FuriHalVersionDisplayErc ? "ERC" :
        display == FuriHalVersionDisplayMgg ? "MGG" :
                                              "unknown");
    uint8_t color = furi_hal_version_get_hw_color();
    diag_line(
        out,
        "Color",
        "%s",
        color == FuriHalVersionColorBlack       ? "black" :
        color == FuriHalVersionColorWhite       ? "white" :
        color == FuriHalVersionColorTransparent ? "transparent" :
                                                  "unknown");
    uint32_t made = furi_hal_version_get_hw_timestamp();
    if(made) {
        DateTime datetime;
        datetime_timestamp_to_datetime(made, &datetime);
        diag_line(out, "Made", "%04u-%02u-%02u", datetime.year, datetime.month, datetime.day);
    } else {
        diag_line(out, "Made", "not recorded");
    }
    const uint8_t* mac = furi_hal_version_get_ble_mac();
    diag_line(
        out,
        "BLE MAC",
        "%02X:%02X:%02X:%02X:%02X:%02X",
        mac[5],
        mac[4],
        mac[3],
        mac[2],
        mac[1],
        mac[0]);
}

static void diag_page_storage(DiagApp* app, FuriString* out) {
    char buf[32];
    diag_section(out, "SD card");
    FS_Error sd = storage_sd_status(app->storage);
    if(sd != FSE_OK) {
        diag_raw(out, sd == FSE_NOT_READY ? "!Not inserted or not mounted" : "!SD card error");
        diag_line(out, "Status", "%s", storage_error_get_desc(sd));
        return;
    }
    SDInfo info;
    FS_Error error = storage_sd_info(app->storage, &info);
    if(error != FSE_OK) {
        diag_line(out, "Status", "mounted");
        diag_line(out, "Card info", "unavailable (%s)", storage_error_get_desc(error));
    } else {
        uint64_t total = (uint64_t)info.kb_total * 1024;
        uint64_t free_space = (uint64_t)info.kb_free * 1024;
        uint32_t used_pct =
            info.kb_total ? 100 - (uint32_t)(info.kb_free * 100ULL / info.kb_total) : 0;
        diag_line(out, "Status", "mounted");
        diag_line(out, "Filesystem", "%s", sd_api_get_fs_type_text(info.fs_type));
        diag_line(out, "Label", "%s", info.label[0] ? info.label : "(none)");
        diag_format_size(total, buf, sizeof(buf));
        diag_line(out, "Size", "%s", buf);
        diag_format_size(total - free_space, buf, sizeof(buf));
        diag_line(out, "Used", "%s (%lu%%)", buf, used_pct);
        diag_bar(out, used_pct);
        diag_format_size(free_space, buf, sizeof(buf));
        diag_line(out, "Free", "%s", buf);
        diag_format_size((uint64_t)info.cluster_size * info.sector_size, buf, sizeof(buf));
        diag_line(out, "Cluster", "%s", buf);
        diag_line(out, "Sector", "%u B", info.sector_size);

        diag_section(out, "Card");
        diag_line(out, "Maker ID", "0x%02X", info.manufacturer_id);
        diag_line(out, "OEM ID", "%.2s", info.oem_id);
        diag_line(out, "Product", "%.5s", info.product_name);
        diag_line(
            out, "Revision", "%u.%u", info.product_revision_major, info.product_revision_minor);
        diag_line(out, "Serial", "%08lX", info.product_serial_number);
        diag_line(out, "Made", "%02u/%04u", info.manufacturing_month, info.manufacturing_year);
    }

    diag_section(out, "Health");
    if(furi_string_empty(app->storage_test)) {
        diag_raw(out, "Press OK for a read/write test");
        diag_raw(out, "(uses its own temp file)");
    } else {
        diag_raw(out, furi_string_get_cstr(app->storage_test));
    }
    diag_line(out, "Full FS check", "computer only");
}

static void diag_page_memory(DiagApp* app, FuriString* out) {
    UNUSED(app);
    char buf[32];
    size_t total = memmgr_get_total_heap();
    size_t free_heap = memmgr_get_free_heap();
    size_t used = total > free_heap ? total - free_heap : 0;
    uint32_t used_pct = total ? (uint32_t)((uint64_t)used * 100 / total) : 0;

    if(free_heap < 16 * 1024) diag_raw(out, "!Low memory");

    diag_section(out, "Heap (RAM)");
    diag_format_size(total, buf, sizeof(buf));
    diag_line(out, "Total", "%s", buf);
    diag_format_size(used, buf, sizeof(buf));
    diag_line(out, "Used", "%s (%lu%%)", buf, used_pct);
    diag_bar(out, used_pct);
    diag_format_size(free_heap, buf, sizeof(buf));
    diag_line(out, "Free", "%s", buf);
    diag_format_size(memmgr_get_minimum_free_heap(), buf, sizeof(buf));
    diag_line(out, "Lowest since boot", "%s", buf);
    diag_format_size(memmgr_heap_get_max_free_block(), buf, sizeof(buf));
    diag_line(out, "Largest block", "%s", buf);

    diag_section(out, "Used RAM while open");
    diag_raw(out, "~\n\x01\n\x01");

    FuriThreadList* threads = furi_thread_list_alloc();
    if(furi_thread_enumerate(threads)) {
        size_t count = furi_thread_list_size(threads);
        furi_string_cat_printf(out, "\n#Threads: %u (stack left)", count);
        for(size_t i = 0; i < count; i++) {
            const FuriThreadListItem* item = furi_thread_list_get_at(threads, i);
            const char* name = item->name ? item->name : "?";
            bool low = item->stack_min_free < 256;
            furi_string_cat_printf(
                out,
                "\n%s%s\t%lu/%lu B",
                low ? "!" : "",
                name,
                item->stack_min_free,
                item->stack_size);
        }
    } else {
        diag_line(out, "Threads", "unavailable");
    }
    furi_thread_list_free(threads);
}

void diag_page_memory_sample(DiagApp* app) {
    size_t total = memmgr_get_total_heap();
    size_t free_heap = memmgr_get_free_heap();
    uint8_t used = total ? (uint8_t)(((uint64_t)(total - free_heap) * 100) / total) : 0;
    if(app->mem_count == DIAG_GRAPH_SAMPLES) {
        memmove(app->mem_samples, app->mem_samples + 1, DIAG_GRAPH_SAMPLES - 1);
        app->mem_count--;
    }
    app->mem_samples[app->mem_count++] = used;
}

static const char* diag_log_level_name(uint8_t level) {
    static const char* const names[] = {
        "default", "none", "error", "warning", "info", "debug", "trace"};
    return level < COUNT_OF(names) ? names[level] : "?";
}

static void diag_page_system(DiagApp* app, FuriString* out) {
    char buf[32];
    diag_section(out, "Firmware");
    diag_line(out, "Name", "%s", version_get_firmware_origin(NULL));
    diag_line(out, "Version", "%s", version_get_version(NULL));
    diag_line(out, "Commit", "%s", version_get_githash(NULL));
    diag_line(out, "Modified build", "%s", version_get_dirty_flag(NULL) ? "yes" : "no");
    diag_line(out, "Target", "f%u", version_get_target(NULL));
    diag_line(out, "For this device", "%s", furi_hal_version_do_i_belong_here() ? "yes" : "NO");
    if(app->fw_crc_valid) {
        diag_line(out, "Flash CRC32", "%08lX", app->fw_crc);
        const DiagHistoryEntry* reference = diag_history_reference(app);
        if(!reference) {
            diag_line(out, "Integrity", "no reference yet");
        } else if(reference->fw_crc == app->fw_crc) {
            diag_format_time(reference->timestamp, buf, sizeof(buf));
            diag_line(out, "Same as", "%s", buf);
        } else if(version_get_dirty_flag(NULL)) {
            diag_line(out, "Integrity", "changed (modified build)");
        } else {
            diag_raw(out, "!Differs from last check");
        }
    } else {
        diag_raw(out, "Press OK to verify flash");
    }

    diag_section(out, "Radio core");
    const BleGlueC2Info* c2 = ble_glue_get_c2_info();
    diag_line(out, "State", "%s", furi_hal_bt_is_alive() ? "running" : "NOT running");
    diag_line(out, "Stack", "%s", diag_radio_stack_name());
    if(c2) {
        diag_line(
            out, "Stack version", "%u.%u.%u", c2->VersionMajor, c2->VersionMinor, c2->VersionSub);
        diag_line(
            out,
            "FUS version",
            "%u.%u.%u",
            c2->FusVersionMajor,
            c2->FusVersionMinor,
            c2->FusVersionSub);
    }

    diag_section(out, "System settings");
    diag_line(
        out, "Debug mode", "%s", furi_hal_rtc_is_flag_set(FuriHalRtcFlagDebug) ? "on" : "off");
    static const char* const heap_modes[] = {"off", "main", "tree", "all"};
    FuriHalRtcHeapTrackMode heap = furi_hal_rtc_get_heap_track_mode();
    diag_line(out, "Heap tracing", "%s", heap < COUNT_OF(heap_modes) ? heap_modes[heap] : "?");
    diag_line(out, "Log level", "%s", diag_log_level_name(furi_hal_rtc_get_log_level()));
    static const char* const log_devices[] = {"USART", "LPUART", "reserved", "none"};
    FuriHalRtcLogDevice device = furi_hal_rtc_get_log_device();
    diag_line(out, "Log output", "%s", device < COUNT_OF(log_devices) ? log_devices[device] : "?");
    diag_line(
        out,
        "Stealth mode",
        "%s",
        furi_hal_rtc_is_flag_set(FuriHalRtcFlagStealthMode) ? "on" : "off");
    diag_line(out, "PIN failures", "%lu", furi_hal_rtc_get_pin_fails());

    diag_section(out, "Logs");
    if(!app->crash_log_read) diag_crash_log_load(app);
    if(storage_sd_status(app->storage) != FSE_OK) {
        diag_line(out, "Crashes saved", "no SD card");
    } else {
        diag_line(out, "Crashes saved", "%u", app->crash_count);
        if(app->crash_kept) {
            diag_format_time(app->crashes[0].timestamp, buf, sizeof(buf));
            diag_line(out, "Last crash", "%s", buf);
        }
    }
    diag_log_update(app->log);
    diag_line(out, "Errors (now)", "%lu", diag_log_errors(app->log));
    diag_line(out, "Warnings (now)", "%lu", diag_log_warnings(app->log));
    diag_raw(out, "Details: Logs & Crashes");
}

static void diag_page_battery(DiagApp* app, FuriString* out) {
    char buf[32];
    PowerInfo power;
    power_get_info(app->power, &power);

    if(power.is_shutdown_requested) diag_raw(out, "!Battery critically low");

    diag_section(out, "Battery");
    if(!power.gauge_is_ok) {
        // Its readings would be zeros, not measurements
        diag_raw(out, "!Fuel gauge not ready");
        diag_line(out, "Charge, health", "n/a");
        diag_line(out, "Voltage, current", "n/a");
        diag_line(out, "Temperature", "n/a");
    } else {
        diag_line(out, "Charge", "%u%%", power.charge);
        diag_bar(out, power.charge);
        if(power.health) {
            diag_line(out, "Health", "%u%%", power.health);
        } else {
            diag_line(out, "Health", "not reported");
        }
        diag_line(out, "Voltage", "%.2f V", (double)power.voltage_gauge);
        diag_line(out, "Current (+in -out)", "%+.0f mA", (double)(power.current_gauge * 1000));
        diag_format_temperature(power.temperature_gauge, buf, sizeof(buf));
        diag_line(out, "Temperature", "%s", buf);
        diag_line(out, "Remaining", "%lu mAh", power.capacity_remaining);
        diag_line(out, "Full charge", "%lu mAh", power.capacity_full);
    }
    diag_line(out, "Design", "%lu mAh", furi_hal_power_get_battery_design_capacity());

    diag_section(out, "Charging");
    bool usb = power.voltage_vbus > 4.0f;
    if(usb) {
        diag_line(out, "USB power", "%.2f V", (double)power.voltage_vbus);
    } else {
        diag_line(out, "USB power", "not connected");
    }
    const char* state = power.is_charging                 ? "charging" :
                        furi_hal_power_is_charging_done() ? "charged" :
                        usb                               ? "not charging" :
                                                            "on battery";
    diag_line(out, "State", "%s", state);
    diag_line(out, "Charge limit", "%.2f V", (double)power.voltage_battery_charge_limit);
    diag_line(out, "Charger current", "%.0f mA", (double)(power.current_charger * 1000));
    diag_format_temperature(power.temperature_charger, buf, sizeof(buf));
    diag_line(out, "Charger temp.", "%s", buf);
    diag_line(out, "5V on GPIO pin 1", "%s", power.is_otg_enabled ? "on" : "off");
}

static void diag_page_gpio(DiagApp* app, FuriString* out) {
    UNUSED(app);
    // Only reads the port registers: no pin is reconfigured or driven
    diag_section(out, "Pin  Mode / level");
    diag_line(out, "1  5V", "%s", furi_hal_power_is_otg_enabled() ? "on" : "off");
    for(size_t i = 0; i < gpio_pins_count; i++) {
        const GpioPinRecord* record = &gpio_pins[i];
        if(!record->number) continue; // Not on the header
        const GpioPin* pin = record->pin;
        uint32_t position = __builtin_ctz(pin->pin);
        uint32_t mode = (pin->port->MODER >> (position * 2)) & 0x3;
        uint32_t pull = (pin->port->PUPDR >> (position * 2)) & 0x3;
        const char* pull_name = pull == 1 ? " pull-up" : pull == 2 ? " pull-down" : "";
        bool in = (pin->port->IDR & pin->pin) != 0;
        bool out_level = (pin->port->ODR & pin->pin) != 0;
        char label[16];
        snprintf(label, sizeof(label), "%u  %s", record->number, record->name);
        switch(mode) {
        case 0:
            diag_line(out, label, "in%s: %s", pull_name, in ? "high" : "low");
            break;
        case 1:
            diag_line(out, label, "out: %s", out_level ? "high" : "low");
            break;
        case 2:
            diag_line(out, label, "in use (alt): %s", in ? "high" : "low");
            break;
        default:
            diag_line(out, label, "off (analog)");
            break;
        }
        if(record->number == 7) diag_line(out, "8  GND", "-");
        if(record->number == 7) {
            bool on = (gpio_periph_power.port->ODR & gpio_periph_power.pin) != 0;
            diag_line(out, "9  3V3", "%s", on ? "on" : "off");
        }
    }
    diag_raw(out, "Off = not used by any app");
    diag_raw(out, "Nothing is changed here");
}

void diag_page_build(DiagApp* app, DiagPage page, FuriString* out) {
    furi_string_reset(out);
    switch(page) {
    case DiagPageOverview:
        diag_page_overview(app, out);
        break;
    case DiagPageStorage:
        diag_page_storage(app, out);
        break;
    case DiagPageMemory:
        diag_page_memory(app, out);
        break;
    case DiagPageSystem:
        diag_page_system(app, out);
        break;
    case DiagPageBattery:
        diag_page_battery(app, out);
        break;
    case DiagPageGpio:
        diag_page_gpio(app, out);
        break;
    default:
        break;
    }
}

void diag_page_to_plain(const char* page, FuriString* out) {
    const char* line = page;
    while(line && *line) {
        const char* end = strchr(line, '\n');
        size_t len = end ? (size_t)(end - line) : strlen(line);
        if(len && line[0] == '#') {
            furi_string_cat(out, "\n[");
            furi_string_cat_printf(out, "%.*s", (int)(len - 1), line + 1);
            furi_string_cat(out, "]\n");
        } else if(len && (line[0] == '%' || line[0] == '~' || line[0] == '\x01')) {
            // Graphics only
        } else if(len) {
            const char* text = line;
            size_t text_len = len;
            if(text[0] == '!') {
                furi_string_cat(out, "(!) ");
                text++;
                text_len--;
            }
            const char* tab = memchr(text, '\t', text_len);
            if(tab) {
                furi_string_cat_printf(out, "%.*s", (int)(tab - text), text);
                furi_string_cat(out, ": ");
                furi_string_cat_printf(out, "%.*s", (int)(text_len - (tab - text) - 1), tab + 1);
            } else {
                furi_string_cat_printf(out, "%.*s", (int)text_len, text);
            }
            furi_string_cat(out, "\n");
        }
        line = end ? end + 1 : NULL;
    }
}
