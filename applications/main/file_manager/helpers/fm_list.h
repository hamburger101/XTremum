#pragma once

#include "fm_util.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Most entries kept for one folder or one set of search results. Bigger folders are
 * shown partially (the list says so) instead of running out of memory. */
#define FM_LIST_MAX (1000)

typedef enum {
    FmSortName,
    FmSortSize,
    FmSortDate,
    FmSortType,
    FmSortCount,
} FmSort;

typedef enum {
    FmEntryFlagDir = (1 << 0),
    FmEntryFlagMarked = (1 << 1),
} FmEntryFlag;

typedef struct {
    char* name; /**< Relative to the list base; search results include sub folders */
    uint32_t size; /**< Bytes, files only (FAT32 files are below 4 GB) */
    uint32_t mtime; /**< Unix time, 0 if not loaded */
    uint8_t flags; /**< FmEntryFlag */
    uint8_t type; /**< FmFileType */
} FmEntry;

typedef struct {
    FmEntry* entries;
    size_t count;
    size_t capacity;
    size_t marked;
    bool truncated; /**< More items exist than FM_LIST_MAX */
} FmList;

void fm_list_init(FmList* list);

/** Free all entries */
void fm_list_clear(FmList* list);

/** Add an entry
 * @param base folder the name is relative to (used for type detection)
 * @return false if the list is full (truncated is set) or out of memory
 */
bool fm_list_add(
    FmList* list,
    const char* base,
    const char* name,
    bool is_dir,
    uint32_t size,
    uint32_t mtime);

/** Read a folder into the list (replacing its contents)
 * @param with_time also read modification times (one extra request per item)
 */
FS_Error
    fm_list_load(FmList* list, Storage* storage, const char* dir, bool show_hidden, bool with_time);

/** Sort: folders first, then by the given key */
void fm_list_sort(FmList* list, FmSort sort, bool descending);

/** Swap two lists (used to replace the shown list in one step) */
void fm_list_swap(FmList* a, FmList* b);

/** Index of an entry by name, or -1 */
int32_t fm_list_find(const FmList* list, const char* name);

/** Mark or unmark one entry */
void fm_list_set_marked(FmList* list, size_t index, bool marked);

/** Mark or unmark every entry */
void fm_list_mark_all(FmList* list, bool marked);

static inline bool fm_entry_is_dir(const FmEntry* entry) {
    return entry->flags & FmEntryFlagDir;
}

static inline bool fm_entry_is_marked(const FmEntry* entry) {
    return entry->flags & FmEntryFlagMarked;
}

#ifdef __cplusplus
}
#endif
