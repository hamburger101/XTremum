#include "ble_settings.h"

#include <storage/storage.h>
#include <toolbox/saved_struct.h>
#include <string.h>

#define TAG "BleSettings"

#define BLE_SETTINGS_PATH    APP_DATA_PATH("ble.settings")
#define BLE_SETTINGS_MAGIC   (0xB1)
#define BLE_SETTINGS_VERSION (1)

const char* const ble_scan_duty_names[BleScanDutyCount] = {"Low", "Balanced", "High"};
const char* const ble_sort_names[BleSortCount] = {"RSSI", "Name", "First seen"};

static const uint16_t ble_scan_duty_interval_ms[BleScanDutyCount] = {300, 100, 60};
static const uint16_t ble_scan_duty_window_ms[BleScanDutyCount] = {30, 50, 60};

const char* const ble_scan_time_names[BLE_SCAN_TIME_COUNT] =
    {"15 s", "30 s", "1 min", "2 min", "5 min", "No limit"};
static const uint32_t ble_scan_time_s[BLE_SCAN_TIME_COUNT] = {15, 30, 60, 120, 300, 0};

const char* const ble_min_rssi_names[BLE_MIN_RSSI_COUNT] = {"Off", "-90", "-80", "-70", "-60"};
static const int8_t ble_min_rssi_values[BLE_MIN_RSSI_COUNT] = {INT8_MIN, -90, -80, -70, -60};

// The test beacon never advertises faster than every 100 ms
const char* const ble_beacon_interval_names[BLE_BEACON_INTERVAL_COUNT] =
    {"100 ms", "250 ms", "500 ms", "1 s", "2 s"};
static const uint16_t ble_beacon_interval_ms[BLE_BEACON_INTERVAL_COUNT] =
    {100, 250, 500, 1000, 2000};

const char* const ble_beacon_power_names[BLE_BEACON_POWER_COUNT] =
    {"-11 dBm", "-6 dBm", "0 dBm", "+3 dBm", "+6 dBm"};
static const GapAdvPowerLevelInd ble_beacon_power_values[BLE_BEACON_POWER_COUNT] = {
    GapAdvPowerLevel_Neg10_9dBm,
    GapAdvPowerLevel_Neg5_9dBm,
    GapAdvPowerLevel_0dBm,
    GapAdvPowerLevel_3dBm,
    GapAdvPowerLevel_6dBm,
};

// The test beacon always stops on its own, 10 minutes at most
const char* const ble_beacon_time_names[BLE_BEACON_TIME_COUNT] =
    {"30 s", "1 min", "2 min", "5 min", "10 min"};
static const uint32_t ble_beacon_time_s[BLE_BEACON_TIME_COUNT] = {30, 60, 120, 300, 600};

static void ble_settings_defaults(BleSettings* settings) {
    *settings = (BleSettings){
        .active_scan = false,
        .scan_duty = BleScanDutyBalanced,
        .scan_time = 2, // 1 min
        .filter_duplicates = false,
        .min_rssi = 0, // Off
        .hide_unnamed = false,
        .sort = BleSortRssi,
        .beacon_interval = 2, // 500 ms
        .beacon_power = 2, // 0 dBm
        .beacon_time = 1, // 1 min
    };
}

void ble_settings_load(BleSettings* settings) {
    furi_check(settings);
    if(!saved_struct_load(
           BLE_SETTINGS_PATH,
           settings,
           sizeof(BleSettings),
           BLE_SETTINGS_MAGIC,
           BLE_SETTINGS_VERSION)) {
        FURI_LOG_I(TAG, "Using defaults");
        ble_settings_defaults(settings);
        return;
    }
    // Never trust indexes read from storage
    if(settings->scan_duty >= BleScanDutyCount) settings->scan_duty = BleScanDutyBalanced;
    if(settings->scan_time >= BLE_SCAN_TIME_COUNT) settings->scan_time = 2;
    if(settings->min_rssi >= BLE_MIN_RSSI_COUNT) settings->min_rssi = 0;
    if(settings->sort >= BleSortCount) settings->sort = BleSortRssi;
    if(settings->beacon_interval >= BLE_BEACON_INTERVAL_COUNT) settings->beacon_interval = 2;
    if(settings->beacon_power >= BLE_BEACON_POWER_COUNT) settings->beacon_power = 2;
    if(settings->beacon_time >= BLE_BEACON_TIME_COUNT) settings->beacon_time = 1;
}

void ble_settings_save(const BleSettings* settings) {
    furi_check(settings);
    // Skip the SD write when nothing changed (all fields are bytes: no padding to compare)
    BleSettings stored;
    if(saved_struct_load(
           BLE_SETTINGS_PATH,
           &stored,
           sizeof(BleSettings),
           BLE_SETTINGS_MAGIC,
           BLE_SETTINGS_VERSION) &&
       memcmp(&stored, settings, sizeof(BleSettings)) == 0) {
        return;
    }
    if(!saved_struct_save(
           BLE_SETTINGS_PATH,
           settings,
           sizeof(BleSettings),
           BLE_SETTINGS_MAGIC,
           BLE_SETTINGS_VERSION)) {
        FURI_LOG_E(TAG, "Failed to save");
    }
}

void ble_settings_get_scan_params(const BleSettings* settings, GapScanParams* params) {
    params->interval_ms = ble_scan_duty_interval_ms[settings->scan_duty];
    params->window_ms = ble_scan_duty_window_ms[settings->scan_duty];
    params->active = settings->active_scan;
    params->filter_duplicates = settings->filter_duplicates;
}

uint32_t ble_settings_get_scan_time_s(const BleSettings* settings) {
    return ble_scan_time_s[settings->scan_time];
}

int8_t ble_settings_get_min_rssi(const BleSettings* settings) {
    return ble_min_rssi_values[settings->min_rssi];
}

uint16_t ble_settings_get_beacon_interval_ms(const BleSettings* settings) {
    return ble_beacon_interval_ms[settings->beacon_interval];
}

GapAdvPowerLevelInd ble_settings_get_beacon_power(const BleSettings* settings) {
    return ble_beacon_power_values[settings->beacon_power];
}

uint32_t ble_settings_get_beacon_time_s(const BleSettings* settings) {
    return ble_beacon_time_s[settings->beacon_time];
}
