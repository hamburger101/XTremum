#pragma once

#include "fm_list.h"

#ifdef __cplusplus
extern "C" {
#endif

#define FM_SETTINGS_PATH  APP_DATA_PATH("settings")
#define FM_RECENT_PATH    APP_DATA_PATH("recent.txt")
#define FM_FAVORITES_PATH APP_DATA_PATH("favorites.txt")

#define FM_RECENT_MAX    (15)
#define FM_FAVORITES_MAX (30)

typedef struct {
    uint8_t sort; /**< FmSort */
    uint8_t sort_desc;
    uint8_t show_hidden;
    uint8_t reserved;
    char last_dir[256]; /**< Folder shown when the app was closed */
} FmSettings;

/** Load settings, or defaults if there are none / they are invalid */
void fm_settings_load(FmSettings* settings);

/** Save settings (skipped when nothing changed) */
void fm_settings_save(const FmSettings* settings);

/** Persistent list of paths: recent files and favorites */
typedef struct {
    FuriString** items;
    size_t count;
    size_t max;
} FmPathList;

void fm_path_list_init(FmPathList* list, size_t max);
void fm_path_list_free(FmPathList* list);

/** Load from a text file with one path per line (missing file = empty list) */
void fm_path_list_load(FmPathList* list, const char* file);

/** Save to a text file */
bool fm_path_list_save(const FmPathList* list, const char* file);

int32_t fm_path_list_find(const FmPathList* list, const char* path);

/** Add a path. An existing entry is moved. When full the entry at the other end is dropped.
 * @param front add at the start (recent files) instead of the end (favorites)
 */
void fm_path_list_add(FmPathList* list, const char* path, bool front);

/** Remove a path and everything inside it
 * @return true if something was removed
 */
bool fm_path_list_remove(FmPathList* list, const char* path);

/** Remove only this exact entry
 * @return true if it was in the list
 */
bool fm_path_list_remove_exact(FmPathList* list, const char* path);

/** Follow a rename / move: entries at or inside old_path are moved to new_path
 * @return true if something changed
 */
bool fm_path_list_rename(FmPathList* list, const char* old_path, const char* new_path);

#ifdef __cplusplus
}
#endif
