#pragma once

#include <gui/view.h>
#include "../helpers/ble_device.h"
#include "../helpers/ble_settings.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct BleScannerView BleScannerView;

typedef enum {
    BleScannerViewEventSelect, /**< OK on a device */
    BleScannerViewEventRestart, /**< Right: restart a stopped scan */
} BleScannerViewEvent;

typedef void (*BleScannerViewCallback)(BleScannerViewEvent event, void* context);

BleScannerView* ble_scanner_view_alloc(void);
void ble_scanner_view_free(BleScannerView* view);
View* ble_scanner_view_get_view(BleScannerView* view);
void ble_scanner_view_set_callback(
    BleScannerView* view,
    BleScannerViewCallback callback,
    void* context);

/** Rebuild the visible list from the device list (filtered and sorted per settings)
 *
 * The selection follows the same device across updates.
 *
 * @param scanning      scan currently running
 * @param seconds_left  remaining scan time, 0 for no limit
 */
void ble_scanner_view_update(
    BleScannerView* view,
    const BleDeviceList* list,
    const BleSettings* settings,
    bool scanning,
    uint32_t seconds_left);

/** Reset selection to the top */
void ble_scanner_view_reset(BleScannerView* view);

/** Device list index of the selected row, -1 if none */
int32_t ble_scanner_view_get_selected(BleScannerView* view);

#ifdef __cplusplus
}
#endif
