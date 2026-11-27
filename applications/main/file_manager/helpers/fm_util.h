#pragma once

#include <furi.h>
#include <gui/icon.h>
#include <storage/storage.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Everything the File Manager can browse lives under the SD card */
#define FM_ROOT STORAGE_EXT_PATH_PREFIX

/** Longest file name accepted when renaming or creating a folder */
#define FM_NAME_MAX (96)

/** Buffer size for storage_dir_read() names (FAT long names are up to 255 chars) */
#define FM_DIR_NAME_MAX (256)

typedef enum {
    FmFileTypeFolder,
    FmFileTypeSubGhz,
    FmFileTypeNfc,
    FmFileTypeRfid,
    FmFileTypeInfrared,
    FmFileTypeIButton,
    FmFileTypeBadUsb,
    FmFileTypeJs,
    FmFileTypeApp,
    FmFileTypeAudio,
    FmFileTypeUpdate,
    FmFileTypeText,
    FmFileTypeUnknown,
    FmFileTypeCount,
} FmFileType;

/** Detect the type of an item from its name (and folder, for Bad USB scripts)
 * @param path full path of the item
 * @param is_dir whether the item is a folder
 */
FmFileType fm_file_type_detect(const char* path, bool is_dir);

/** 10x10 icon for a type */
const Icon* fm_file_type_icon(FmFileType type);

/** Short human readable type name, e.g. "Sub-GHz signal" */
const char* fm_file_type_name(FmFileType type);

/** Name or .fap path of the app that opens this type, NULL if none
 * @param path full path of the file (a .fap opens itself)
 * @param out receives the app name or path
 */
bool fm_file_type_app(FmFileType type, const char* path, FuriString* out);

/** Compact size for list columns: "512B", "1.2K", "34K", "5.6M", "1.9G" */
void fm_format_size(uint64_t size, char* out, size_t out_size);

/** Size for detail screens: "1.2 KB (1234 bytes)" */
void fm_format_size_long(uint64_t size, FuriString* out);

/** Format a unix timestamp as "YYYY-MM-DD HH:MM" (or "Unknown" for 0) */
void fm_format_time(uint32_t timestamp, FuriString* out);

/** Name part of a path (pointer into path) */
const char* fm_path_basename(const char* path);

/** Extension including the dot (pointer into name), or "" */
const char* fm_path_extension(const char* name);

/** Whether path equals parent or is somewhere inside it */
bool fm_path_is_inside(const char* path, const char* parent);

/** Check a new file / folder name. On failure error gets a short reason. */
bool fm_name_is_valid(const char* name, FuriString* error);

/** Build dir/name, or dir/"name (N).ext" if that already exists, so nothing is ever
 * overwritten.
 * @return false if no free name was found
 */
bool fm_unique_path(
    Storage* storage,
    const char* dir,
    const char* name,
    bool is_dir,
    FuriString* out);

/** Breadcrumb for a folder: "SD > subghz > remotes" (or "SD" for the root) */
void fm_path_breadcrumb(const char* path, FuriString* out);

#ifdef __cplusplus
}
#endif
