#include "ble_beacon.h"

#include <furi_hal_random.h>
#include <string.h>
#include <stdio.h>

#define TAG "BleBeacon"

const char* const ble_beacon_type_names[BleBeaconTypeCount] = {
    "Device Name",
    "iBeacon",
    "Eddystone URL",
    "Mfg Data",
};

// Calibrated TX power fields (RSSI at 1 m for iBeacon, at 0 m for Eddystone)
#define IBEACON_MEASURED_POWER  ((uint8_t) - 59)
#define EDDYSTONE_TX_POWER_0M   ((uint8_t) - 20)
#define EDDYSTONE_URL_MAX_BYTES (17)
// Bluetooth SIG: 0xFFFF is reserved for internal use / testing
#define TEST_COMPANY_ID         (0xFFFF)

void ble_beacon_config_defaults(BleBeaconConfig* config) {
    memset(config, 0, sizeof(BleBeaconConfig));
    config->type = BleBeaconTypeName;
    strlcpy(config->name, "XTremum Test", sizeof(config->name));
    // "XTRM" based test UUID: 5854524D-0000-4000-8000-000000000001
    const uint8_t uuid[16] = {
        0x58,
        0x54,
        0x52,
        0x4D,
        0x00,
        0x00,
        0x40,
        0x00,
        0x80,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x00,
        0x01};
    memcpy(config->uuid, uuid, sizeof(uuid));
    const uint8_t major_minor[4] = {0x00, 0x01, 0x00, 0x01};
    memcpy(config->major_minor, major_minor, sizeof(major_minor));
    strlcpy(config->url, "https://example.com", sizeof(config->url));
    for(uint8_t i = 0; i < BLE_BEACON_MFG_DATA_SIZE; i++) {
        config->mfg_data[i] = i + 1;
    }
}

static size_t ble_beacon_put_flags(uint8_t* out) {
    out[0] = 0x02; // Length
    out[1] = 0x01; // Flags
    out[2] = 0x06; // LE General Discoverable, BR/EDR not supported
    return 3;
}

// Eddystone-URL encoding: scheme prefix byte, then text with expansion codes
static int ble_beacon_encode_url(const char* url, uint8_t* out) {
    static const char* const schemes[] = {"http://www.", "https://www.", "http://", "https://"};
    static const char* const expansions[] = {
        ".com/",
        ".org/",
        ".edu/",
        ".net/",
        ".info/",
        ".biz/",
        ".gov/",
        ".com",
        ".org",
        ".edu",
        ".net",
        ".info",
        ".biz",
        ".gov",
    };

    size_t n = 0;
    uint8_t scheme = 0x03; // Default https://
    for(uint8_t i = 0; i < COUNT_OF(schemes); i++) {
        size_t len = strlen(schemes[i]);
        if(strncmp(url, schemes[i], len) == 0) {
            scheme = i;
            url += len;
            break;
        }
    }
    out[n++] = scheme;

    while(*url) {
        bool expanded = false;
        // Expansions with trailing slash come first, so they win over the short forms
        for(uint8_t i = 0; i < COUNT_OF(expansions); i++) {
            size_t len = strlen(expansions[i]);
            if(strncmp(url, expansions[i], len) == 0) {
                if(n >= 1 + EDDYSTONE_URL_MAX_BYTES) return -1;
                out[n++] = i;
                url += len;
                expanded = true;
                break;
            }
        }
        if(expanded) continue;
        uint8_t c = (uint8_t)*url++;
        if(c <= 0x20 || c >= 0x7F) return -1; // Not a valid URL character
        if(n >= 1 + EDDYSTONE_URL_MAX_BYTES) return -1;
        out[n++] = c;
    }
    return n;
}

