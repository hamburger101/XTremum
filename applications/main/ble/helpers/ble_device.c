#include "ble_device.h"

#include <string.h>
#include <stdio.h>

// Replace least recently seen device if it was not seen for this long
#define BLE_DEVICE_STALE_MS (10000)

// Advertising Data (AD) types, Bluetooth Core Spec Supplement
#define AD_FLAGS           0x01
#define AD_UUID16_INCOMPL  0x02
#define AD_UUID16_COMPL    0x03
#define AD_UUID32_INCOMPL  0x04
#define AD_UUID32_COMPL    0x05
#define AD_UUID128_INCOMPL 0x06
#define AD_UUID128_COMPL   0x07
#define AD_NAME_SHORT      0x08
#define AD_NAME_COMPLETE   0x09
#define AD_TX_POWER        0x0A
#define AD_SERVICE_DATA16  0x16
#define AD_APPEARANCE      0x19
#define AD_SERVICE_DATA32  0x20
#define AD_SERVICE_DATA128 0x21
#define AD_URI             0x24
#define AD_MANUFACTURER    0xFF

typedef struct {
    uint16_t id;
    const char* name;
} BleIdName;

static const BleIdName ble_companies[] = {
    {0x0001, "Nokia"},
    {0x0002, "Intel"},
    {0x0006, "Microsoft"},
    {0x000D, "Texas Instruments"},
    {0x000F, "Broadcom"},
    {0x0030, "STMicroelectronics"},
    {0x004C, "Apple"},
    {0x0059, "Nordic Semiconductor"},
    {0x0075, "Samsung"},
    {0x0087, "Garmin"},
    {0x009E, "Bose"},
    {0x00C4, "LG Electronics"},
    {0x00E0, "Google"},
    {0x012D, "Sony"},
    {0x0157, "Huami"},
    {0x0171, "Amazon"},
    {0x01AB, "Meta"},
    {0x01DA, "Logitech"},
    {0x027D, "Huawei"},
    {0x02E5, "Espressif"},
    {0x038F, "Xiaomi"},
    {0x0499, "Ruuvi"},
    {0xFFFF, "Test (unassigned)"},
};

static const BleIdName ble_services16[] = {
    {0x1800, "Generic Access"},
    {0x1801, "Generic Attribute"},
    {0x1802, "Immediate Alert"},
    {0x1803, "Link Loss"},
    {0x1804, "Tx Power"},
    {0x1805, "Current Time"},
    {0x180A, "Device Information"},
    {0x180D, "Heart Rate"},
    {0x180F, "Battery"},
    {0x1810, "Blood Pressure"},
    {0x1812, "HID"},
    {0x1816, "Cycling Speed/Cadence"},
    {0x1818, "Cycling Power"},
    {0x1819, "Location/Navigation"},
    {0x181A, "Environmental Sensing"},
    {0x181C, "User Data"},
    {0x181D, "Weight Scale"},
    {0x1826, "Fitness Machine"},
    {0xFD6F, "Exposure Notification"},
    {0xFE2C, "Google Fast Pair"},
    {0xFE9F, "Google"},
    {0xFEAA, "Eddystone"},
};

static const char* const ble_appearance_categories[] = {
    [1] = "Phone",
    [2] = "Computer",
    [3] = "Watch",
    [4] = "Clock",
    [5] = "Display",
    [6] = "Remote Control",
    [7] = "Eye-glasses",
    [8] = "Tag",
    [9] = "Keyring",
    [10] = "Media Player",
    [11] = "Barcode Scanner",
    [12] = "Thermometer",
    [13] = "Heart Rate Sensor",
    [14] = "Blood Pressure",
    [15] = "HID",
    [16] = "Glucose Meter",
    [17] = "Running/Walking Sensor",
    [18] = "Cycling",
    [37] = "Wearable Audio",
};

static const char* ble_id_lookup(const BleIdName* table, size_t count, uint16_t id) {
    for(size_t i = 0; i < count; i++) {
        if(table[i].id == id) return table[i].name;
    }
    return NULL;
}

const char* ble_company_name(uint16_t company_id) {
    return ble_id_lookup(ble_companies, COUNT_OF(ble_companies), company_id);
}

static uint32_t ble_ticks_to_ms(uint32_t ticks) {
    // 64-bit so long scans ("No limit") don't wrap after ~72 minutes
    return (uint64_t)ticks * 1000 / furi_kernel_get_tick_frequency();
}

/** Iterate AD structures. Calls cb for each well formed structure. */
typedef void (*BleAdCallback)(uint8_t type, const uint8_t* value, uint8_t len, void* context);

