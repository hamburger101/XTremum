#pragma once

#include <furi.h>
#include <furi_hal_bt.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Controlled BLE advertising test ("BLE Spam" menu entry).
 *
 * Deliberately limited to non-disruptive testing:
 * - one user-defined, standard beacon at a time (no pairing-popup payloads,
 *   no impersonation of vendor protocols, no name flooding)
 * - one fixed random static address per app session (no MAC rotation)
 * - advertising interval never below BLE_BEACON_MIN_INTERVAL_MS
 * - always time limited (see ble_settings beacon time table)
 * - previous extra beacon data and on/off state (e.g. from another app) are restored on
 *   stop; a previous config is restored too, but if there was none the test config stays
 *   (the API can't clear it) with no data and the beacon off
 */

#define BLE_BEACON_MIN_INTERVAL_MS (100)
#define BLE_BEACON_NAME_MAX        (26) // 31 - flags (3) - AD header (2)
#define BLE_BEACON_URL_MAX         (40) // Input length, encoded must fit 17 bytes
#define BLE_BEACON_MFG_DATA_SIZE   (8)

typedef enum {
    BleBeaconTypeName,
    BleBeaconTypeIBeacon,
    BleBeaconTypeEddystoneUrl,
    BleBeaconTypeManufacturer,
    BleBeaconTypeCount,
} BleBeaconType;

typedef struct {
    BleBeaconType type;
    char name[BLE_BEACON_NAME_MAX + 1];
    uint8_t uuid[16];
    uint8_t major_minor[4];
    char url[BLE_BEACON_URL_MAX + 1];
    uint8_t mfg_data[BLE_BEACON_MFG_DATA_SIZE];
} BleBeaconConfig;

typedef struct {
    bool saved;
    bool prev_config_valid;
    GapExtraBeaconConfig prev_config;
    uint8_t prev_data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t prev_data_len;
    bool prev_active;
    bool running;
    uint8_t address[EXTRA_BEACON_MAC_ADDR_SIZE]; /**< LSB first */
} BleBeaconSession;

extern const char* const ble_beacon_type_names[BleBeaconTypeCount];

void ble_beacon_config_defaults(BleBeaconConfig* config);

/** Build the advertising payload
 * @param out buffer of EXTRA_BEACON_MAX_DATA_SIZE bytes
 * @return payload length, 0 if the config can't be encoded (e.g. URL too long)
 */
uint8_t ble_beacon_build(const BleBeaconConfig* config, uint8_t* out);

/** One line description of the configured payload */
void ble_beacon_summary(const BleBeaconConfig* config, FuriString* out);

/** Generate the session address (random static) */
void ble_beacon_session_init(BleBeaconSession* session);

/** Format the session address MSB first (size >= 18) */
void ble_beacon_session_format_address(const BleBeaconSession* session, char* out, size_t size);

/** Start advertising the test beacon
 * @return true on success
 */
bool ble_beacon_session_start(
    BleBeaconSession* session,
    const BleBeaconConfig* config,
    uint16_t interval_ms,
    GapAdvPowerLevelInd power);

/** Stop the test beacon (if running) and restore the previous beacon state */
void ble_beacon_session_stop(BleBeaconSession* session);

#ifdef __cplusplus
}
#endif