uint8_t ble_beacon_build(const BleBeaconConfig* config, uint8_t* out) {
    furi_check(config);
    furi_check(out);
    uint8_t buf[EXTRA_BEACON_MAX_DATA_SIZE];
    size_t n = ble_beacon_put_flags(buf);

    switch(config->type) {
    case BleBeaconTypeName: {
        size_t len = strnlen(config->name, BLE_BEACON_NAME_MAX);
        if(len == 0) return 0;
        buf[n++] = 1 + len;
        buf[n++] = 0x09; // Complete Local Name
        memcpy(&buf[n], config->name, len);
        n += len;
    } break;

    case BleBeaconTypeIBeacon:
        buf[n++] = 0x1A; // Length
        buf[n++] = 0xFF; // Manufacturer Specific Data
        buf[n++] = 0x4C; // iBeacon format (company 0x004C)
        buf[n++] = 0x00;
        buf[n++] = 0x02; // iBeacon type
        buf[n++] = 0x15; // Remaining length
        memcpy(&buf[n], config->uuid, 16);
        n += 16;
        memcpy(&buf[n], config->major_minor, 4);
        n += 4;
        buf[n++] = IBEACON_MEASURED_POWER;
        break;

    case BleBeaconTypeEddystoneUrl: {
        uint8_t encoded[1 + EDDYSTONE_URL_MAX_BYTES];
        int len = ble_beacon_encode_url(config->url, encoded);
        if(len <= 1) return 0;
        // Complete list of 16-bit service UUIDs: 0xFEAA
        buf[n++] = 0x03;
        buf[n++] = 0x03;
        buf[n++] = 0xAA;
        buf[n++] = 0xFE;
        // Service data: 0xFEAA, frame type URL, TX power, encoded URL
        buf[n++] = 1 + 2 + 1 + 1 + len;
        buf[n++] = 0x16;
        buf[n++] = 0xAA;
        buf[n++] = 0xFE;
        buf[n++] = 0x10;
        buf[n++] = EDDYSTONE_TX_POWER_0M;
        memcpy(&buf[n], encoded, len);
        n += len;
    } break;

    case BleBeaconTypeManufacturer:
        buf[n++] = 1 + 2 + BLE_BEACON_MFG_DATA_SIZE;
        buf[n++] = 0xFF;
        buf[n++] = TEST_COMPANY_ID & 0xFF;
        buf[n++] = TEST_COMPANY_ID >> 8;
        memcpy(&buf[n], config->mfg_data, BLE_BEACON_MFG_DATA_SIZE);
        n += BLE_BEACON_MFG_DATA_SIZE;
        break;

    default:
        return 0;
    }

    furi_check(n <= EXTRA_BEACON_MAX_DATA_SIZE);
    memcpy(out, buf, n);
    return n;
}

void ble_beacon_summary(const BleBeaconConfig* config, FuriString* out) {
    switch(config->type) {
    case BleBeaconTypeName:
        furi_string_printf(out, "Name: %s", config->name);
        break;
    case BleBeaconTypeIBeacon:
        furi_string_printf(
            out,
            "iBeacon %02X%02X%02X%02X.. %u/%u",
            config->uuid[0],
            config->uuid[1],
            config->uuid[2],
            config->uuid[3],
            (config->major_minor[0] << 8) | config->major_minor[1],
            (config->major_minor[2] << 8) | config->major_minor[3]);
        break;
    case BleBeaconTypeEddystoneUrl:
        furi_string_printf(out, "URL: %s", config->url);
        break;
    case BleBeaconTypeManufacturer:
        furi_string_printf(out, "Mfg FFFF: ");
        for(uint8_t i = 0; i < BLE_BEACON_MFG_DATA_SIZE; i++) {
            furi_string_cat_printf(out, "%02X", config->mfg_data[i]);
        }
        break;
    default:
        furi_string_reset(out);
        break;
    }
}

void ble_beacon_session_init(BleBeaconSession* session) {
    memset(session, 0, sizeof(BleBeaconSession));
    furi_hal_random_fill_buf(session->address, sizeof(session->address));
    // Random static address: two most significant bits set (MSB is the last byte)
    session->address[EXTRA_BEACON_MAC_ADDR_SIZE - 1] |= 0xC0;
}