static void
    ble_ad_foreach(const uint8_t* data, uint8_t data_len, BleAdCallback cb, void* context) {
    size_t i = 0;
    while(i < data_len) {
        uint8_t len = data[i];
        if(len == 0) break; // Padding / early termination
        if(i + 1 + len > data_len) break; // Malformed, stop
        cb(data[i + 1], &data[i + 2], len - 1, context);
        i += 1 + len;
    }
}

typedef struct {
    char* out;
    size_t size;
    bool complete;
} BleNameCtx;

static void ble_name_cb(uint8_t type, const uint8_t* value, uint8_t len, void* context) {
    BleNameCtx* ctx = context;
    if(type != AD_NAME_COMPLETE && type != AD_NAME_SHORT) return;
    if(ctx->complete && type == AD_NAME_SHORT) return; // Prefer complete name
    size_t n = MIN((size_t)len, ctx->size - 1);
    for(size_t i = 0; i < n; i++) {
        uint8_t c = value[i];
        // Canvas fonts are ASCII only
        ctx->out[i] = (c >= 0x20 && c < 0x7F) ? (char)c : '?';
    }
    ctx->out[n] = '\0';
    if(type == AD_NAME_COMPLETE) ctx->complete = true;
}

static void ble_device_update_name(BleDevice* device) {
    char name[BLE_DEVICE_NAME_MAX] = {0};
    BleNameCtx ctx = {.out = name, .size = sizeof(name), .complete = false};
    if(device->has_adv) ble_ad_foreach(device->adv, device->adv_len, ble_name_cb, &ctx);
    if(device->has_rsp) ble_ad_foreach(device->rsp, device->rsp_len, ble_name_cb, &ctx);
    if(name[0]) {
        strlcpy(device->name, name, sizeof(device->name));
    }
}

void ble_device_list_reset(BleDeviceList* list) {
    furi_check(list);
    memset(list, 0, sizeof(BleDeviceList));
}

int32_t
    ble_device_list_find(const BleDeviceList* list, const uint8_t* address, uint8_t address_type) {
    furi_check(list);
    for(size_t i = 0; i < list->count; i++) {
        const BleDevice* d = &list->devices[i];
        if(d->address_type == address_type &&
           memcmp(d->address, address, GAP_MAC_ADDR_SIZE) == 0) {
            return i;
        }
    }
    return -1;
}

int32_t ble_device_list_update(BleDeviceList* list, const GapScanReport* report) {
    furi_check(list);
    furi_check(report);
    list->reports++;

    uint32_t now = furi_get_tick();
    int32_t index = ble_device_list_find(list, report->address, report->address_type);
    if(index < 0) {
        if(list->count < BLE_DEVICE_LIST_MAX) {
            index = list->count++;
        } else {
            // Replace the device that was not seen for the longest time
            size_t oldest = 0;
            for(size_t i = 1; i < list->count; i++) {
                if(list->devices[i].last_seen < list->devices[oldest].last_seen) oldest = i;
            }
            if(ble_ticks_to_ms(now - list->devices[oldest].last_seen) < BLE_DEVICE_STALE_MS) {
                list->dropped++;
                return -1;
            }
            index = oldest;
        }
        BleDevice* d = &list->devices[index];
        memset(d, 0, sizeof(BleDevice));
        memcpy(d->address, report->address, GAP_MAC_ADDR_SIZE);
        d->address_type = report->address_type;
        d->first_seen = now;
        d->rssi = BLE_DEVICE_RSSI_NONE; // Until a report carries an RSSI
        d->rssi_max = BLE_DEVICE_RSSI_NONE;
    }

    BleDevice* d = &list->devices[index];
    d->last_seen = now;
    d->count++;
    // 127 means RSSI not available
    if(report->rssi != 127) {
        d->rssi = report->rssi;
        if(report->rssi > d->rssi_max) d->rssi_max = report->rssi;
    }

    uint8_t len = MIN(report->data_len, (uint8_t)BLE_DEVICE_AD_MAX);
    if(report->type == GapScanReportTypeScanRsp) {
        d->has_rsp = true;
        d->rsp_len = len;
        memcpy(d->rsp, report->data, len);
    } else {
        d->has_adv = true;
        d->adv_type = report->type;
        d->adv_len = len;
        memcpy(d->adv, report->data, len);
    }
    ble_device_update_name(d);
    return index;
}

