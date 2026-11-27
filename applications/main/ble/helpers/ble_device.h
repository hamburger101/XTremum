#pragma once

#include <furi.h>
#include <furi_hal_bt.h>

#ifdef __cplusplus
extern "C" {
#endif

#define BLE_DEVICE_LIST_MAX  (64)
#define BLE_DEVICE_NAME_MAX  (32)
#define BLE_DEVICE_AD_MAX    GAP_SCAN_REPORT_DATA_MAX_SIZE
/** RSSI of a device whose reports never carried one (sorts last) */
#define BLE_DEVICE_RSSI_NONE INT8_MIN

/** A device seen while scanning */
typedef struct {
    uint8_t address[GAP_MAC_ADDR_SIZE]; /**< LSB first, as received over the air */
    uint8_t address_type; /**< HCI address type (0 public, 1 random, 2/3 identity) */
    GapScanReportType adv_type; /**< Type of the last advertising PDU (not scan response) */
    int8_t rssi; /**< Last RSSI */
    int8_t rssi_max; /**< Strongest RSSI seen */
    uint32_t first_seen; /**< Ticks */
    uint32_t last_seen; /**< Ticks */
    uint32_t count; /**< Number of reports received */
    bool has_adv;
    uint8_t adv_len;
    uint8_t adv[BLE_DEVICE_AD_MAX];
    bool has_rsp;
    uint8_t rsp_len;
    uint8_t rsp[BLE_DEVICE_AD_MAX];
    char name[BLE_DEVICE_NAME_MAX];
} BleDevice;

typedef struct {
    BleDevice devices[BLE_DEVICE_LIST_MAX];
    size_t count;
    uint32_t reports; /**< Total reports processed */
    uint32_t dropped; /**< Reports dropped because the list was full */
} BleDeviceList;

/** Clear the list */
void ble_device_list_reset(BleDeviceList* list);

/** Add or update a device from a scan report
 * @return device index, or -1 if the list is full and nothing could be replaced
 */
int32_t ble_device_list_update(BleDeviceList* list, const GapScanReport* report);

/** Find a device by address
 * @return device index, or -1
 */
int32_t
    ble_device_list_find(const BleDeviceList* list, const uint8_t* address, uint8_t address_type);

/** Format the address MSB first: "AA:BB:CC:DD:EE:FF" (size >= 18) */
void ble_device_format_address(const BleDevice* device, char* out, size_t size);

/** Human readable address type, e.g. "Random static" */
const char* ble_device_address_type_name(const BleDevice* device);

/** Whether the device advertises as connectable */
bool ble_device_is_connectable(const BleDevice* device);

/** Human readable advertising PDU type */
const char* ble_adv_type_name(GapScanReportType type);

/** Bluetooth SIG company name for a small set of common IDs, or NULL */
const char* ble_company_name(uint16_t company_id);

/** Company ID from manufacturer specific data, if present */
bool ble_device_get_company_id(const BleDevice* device, uint16_t* company_id);

/** Short label for lists: name, "[Company] AA:BB:.." or the address */
void ble_device_get_label(const BleDevice* device, char* out, size_t size);

/** Full human readable description of everything known about the device */
void ble_device_describe(const BleDevice* device, FuriString* out);

#ifdef __cplusplus
}
#endif
