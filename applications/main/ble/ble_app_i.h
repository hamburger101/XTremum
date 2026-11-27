#pragma once

#include <furi.h>
#include <furi_hal_bt.h>

#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/variable_item_list.h>
#include <gui/modules/widget.h>
#include <gui/modules/text_input.h>
#include <gui/modules/byte_input.h>
#include <gui/modules/dialog_ex.h>
#include <notification/notification_messages.h>
#include <bt/bt_service/bt.h>
#include <bt/bt_service/bt_settings_api_i.h>
#include <storage/storage.h>

#include <stdio.h>
#include <string.h>

#include "scenes/ble_scene.h"
#include "views/ble_scanner_view.h"
#include "helpers/ble_device.h"
#include "helpers/ble_settings.h"
#include "helpers/ble_beacon.h"

#define BLE_SCAN_QUEUE_SIZE (48)

typedef enum {
    BleViewSubmenu,
    BleViewVarItemList,
    BleViewWidget,
    BleViewTextInput,
    BleViewByteInput,
    BleViewDialogEx,
    BleViewScanner,
} BleView;

typedef enum {
    // 0..BleStartIndexCount-1 are used by the start menu
    BleCustomEventScannerSelect = 100,
    BleCustomEventScannerRestart,
    BleCustomEventRefresh,
    BleCustomEventScanNow,
    BleCustomEventInputDone,
    BleCustomEventStartBeacon,
    BleCustomEventStopBeacon,
    BleCustomEventUnpair,
    BleCustomEventDialogLeft,
    BleCustomEventDialogRight,
    BleCustomEventDeviceListBase = 1000, // + device index
    BleCustomEventBeaconItemBase = 2000, // + beacon config row index
} BleCustomEvent;

/** Which beacon field the text / byte input scene edits */
typedef enum {
    BleBeaconFieldName,
    BleBeaconFieldUrl,
    BleBeaconFieldUuid,
    BleBeaconFieldMajorMinor,
    BleBeaconFieldMfgData,
} BleBeaconField;

typedef struct {
    Gui* gui;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;
    NotificationApp* notifications;
    Bt* bt;

    Submenu* submenu;
    VariableItemList* var_item_list;
    Widget* widget;
    TextInput* text_input;
    ByteInput* byte_input;
    DialogEx* dialog_ex;
    BleScannerView* scanner_view;

    BleSettings settings;
    BtSettings bt_settings;

    // Scanning
    BleDeviceList* devices;
    FuriMessageQueue* scan_queue;
    bool scanning;
    uint32_t scan_started; /**< Ticks */
    int32_t selected_device;
    uint8_t selected_address[GAP_MAC_ADDR_SIZE];
    uint8_t selected_address_type;

    // Test beacon
    BleBeaconConfig beacon;
    BleBeaconSession beacon_session;
    uint32_t beacon_started; /**< Ticks */
    BleBeaconField beacon_field;

    // Input buffers
    char text_buffer[BLE_BEACON_URL_MAX + 1];
    uint8_t byte_buffer[16];
    FuriString* text;
} BleApp;

/** Start scanning with the current settings. Clears the list if reset is set */
bool ble_app_scan_start(BleApp* app, bool reset);
/** Stop scanning */
void ble_app_scan_stop(BleApp* app);
/** Seconds left before the scan stops, 0 if no limit */
uint32_t ble_app_scan_seconds_left(BleApp* app);
/** Select a device by list index (remembers its address) */
void ble_app_select_device(BleApp* app, int32_t index);
/** Currently selected device, NULL if gone */
const BleDevice* ble_app_get_selected_device(BleApp* app);