void ble_beacon_session_format_address(const BleBeaconSession* session, char* out, size_t size) {
    const uint8_t* a = session->address;
    snprintf(out, size, "%02X:%02X:%02X:%02X:%02X:%02X", a[5], a[4], a[3], a[2], a[1], a[0]);
}

static void ble_beacon_session_save_prev(BleBeaconSession* session) {
    if(session->saved) return;
    const GapExtraBeaconConfig* prev = furi_hal_bt_extra_beacon_get_config();
    session->prev_config_valid = (prev != NULL);
    if(prev) memcpy(&session->prev_config, prev, sizeof(GapExtraBeaconConfig));
    session->prev_data_len = furi_hal_bt_extra_beacon_get_data(session->prev_data);
    session->prev_active = furi_hal_bt_extra_beacon_is_active();
    session->saved = true;
}

bool ble_beacon_session_start(
    BleBeaconSession* session,
    const BleBeaconConfig* config,
    uint16_t interval_ms,
    GapAdvPowerLevelInd power) {
    furi_check(session);
    furi_check(config);

    uint8_t data[EXTRA_BEACON_MAX_DATA_SIZE];
    uint8_t len = ble_beacon_build(config, data);
    if(len == 0) {
        FURI_LOG_W(TAG, "Invalid beacon config");
        return false;
    }

    ble_beacon_session_save_prev(session);
    if(furi_hal_bt_extra_beacon_is_active()) {
        furi_hal_bt_extra_beacon_stop();
    }

    // Validated values only: invalid ones would trip furi_check in the firmware
    uint16_t min_interval = MAX(interval_ms, (uint16_t)BLE_BEACON_MIN_INTERVAL_MS);
    uint16_t max_interval = MIN(min_interval + min_interval / 4, 10240);
    GapExtraBeaconConfig beacon_config = {
        .min_adv_interval_ms = min_interval,
        .max_adv_interval_ms = max_interval,
        .adv_channel_map = GapAdvChannelMapAll,
        .adv_power_level = power,
        .address_type = GapAddressTypeRandom,
    };
    memcpy(beacon_config.address, session->address, sizeof(beacon_config.address));

    if(!furi_hal_bt_extra_beacon_set_config(&beacon_config)) {
        FURI_LOG_E(TAG, "Set config failed");
        return false;
    }
    if(!furi_hal_bt_extra_beacon_set_data(data, len)) {
        FURI_LOG_E(TAG, "Set data failed");
        return false;
    }
    if(!furi_hal_bt_extra_beacon_start()) {
        FURI_LOG_E(TAG, "Start failed");
        return false;
    }
    session->running = true;
    FURI_LOG_I(TAG, "Started, %u B every %u ms", len, min_interval);
    return true;
}

void ble_beacon_session_stop(BleBeaconSession* session) {
    furi_check(session);
    if(session->running) {
        if(furi_hal_bt_extra_beacon_is_active()) {
            furi_hal_bt_extra_beacon_stop();
        }
        session->running = false;
    }
    if(!session->saved) return;

    // Restore whatever was configured before (e.g. a background beacon of another app)
    if(furi_hal_bt_extra_beacon_is_active()) {
        furi_hal_bt_extra_beacon_stop();
    }
    if(session->prev_config_valid) {
        furi_hal_bt_extra_beacon_set_config(&session->prev_config);
    }
    // Also clears the test payload when nothing was set before (length 0)
    furi_hal_bt_extra_beacon_set_data(session->prev_data, session->prev_data_len);
    if(session->prev_active && session->prev_config_valid) {
        furi_hal_bt_extra_beacon_start();
    }
    session->saved = false;
    FURI_LOG_I(TAG, "Stopped, previous beacon state restored");
}
