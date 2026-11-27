#pragma once

#include <furi.h>
#include <furi_hal.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/text_box.h>
#include <gui/modules/loading.h>
#include <notification/notification_messages.h>
#include <power/power_service/power.h>
#include <storage/storage.h>

#include "scenes/diag_scene.h"
#include "views/diag_info_view.h"
#include "views/diag_test_view.h"
#include "helpers/diag_log.h"

#define TAG "Diagnostics"

/** Reports go where people can find them (qFlipper, File Manager) */
#define DIAG_REPORT_DIR    EXT_PATH("diagnostics")
#define DIAG_HISTORY_PATH  APP_DATA_PATH("history.txt")
#define DIAG_WRITE_TEST    APP_DATA_PATH(".write_test.tmp")
/** Written by the desktop when the "Flipper crashed" screen is closed */
#define DIAG_CRASH_LOG     EXT_PATH(".int/crash_log.txt")
#define DIAG_HISTORY_MAX   30
#define DIAG_CRASH_KEEP    10
#define DIAG_GRAPH_SAMPLES 120

typedef enum {
    DiagViewSubmenu,
    DiagViewInfo,
    DiagViewText,
    DiagViewDialog,
    DiagViewLoading,
    DiagViewTest,
} DiagView;

typedef enum {
    DiagEventTick = 100,
    DiagEventInfoOk,
    DiagEventRun,
    DiagEventDialogLeft,
    DiagEventDialogCenter,
    DiagEventDialogRight,
    DiagEventTestBacklight,
    DiagEventTestExit,
    DiagEventTestButtonsDone,
} DiagEvent;

typedef enum {
    DiagPageOverview,
    DiagPageStorage,
    DiagPageMemory,
    DiagPageSystem,
    DiagPageBattery,
    DiagPageGpio,
    DiagPageCount,
} DiagPage;

/** Result of a check. The order is the display order: real problems first,
 * information that could not be obtained is kept apart from faults. */
typedef enum {
    DiagStatusProblem,
    DiagStatusWarning,
    DiagStatusNotice, /**< Worth knowing, not a fault */
    DiagStatusUnavailable, /**< Not supported, could not be read, or not tested */
    DiagStatusOk,
    DiagStatusCount,
} DiagStatus;

typedef enum {
    DiagManualDisplay,
    DiagManualButtons,
    DiagManualVibro,
    DiagManualSpeaker,
    DiagManualLed,
    DiagManualCount,
} DiagManual;

typedef enum {
    DiagManualNotRun,
    DiagManualPass,
    DiagManualFail,
} DiagManualResult;

typedef struct {
    DiagStatus status;
    const char* name; /**< Static */
    FuriString* detail; /**< What was measured */
    const char* meaning; /**< Static, may be NULL: what it means */
    const char* fix; /**< Static, may be NULL: what to do */
} DiagCheck;

#define DIAG_CHECKS_MAX 48

typedef struct {
    DiagCheck items[DIAG_CHECKS_MAX];
    size_t count;
    size_t counts[DiagStatusCount];
} DiagCheckList;

typedef enum {
    DiagRunQuick, /**< Cheap checks only, for the overview status line */
    DiagRunHardware, /**< Hardware self-test */
    DiagRunFull, /**< Everything, recorded in the history */
} DiagRunMode;

typedef struct {
    uint32_t timestamp;
    uint16_t problems;
    uint16_t warnings;
    char build[12]; /**< Git hash of the firmware */
    uint32_t fw_crc; /**< 0: not measured */
    uint32_t free_heap;
    uint32_t sd_free_kb;
    uint8_t battery;
    uint8_t health;
    uint32_t build_id; /**< diag_build_id() of that firmware, 0: unknown */
} DiagHistoryEntry;

typedef struct {
    uint32_t timestamp;
    char build[12];
    char message[84];
} DiagCrash;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    Submenu* submenu;
    DialogEx* dialog;
    TextBox* text_box;
    Loading* loading;
    DiagInfoView* info;
    DiagTestView* test;

    NotificationApp* notifications;
    Storage* storage;
    Power* power;
    FuriTimer* timer;
    DiagLog* log;

    FuriString* text; /**< Text box contents */
    FuriString* page_text;

    DiagPage page;
    DiagRunMode run_mode;
    DiagCheckList checks;
    bool checks_valid;
    DiagManual manual_current;
    DiagManualResult manual[DiagManualCount];

    uint32_t ask_tick; /**< When the current output test last started */

    FuriString* storage_test; /**< Result of Storage > OK, empty if not run */
    uint32_t fw_crc;
    bool fw_crc_valid;
    uint32_t fw_crc_ms;

    uint8_t mem_samples[DIAG_GRAPH_SAMPLES];
    size_t mem_count;

    DiagHistoryEntry* history; /**< Oldest first */
    size_t history_count;
    size_t history_selected;

    DiagCrash crashes[DIAG_CRASH_KEEP]; /**< Newest first */
    size_t crash_count; /**< Total in the file */
    size_t crash_kept;
    bool crash_log_read;
} DiagApp;

/* diag_app.c */
void diag_app_timer_start(DiagApp* app, uint32_t period_ms);
void diag_app_timer_stop(DiagApp* app);
void diag_app_show_text(DiagApp* app);

/* helpers/diag_pages.c */
const char* diag_page_title(DiagPage page);
void diag_page_build(DiagApp* app, DiagPage page, FuriString* out);
/** Refresh period in ms, 0: built once */
uint32_t diag_page_refresh(DiagPage page);
/** Hint shown in the header when OK does something on this page, or NULL */
const char* diag_page_ok_hint(DiagPage page);
void diag_page_memory_sample(DiagApp* app);
void diag_format_size(uint64_t bytes, char* out, size_t out_size);
void diag_format_time(uint32_t timestamp, char* out, size_t out_size);
void diag_format_uptime(char* out, size_t out_size);
/** Plain-text copy of a page for the report (formatting removed) */
void diag_page_to_plain(const char* page, FuriString* out);

/* helpers/diag_checks.c */
void diag_checks_reset(DiagCheckList* list);
void diag_checks_run(DiagApp* app, DiagCheckList* list, DiagRunMode mode);
const char* diag_status_name(DiagStatus status);
/** Index of checks sorted for display (problems first) */
void diag_checks_sorted(const DiagCheckList* list, uint8_t* order);
const char* diag_manual_name(DiagManual manual);
/** Storage > OK: read and write test of the SD card, result in app->storage_test */
bool diag_storage_test(DiagApp* app, FuriString* result);
/** CRC32 of the firmware in internal flash (read only) */
void diag_firmware_fingerprint(DiagApp* app);
/** Identifies one firmware build: git hash, build date and modified flag together */
uint32_t diag_build_id(void);
/** Most recent history entry for this firmware build, or NULL */
const DiagHistoryEntry* diag_history_reference(DiagApp* app);

/* helpers/diag_report.c */
void diag_history_load(DiagApp* app);
bool diag_history_add(DiagApp* app);
void diag_crash_log_load(DiagApp* app);
/** Build the full report into out */
void diag_report_build(DiagApp* app, FuriString* out);
/** Save the report; path of the new file in out_path */
bool diag_report_save(DiagApp* app, FuriString* out_path);
void diag_check_describe(const DiagCheck* check, FuriString* out);
