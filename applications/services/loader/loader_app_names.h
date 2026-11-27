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
#include <furi.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Version written to the saved main menu list.
 * 2: XTremum BLE section, 3: XTremum File Manager, 4: XTremum Diagnostics */
#define LOADER_MENU_LIST_VERSION 4

/** Current name of the BLE main menu section */
#define LOADER_BLE_APP_NAME "BLE"

/** Name of the XTremum File Manager main menu entry */
#define LOADER_FILE_MANAGER_APP_NAME "File Manager"

/** Name of the XTremum Diagnostics main menu entry */
#define LOADER_DIAGNOSTICS_APP_NAME "Diagnostics"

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

typedef void (*LoaderMenuListAddCallback)(FuriString* name, void* context);

/** Main menu sections added after the first list version, oldest first.
 * Each goes after the entry named in `after` (an earlier section can be that entry). */
typedef struct {
    uint8_t version; /**< First list version that has this section */
    const char* name;
    const char* after;
} LoaderMenuListSection;

static const LoaderMenuListSection loader_menu_list_sections[] = {
    {2, LOADER_BLE_APP_NAME, LOADER_BAD_USB_APP_NAME},
    {3, LOADER_FILE_MANAGER_APP_NAME, LOADER_BLE_APP_NAME},
    {4, LOADER_DIAGNOSTICS_APP_NAME, LOADER_FILE_MANAGER_APP_NAME},
};

/** State while reading a saved main menu list */
typedef struct {
    uint32_t version; /**< Version in the file header */
    uint32_t added; /**< Bit per loader_menu_list_sections entry already inserted */
} LoaderMenuListMigration;

/** Add one entry of a saved main menu list through add(), with its current name.
 *
 * Main menu sections newer than the list are inserted where they belong: BLE after
 * Bad USB, File Manager after BLE, Diagnostics after File Manager. If such a list
 * already names them they are skipped, so they are never added twice.
 *
 * @param line entry name, trimmed (may be modified)
 */
static inline void loader_menu_list_add_line(
    LoaderMenuListMigration* migration,
    FuriString* line,
    LoaderMenuListAddCallback add,
    void* context) {
    const char* current = loader_translate_legacy_app_name(furi_string_get_cstr(line));
    if(current != furi_string_get_cstr(line)) furi_string_set(line, current);

    for(size_t i = 0; i < COUNT_OF(loader_menu_list_sections); i++) {
        const LoaderMenuListSection* section = &loader_menu_list_sections[i];
        if(migration->version < section->version && furi_string_equal(line, section->name)) {
            return;
        }
    }
    add(line, context);

    // In table order, so a chain (BLE, then File Manager, ...) is inserted in one pass
    for(size_t i = 0; i < COUNT_OF(loader_menu_list_sections); i++) {
        const LoaderMenuListSection* section = &loader_menu_list_sections[i];
        if(migration->version < section->version && !(migration->added & (1UL << i)) &&
           furi_string_equal(line, section->after)) {
            furi_string_set(line, section->name);
            add(line, context);
            migration->added |= 1UL << i;
        }
    }
}

/** Add the new sections that found no place in the list (call after the last entry) */
static inline void loader_menu_list_finish(
    LoaderMenuListMigration* migration,
    FuriString* line,
    LoaderMenuListAddCallback add,
    void* context) {
    for(size_t i = 0; i < COUNT_OF(loader_menu_list_sections); i++) {
        const LoaderMenuListSection* section = &loader_menu_list_sections[i];
        if(migration->version < section->version && !(migration->added & (1UL << i))) {
            furi_string_set(line, section->name);
            add(line, context);
            migration->added |= 1UL << i;
        }
    }
}

#ifdef __cplusplus
}
#endif
