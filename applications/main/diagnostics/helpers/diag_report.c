#include "../diag_app_i.h"

#include <datetime/datetime.h>
#include <toolbox/stream/file_stream.h>
#include <toolbox/version.h>

/* ---- History ------------------------------------------------------------------------- */

void diag_history_load(DiagApp* app) {
    free(app->history);
    app->history = malloc(sizeof(DiagHistoryEntry) * DIAG_HISTORY_MAX);
    app->history_count = 0;

    Stream* stream = file_stream_alloc(app->storage);
    FuriString* line = furi_string_alloc();
    if(file_stream_open(stream, DIAG_HISTORY_PATH, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(stream_read_line(stream, line)) {
            unsigned long timestamp, crc, heap, sd, build_id = 0;
            unsigned problems, warnings, battery, health;
            char build[12] = {0};
            int fields = sscanf(
                furi_string_get_cstr(line),
                "%lu %u %u %11s %lx %lu %lu %u %u %lx",
                &timestamp,
                &problems,
                &warnings,
                build,
                &crc,
                &heap,
                &sd,
                &battery,
                &health,
                &build_id);
            if(fields < 9) continue; // Not ours or damaged: skip the line
            if(app->history_count == DIAG_HISTORY_MAX) {
                memmove(
                    app->history,
                    app->history + 1,
                    sizeof(DiagHistoryEntry) * (DIAG_HISTORY_MAX - 1));
                app->history_count--;
            }
            DiagHistoryEntry* entry = &app->history[app->history_count++];
            entry->timestamp = timestamp;
            entry->problems = problems;
            entry->warnings = warnings;
            strlcpy(entry->build, build, sizeof(entry->build));
            entry->fw_crc = crc;
            entry->free_heap = heap;
            entry->sd_free_kb = sd;
            entry->battery = battery;
            entry->health = health;
            entry->build_id = fields == 10 ? build_id : 0;
        }
    }
    file_stream_close(stream);
    stream_free(stream);
    furi_string_free(line);
}

bool diag_history_add(DiagApp* app) {
    // The file is rewritten below: never from a list read while the card was missing
    if(storage_sd_status(app->storage) != FSE_OK) return false;
    diag_history_load(app);
    if(app->history_count == DIAG_HISTORY_MAX) {
        memmove(app->history, app->history + 1, sizeof(DiagHistoryEntry) * (DIAG_HISTORY_MAX - 1));
        app->history_count--;
    }
    DiagHistoryEntry* entry = &app->history[app->history_count++];
    memset(entry, 0, sizeof(DiagHistoryEntry));
    entry->timestamp = furi_hal_rtc_get_timestamp();
    entry->problems = app->checks.counts[DiagStatusProblem];
    entry->warnings = app->checks.counts[DiagStatusWarning];
    strlcpy(entry->build, version_get_githash(NULL), sizeof(entry->build));
    entry->fw_crc = app->fw_crc_valid ? app->fw_crc : 0;
    entry->build_id = diag_build_id();
    entry->free_heap = memmgr_get_free_heap();
    SDInfo info;
    if(storage_sd_info(app->storage, &info) == FSE_OK) entry->sd_free_kb = info.kb_free;
    PowerInfo power;
    power_get_info(app->power, &power);
    if(power.gauge_is_ok) {
        entry->battery = power.charge;
        entry->health = power.health;
    }

    // Rewrite the whole (small) file: it only ever holds the last entries
    Stream* stream = file_stream_alloc(app->storage);
    bool ok = file_stream_open(stream, DIAG_HISTORY_PATH, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    for(size_t i = 0; ok && i < app->history_count; i++) {
        const DiagHistoryEntry* e = &app->history[i];
        ok = stream_write_format(
                 stream,
                 "%lu %u %u %s %08lx %lu %lu %u %u %08lx\n",
                 e->timestamp,
                 e->problems,
                 e->warnings,
                 e->build[0] ? e->build : "-",
                 e->fw_crc,
                 e->free_heap,
                 e->sd_free_kb,
                 e->battery,
                 e->health,
                 e->build_id) > 0;
    }
    file_stream_close(stream);
    stream_free(stream);
    if(!ok) FURI_LOG_E(TAG, "Can't save history");
    return ok;
}

/* ---- Crash log ----------------------------------------------------------------------- */

void diag_crash_log_load(DiagApp* app) {
    app->crash_count = 0;
    app->crash_kept = 0;
    app->crash_log_read = true;

    // The file is oldest first; keep the newest in a ring, then put them newest first
    DiagCrash* ring = malloc(sizeof(DiagCrash) * DIAG_CRASH_KEEP);
    Stream* stream = file_stream_alloc(app->storage);
    FuriString* line = furi_string_alloc();
    if(file_stream_open(stream, DIAG_CRASH_LOG, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(stream_read_line(stream, line)) {
            furi_string_trim(line);
            const char* text = furi_string_get_cstr(line);
            char* end = NULL;
            unsigned long timestamp = strtoul(text, &end, 10);
            if(end == text || *end != '\t') continue;
            const char* build = end + 1;
            const char* tab = strchr(build, '\t');
            if(!tab) continue;
            DiagCrash* crash = &ring[app->crash_count % DIAG_CRASH_KEEP];
            crash->timestamp = timestamp;
            size_t build_len = MIN((size_t)(tab - build), sizeof(crash->build) - 1);
            memcpy(crash->build, build, build_len);
            crash->build[build_len] = '\0';
            strlcpy(crash->message, tab + 1, sizeof(crash->message));
            app->crash_count++;
        }
    }
    file_stream_close(stream);
    stream_free(stream);
    furi_string_free(line);

    app->crash_kept = MIN(app->crash_count, (size_t)DIAG_CRASH_KEEP);
    for(size_t i = 0; i < app->crash_kept; i++) {
        size_t index = (app->crash_count - 1 - i) % DIAG_CRASH_KEEP;
        app->crashes[i] = ring[index];
    }
    free(ring);
}

/* ---- Report -------------------------------------------------------------------------- */

void diag_check_describe(const DiagCheck* check, FuriString* out) {
    furi_string_printf(
        out,
        "%s: %s\n%s\n",
        check->name,
        diag_status_name(check->status),
        furi_string_get_cstr(check->detail));
    if(check->meaning) furi_string_cat_printf(out, "\nWhat it means:\n%s\n", check->meaning);
    if(check->fix) furi_string_cat_printf(out, "\nWhat to do:\n%s\n", check->fix);
}

static void diag_report_group(
    DiagApp* app,
    FuriString* out,
    DiagStatus status,
    const char* heading,
    bool explain) {
    if(!app->checks.counts[status]) return;
    furi_string_cat_printf(out, "\n== %s (%u) ==\n", heading, app->checks.counts[status]);
    for(size_t i = 0; i < app->checks.count; i++) {
        const DiagCheck* check = &app->checks.items[i];
        if(check->status != status) continue;
        furi_string_cat_printf(
            out, "- %s: %s\n", check->name, furi_string_get_cstr(check->detail));
        if(explain && check->meaning) furi_string_cat_printf(out, "  Why: %s\n", check->meaning);
        if(explain && check->fix) furi_string_cat_printf(out, "  Fix: %s\n", check->fix);
    }
}

static void
    diag_report_info_callback(const char* key, const char* value, bool last, void* context) {
    UNUSED(last);
    furi_string_cat_printf(context, "%s: %s\n", key, value);
}

void diag_report_build(DiagApp* app, FuriString* out) {
    char buf[32];
    furi_string_reset(out);
    diag_format_time(furi_hal_rtc_get_timestamp(), buf, sizeof(buf));
    furi_string_cat_printf(
        out,
        "XTremum Diagnostics Report\n"
        "Created: %s\n"
        "Firmware: %s %s (%s)\n"
        "Check: %s\n\n"
        "Summary: %u problems, %u warnings, %u notes, %u not available, %u OK\n"
        "Problems and warnings are real findings. 'Not available' means the value\n"
        "could not be read or the part can't be tested here; it is not a fault.\n",
        buf,
        version_get_firmware_origin(NULL),
        version_get_version(NULL),
        version_get_githash(NULL),
        app->run_mode == DiagRunFull ? "Full Check" : "Hardware Self-Test",
        app->checks.counts[DiagStatusProblem],
        app->checks.counts[DiagStatusWarning],
        app->checks.counts[DiagStatusNotice],
        app->checks.counts[DiagStatusUnavailable],
        app->checks.counts[DiagStatusOk]);

    diag_report_group(app, out, DiagStatusProblem, "PROBLEMS", true);
    diag_report_group(app, out, DiagStatusWarning, "WARNINGS", true);
    diag_report_group(app, out, DiagStatusNotice, "NOTES", true);
    diag_report_group(app, out, DiagStatusUnavailable, "NOT AVAILABLE / NOT TESTED", false);
    diag_report_group(app, out, DiagStatusOk, "PASSED", false);

    // Snapshot of every page
    FuriString* page = furi_string_alloc();
    for(DiagPage p = 0; p < DiagPageCount; p++) {
        furi_string_cat_printf(out, "\n===== %s =====\n", diag_page_title(p));
        diag_page_build(app, p, page);
        diag_page_to_plain(furi_string_get_cstr(page), out);
    }
    furi_string_free(page);

    furi_string_cat_printf(out, "\n===== Crashes (newest first) =====\n");
    diag_crash_log_load(app);
    if(!app->crash_count) furi_string_cat(out, "None saved.\n");
    for(size_t i = 0; i < app->crash_kept; i++) {
        diag_format_time(app->crashes[i].timestamp, buf, sizeof(buf));
        furi_string_cat_printf(
            out, "%s [%s] %s\n", buf, app->crashes[i].build, app->crashes[i].message);
    }
    if(app->crash_count > app->crash_kept) {
        furi_string_cat_printf(out, "(%u older not shown)\n", app->crash_count - app->crash_kept);
    }

    furi_string_cat_printf(out, "\n===== Errors and warnings logged this session =====\n");
    diag_log_update(app->log);
    if(!diag_log_count(app->log)) furi_string_cat(out, "None.\n");
    for(size_t i = 0; i < diag_log_count(app->log); i++) {
        furi_string_cat_printf(out, "%s\n", diag_log_get(app->log, i));
    }

    furi_string_cat_printf(out, "\n===== Device info (as 'info device' in the CLI) =====\n");
    furi_hal_info_get(diag_report_info_callback, '.', out);

    furi_string_cat(
        out,
        "\nNote: this report contains your device name, UID and Bluetooth address.\n"
        "Remove them before sharing it publicly.\n");
}

bool diag_report_save(DiagApp* app, FuriString* out_path) {
    storage_simply_mkdir(app->storage, DIAG_REPORT_DIR);

    DateTime now;
    furi_hal_rtc_get_datetime(&now);
    // Never overwrite: pick a name that doesn't exist yet
    for(int i = 0; i < 10; i++) {
        furi_string_printf(
            out_path,
            "%s/report_%04u%02u%02u_%02u%02u%02u",
            DIAG_REPORT_DIR,
            now.year,
            now.month,
            now.day,
            now.hour,
            now.minute,
            now.second);
        if(i) furi_string_cat_printf(out_path, "_%d", i + 1);
        furi_string_cat(out_path, ".txt");
        if(!storage_file_exists(app->storage, furi_string_get_cstr(out_path))) break;
    }

    FuriString* report = furi_string_alloc();
    diag_report_build(app, report);
    File* file = storage_file_alloc(app->storage);
    bool ok = storage_file_open(file, furi_string_get_cstr(out_path), FSAM_WRITE, FSOM_CREATE_NEW);
    if(ok) {
        size_t size = furi_string_size(report);
        ok = storage_file_write(file, furi_string_get_cstr(report), size) == size;
    }
    storage_file_close(file);
    storage_file_free(file);
    furi_string_free(report);
    if(!ok) FURI_LOG_E(TAG, "Can't save %s", furi_string_get_cstr(out_path));
    return ok;
}
