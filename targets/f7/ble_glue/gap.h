#pragma once

#include <stdint.h>
#include <stdbool.h>

#include <furi_hal_version.h>

#define GAP_MAC_ADDR_SIZE (6)
#define GAP_KEY_SIZE      (0x10)

/*
 * GAP helpers - background thread that handles BLE GAP events and advertising.
 */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    GapEventTypeConnected,
    GapEventTypeDisconnected,
    GapEventTypeStartAdvertising,
    GapEventTypeStopAdvertising,
    GapEventTypePinCodeShow,
    GapEventTypePinCodeVerify,
    GapEventTypeUpdateMTU,
    GapEventTypeBeaconStart,
    GapEventTypeBeaconStop,
} GapEventType;

typedef union {
    uint32_t pin_code;
    uint16_t max_packet_size;
} GapEventData;

typedef struct {
    GapEventType type;
    GapEventData data;
} GapEvent;

typedef bool (*GapEventCallback)(GapEvent event, void* context);

typedef enum {
    GapStateUninitialized,
    GapStateIdle,
    GapStateStartingAdv,
    GapStateAdvFast,
    GapStateAdvLowPower,
    GapStateConnected,
} GapState;

typedef enum {
    GapPairingNone,
    GapPairingPinCodeShow,
    GapPairingPinCodeVerifyYesNo,
    GapPairingCount,
} GapPairing;

typedef struct {
    uint16_t conn_interval;
    uint16_t slave_latency;
    uint16_t supervisor_timeout;
} GapConnectionParams;

typedef struct {
    uint16_t conn_int_min;
    uint16_t conn_int_max;
    uint16_t slave_latency;
    uint16_t supervisor_timeout;
} GapConnectionParamsRequest;

typedef struct {
    struct {
        uint8_t UUID_Type;
        uint16_t Service_UUID_16;
        uint8_t Service_UUID_128[16];
    } adv_service;
    uint8_t mfg_data[23];
    uint8_t mfg_data_len;
    uint16_t appearance_char;
    bool bonding_mode;
    GapPairing pairing_method;
    uint8_t mac_address[GAP_MAC_ADDR_SIZE];
    char adv_name[FURI_HAL_VERSION_DEVICE_NAME_LENGTH];
    GapConnectionParamsRequest conn_param;
} GapConfig;

/** Maximum advertising data delivered per scan report (legacy PDU size) */
#define GAP_SCAN_REPORT_DATA_MAX_SIZE (31)

/** Advertising PDU type of a scan report */
typedef enum {
    GapScanReportTypeAdvInd = 0x00, /**< Connectable and scannable undirected */
    GapScanReportTypeAdvDirectInd = 0x01, /**< Connectable directed */
    GapScanReportTypeAdvScanInd = 0x02, /**< Scannable undirected */
    GapScanReportTypeAdvNonconnInd = 0x03, /**< Non connectable undirected */
    GapScanReportTypeScanRsp = 0x04, /**< Scan response */
} GapScanReportType;

/** One received advertising report */
typedef struct {
    GapScanReportType type;
    uint8_t address_type; /**< HCI address type: 0 public, 1 random, 2/3 identity */
    uint8_t address[GAP_MAC_ADDR_SIZE]; /**< LSB first, as received */
    int8_t rssi; /**< dBm, 127 if not available */
    uint8_t data_len;
    uint8_t data[GAP_SCAN_REPORT_DATA_MAX_SIZE];
} GapScanReport;

/** Scan report callback
 *
 * Called from the BLE event thread with GAP state locked: must be fast and
 * must not block or call back into GAP / furi_hal_bt (copy the report to a
 * queue instead).
 */
typedef void (*GapScanCallback)(const GapScanReport* report, void* context);

/** Scan parameters */
typedef struct {
    uint16_t interval_ms; /**< Scan interval, 3..10240 ms */
    uint16_t window_ms; /**< Scan window, <= interval */
    bool active; /**< Active scan: request scan responses */
    bool filter_duplicates; /**< Let the controller drop duplicate reports */
} GapScanParams;

typedef struct {
    // Encryption Root key. Must be unique per-device (or app)
    uint8_t erk[GAP_KEY_SIZE];
    // Identity Root key. Used for resolving RPAs, if configured
    uint8_t irk[GAP_KEY_SIZE];
} GapRootSecurityKeys;

bool gap_init(
    GapConfig* config,
    const GapRootSecurityKeys* root_keys,
    GapEventCallback on_event_cb,
    void* context);

void gap_start_advertising(void);

void gap_stop_advertising(void);

GapState gap_get_state(void);

void gap_thread_stop(void);

void gap_emit_ble_beacon_status_event(bool active);

/** Start scanning for advertising devices (observer role)
 *
 * Requires the full BLE radio stack and an initialized GAP. Runs alongside
 * the normal advertising / connection of the current profile.
 *
 * @param params    scan parameters
 * @param callback  report callback, see GapScanCallback
 * @param context   callback context
 * @return true if scanning started
 */
bool gap_scan_start(const GapScanParams* params, GapScanCallback callback, void* context);

/** Stop scanning. No callback is called after this returns. */
void gap_scan_stop(void);

/** Check if a scan is running */
bool gap_scan_is_active(void);

#ifdef __cplusplus
}
#endif
