/**
 * @file loader_app_names.h
 * XTremum: app name compatibility helpers.
 *
 * Some main-menu apps were renamed in XTremum. Their old names may still be
 * stored in user data (main menu list, desktop keybinds) or sent by RPC
 * clients and scripts, so the loader keeps accepting them.
 *
 * Header-only so that external apps (e.g. the XTremum settings app) can use
 * the same mapping without extending the firmware API.
 */
#pragma once

#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Current name of the BLE main menu section */
#define LOADER_BLE_APP_NAME "BLE"

/** Current name of the Bad USB app (was "Bad KB" in Momentum) */
#define LOADER_BAD_USB_APP_NAME "Bad USB"

/** Current name of the firmware settings app (was "Momentum", before that "Xtreme") */
#define LOADER_FW_SETTINGS_APP_NAME "XTremum"

/** Translate a legacy app name to its current name
 *
 * @param name app name, as stored or received
 * @return current name, or the same pointer if the name is not a legacy name
 */
static inline const char* loader_translate_legacy_app_name(const char* name) {
    if(!strcmp(name, "Bad KB")) {
        return LOADER_BAD_USB_APP_NAME;
    } else if(!strcmp(name, "Momentum") || !strcmp(name, "Xtreme")) {
        return LOADER_FW_SETTINGS_APP_NAME;
    }
    return name;
}

#ifdef __cplusplus
}
#endif