void ble_device_format_address(const BleDevice* device, char* out, size_t size) {
    const uint8_t* a = device->address;
    snprintf(out, size, "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
}

const char* ble_device_address_type_name(const BleDevice* device) {
    switch(device->address_type) {
    case 0x00:
        return "Public";
    case 0x01:
        // Random address sub type is in the two most significant bits
        switch(device->address[5] >> 6) {
        case 0x3:
            return "Random static";
        case 0x1:
            return "Random resolvable";
        case 0x0:
            return "Random non-resolv.";
        default:
            return "Random";
        }
    case 0x02:
        return "Public identity";
    case 0x03:
        return "Random identity";
    default:
        return "Unknown";
    }
}

bool ble_device_is_connectable(const BleDevice* device) {
    return device->has_adv && (device->adv_type == GapScanReportTypeAdvInd ||
                               device->adv_type == GapScanReportTypeAdvDirectInd);
}

const char* ble_adv_type_name(GapScanReportType type) {
    switch(type) {
    case GapScanReportTypeAdvInd:
        return "ADV_IND";
    case GapScanReportTypeAdvDirectInd:
        return "ADV_DIRECT_IND";
    case GapScanReportTypeAdvScanInd:
        return "ADV_SCAN_IND";
    case GapScanReportTypeAdvNonconnInd:
        return "ADV_NONCONN_IND";
    case GapScanReportTypeScanRsp:
        return "SCAN_RSP";
    default:
        return "?";
    }
}

typedef struct {
    bool found;
    uint16_t id;
} BleCompanyCtx;

static void ble_company_cb(uint8_t type, const uint8_t* value, uint8_t len, void* context) {
    BleCompanyCtx* ctx = context;
    if(ctx->found || type != AD_MANUFACTURER || len < 2) return;
    ctx->id = value[0] | (value[1] << 8);
    ctx->found = true;
}

bool ble_device_get_company_id(const BleDevice* device, uint16_t* company_id) {
    BleCompanyCtx ctx = {0};
    if(device->has_adv) ble_ad_foreach(device->adv, device->adv_len, ble_company_cb, &ctx);
    if(device->has_rsp) ble_ad_foreach(device->rsp, device->rsp_len, ble_company_cb, &ctx);
    if(ctx.found && company_id) *company_id = ctx.id;
    return ctx.found;
}

void ble_device_get_label(const BleDevice* device, char* out, size_t size) {
    if(device->name[0]) {
        strlcpy(out, device->name, size);
        return;
    }
    char address[18];
    ble_device_format_address(device, address, sizeof(address));
    uint16_t company_id;
    const char* company = NULL;
    if(ble_device_get_company_id(device, &company_id)) {
        company = ble_company_name(company_id);
    }
    if(company) {
        // Company name plus the last address bytes, e.g. "Apple ..DD:EE:FF"
        snprintf(out, size, "%s %s", company, &address[9]);
    } else {
        strlcpy(out, address, size);
    }
}

static void ble_append_hex(FuriString* out, const uint8_t* data, size_t len) {
    for(size_t i = 0; i < len; i++) {
        furi_string_cat_printf(out, "%02X%s", data[i], ((i % 8) == 7 && i + 1 < len) ? "\n" : " ");
    }
    furi_string_cat(out, "\n");
}

static void ble_append_uuid128(FuriString* out, const uint8_t* v) {
    // AD data is little endian, canonical form is big endian
    for(int i = 15; i >= 0; i--) {
        furi_string_cat_printf(out, "%02X", v[i]);
        if(i == 12 || i == 10 || i == 8 || i == 6) furi_string_cat(out, "-");
    }
    furi_string_cat(out, "\n");
}

static void ble_describe_cb(uint8_t type, const uint8_t* v, uint8_t len, void* context) {
    FuriString* out = context;
    switch(type) {
    case AD_FLAGS:
        if(len >= 1) {
            furi_string_cat_printf(out, "Flags: 0x%02X\n", v[0]);
            if(v[0] & 0x01) furi_string_cat(out, " LE Limited Discoverable\n");
            if(v[0] & 0x02) furi_string_cat(out, " LE General Discoverable\n");
            if(v[0] & 0x04) furi_string_cat(out, " BR/EDR not supported\n");
            if(v[0] & 0x18) furi_string_cat(out, " LE + BR/EDR capable\n");
        }
        break;
    case AD_UUID16_INCOMPL:
    case AD_UUID16_COMPL:
        furi_string_cat(out, "Services (16-bit):\n");
        for(uint8_t i = 0; i + 1 < len; i += 2) {
            uint16_t uuid = v[i] | (v[i + 1] << 8);
            const char* name = ble_id_lookup(ble_services16, COUNT_OF(ble_services16), uuid);
            furi_string_cat_printf(out, " %04X %s\n", uuid, name ? name : "");
        }
        break;
    case AD_UUID32_INCOMPL:
    case AD_UUID32_COMPL:
        furi_string_cat(out, "Services (32-bit):\n");
        for(uint8_t i = 0; i + 3 < len; i += 4) {
            furi_string_cat_printf(out, " %02X%02X%02X%02X\n", v[i + 3], v[i + 2], v[i + 1], v[i]);
        }
        break;
    case AD_UUID128_INCOMPL:
    case AD_UUID128_COMPL:
        furi_string_cat(out, "Services (128-bit):\n");
        for(uint8_t i = 0; i + 15 < len; i += 16) {
            furi_string_cat(out, " ");
            ble_append_uuid128(out, &v[i]);
        }
        break;
    case AD_NAME_SHORT:
    case AD_NAME_COMPLETE:
        // Already shown as device name
        break;
    case AD_TX_POWER:
        if(len >= 1) furi_string_cat_printf(out, "TX Power: %d dBm\n", (int8_t)v[0]);
        break;
    case AD_APPEARANCE:
        if(len >= 2) {
            uint16_t appearance = v[0] | (v[1] << 8);
            uint16_t category = appearance >> 6;
            const char* name = (category < COUNT_OF(ble_appearance_categories)) ?
                                   ble_appearance_categories[category] :
                                   NULL;
            furi_string_cat_printf(out, "Appearance: 0x%04X %s\n", appearance, name ? name : "");
        }
        break;
    case AD_SERVICE_DATA16:
        if(len >= 2) {
            uint16_t uuid = v[0] | (v[1] << 8);
            const char* name = ble_id_lookup(ble_services16, COUNT_OF(ble_services16), uuid);
            furi_string_cat_printf(out, "Service Data %04X %s:\n", uuid, name ? name : "");
            ble_append_hex(out, &v[2], len - 2);
        }
        break;
    case AD_SERVICE_DATA32:
        furi_string_cat(out, "Service Data (32-bit):\n");
        ble_append_hex(out, v, len);
        break;
    case AD_SERVICE_DATA128:
        furi_string_cat(out, "Service Data (128-bit):\n");
        ble_append_hex(out, v, len);
        break;
    case AD_URI:
        furi_string_cat(out, "URI (encoded):\n");
        ble_append_hex(out, v, len);
        break;
    case AD_MANUFACTURER:
        if(len >= 2) {
            uint16_t company_id = v[0] | (v[1] << 8);
            const char* company = ble_company_name(company_id);
            furi_string_cat_printf(
                out, "Manufacturer: %04X %s\n", company_id, company ? company : "");
            if(len > 2) ble_append_hex(out, &v[2], len - 2);
        }
        break;
    default:
        furi_string_cat_printf(out, "AD type 0x%02X:\n", type);
        ble_append_hex(out, v, len);
        break;
    }
}

void ble_device_describe(const BleDevice* device, FuriString* out) {
    furi_check(device);
    furi_check(out);

    char address[18];
    ble_device_format_address(device, address, sizeof(address));
    uint32_t now = furi_get_tick();

    furi_string_reset(out);
    furi_string_cat_printf(out, "\e#%s\n", device->name[0] ? device->name : "(no name)");
    furi_string_cat_printf(out, "MAC: %s\n", address);
    furi_string_cat_printf(out, "Addr: %s\n", ble_device_address_type_name(device));
    if(device->rssi_max == BLE_DEVICE_RSSI_NONE) {
        furi_string_cat(out, "RSSI: not reported\n");
    } else {
        furi_string_cat_printf(out, "RSSI: %d dBm (max %d)\n", device->rssi, device->rssi_max);
    }
    if(device->has_adv) {
        furi_string_cat_printf(
            out,
            "Type: %s\n%s\n",
            ble_adv_type_name(device->adv_type),
            ble_device_is_connectable(device) ? "Connectable" : "Not connectable");
    }
    furi_string_cat_printf(
        out,
        "Seen: %lu time%s, %lus ago\n",
        device->count,
        device->count == 1 ? "" : "s",
        ble_ticks_to_ms(now - device->last_seen) / 1000);

    if(device->has_adv) {
        furi_string_cat_printf(out, "\e#Advertising (%u B)\n", device->adv_len);
        ble_ad_foreach(device->adv, device->adv_len, ble_describe_cb, out);
        furi_string_cat(out, "Raw:\n");
        ble_append_hex(out, device->adv, device->adv_len);
    }
    if(device->has_rsp) {
        furi_string_cat_printf(out, "\e#Scan Response (%u B)\n", device->rsp_len);
        ble_ad_foreach(device->rsp, device->rsp_len, ble_describe_cb, out);
        furi_string_cat(out, "Raw:\n");
        ble_append_hex(out, device->rsp, device->rsp_len);
    } else {
        furi_string_cat(
            out,
            "\e#Scan Response\nNone received. It needs\nActive scan (BLE Settings)\nand not all devices reply.\n");
    }
}
