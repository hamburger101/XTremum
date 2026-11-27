#pragma once

#include <furi.h>
#include <furi_hal_bt.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    BleScanDutyLow,
    BleScanDutyBalanced,
    BleScanDutyHigh,
    BleScanDutyCount,
} BleScanDuty;

typedef enum {
    BleSortRssi,
    BleSortName,
    BleSortFirstSeen,
    BleSortCount,
} BleSort;

/** Persistent BLE app settings. Option fields are indexes into the tables below */
typedef struct {
    bool active_scan; /**< Request scan responses (sends scan requests) */
    uint8_t scan_duty; /**< BleScanDuty */
    uint8_t scan_time; /**< Index into scan time table */
    bool filter_duplicates; /**< Controller duplicate filter (RSSI stops updating) */
    uint8_t min_rssi; /**< Index into min RSSI table */
    bool hide_unnamed;
    uint8_t sort; /**< BleSort */
    uint8_t beacon_interval; /**< Index into beacon interval table */
    uint8_t beacon_power; /**< Index into beacon power table */
    uint8_t beacon_time; /**< Index into beacon time table */
} BleSettings;

void ble_settings_load(BleSettings* settings);
void ble_settings_save(const BleSettings* settings);

// Option tables
#define BLE_SCAN_TIME_COUNT       (6)
#define BLE_MIN_RSSI_COUNT        (5)
#define BLE_BEACON_INTERVAL_COUNT (5)
#define BLE_BEACON_POWER_COUNT    (5)
#define BLE_BEACON_TIME_COUNT     (5)

extern const char* const ble_scan_duty_names[BleScanDutyCount];
extern const char* const ble_sort_names[BleSortCount];
extern const char* const ble_scan_time_names[BLE_SCAN_TIME_COUNT];
extern const char* const ble_min_rssi_names[BLE_MIN_RSSI_COUNT];
extern const char* const ble_beacon_interval_names[BLE_BEACON_INTERVAL_COUNT];
extern const char* const ble_beacon_power_names[BLE_BEACON_POWER_COUNT];
extern const char* const ble_beacon_time_names[BLE_BEACON_TIME_COUNT];

/** Scan parameters for the current settings */
void ble_settings_get_scan_params(const BleSettings* settings, GapScanParams* params);
/** Scan time limit in seconds, 0 = no limit */
uint32_t ble_settings_get_scan_time_s(const BleSettings* settings);
/** Minimum RSSI to show a device */
int8_t ble_settings_get_min_rssi(const BleSettings* settings);
uint16_t ble_settings_get_beacon_interval_ms(const BleSettings* settings);
GapAdvPowerLevelInd ble_settings_get_beacon_power(const BleSettings* settings);
uint32_t ble_settings_get_beacon_time_s(const BleSettings* settings);

#ifdef __cplusplus
}
#endif
