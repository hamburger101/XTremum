#include "fm_list.h"

#include <toolbox/path.h>

#define FM_LIST_INITIAL_CAPACITY (32)
// malloc never returns NULL on this firmware (it crashes instead), so stop adding
// entries while this much heap is still free for the GUI, the app and other services.
#define FM_LIST_HEAP_RESERVE     (16 * 1024)

static bool fm_list_heap_ok(size_t need, bool contiguous) {
    if(memmgr_get_free_heap() < need + FM_LIST_HEAP_RESERVE) return false;
    return !contiguous || memmgr_heap_get_max_free_block() >= need + 1024;
}

void fm_list_init(FmList* list) {
    memset(list, 0, sizeof(FmList));
}

void fm_list_clear(FmList* list) {
    for(size_t i = 0; i < list->count; i++) {
        free(list->entries[i].name);
    }
    free(list->entries);
    fm_list_init(list);
}

bool fm_list_add(
    FmList* list,
    const char* base,
    const char* name,
    bool is_dir,
    uint32_t size,
    uint32_t mtime) {
    if(list->count >= FM_LIST_MAX) {
        list->truncated = true;
        return false;
    }
    if(list->count == list->capacity) {
        size_t capacity = list->capacity ? list->capacity * 2 : FM_LIST_INITIAL_CAPACITY;
        if(capacity > FM_LIST_MAX) capacity = FM_LIST_MAX;
        if(!fm_list_heap_ok(capacity * sizeof(FmEntry), true)) {
            list->truncated = true;
            return false;
        }
        list->entries = realloc(list->entries, capacity * sizeof(FmEntry)); //-V701
        list->capacity = capacity;
    }
    if(!fm_list_heap_ok(strlen(name) + 1, false)) {
        list->truncated = true;
        return false;
    }

    FmEntry* entry = &list->entries[list->count];
    entry->name = strdup(name);
    entry->size = is_dir ? 0 : size;
    entry->mtime = mtime;
    entry->flags = is_dir ? FmEntryFlagDir : 0;

    FuriString* path = furi_string_alloc();
    path_concat(base, name, path);
    entry->type = fm_file_type_detect(furi_string_get_cstr(path), is_dir);
    furi_string_free(path);

    list->count++;
    return true;
}

FS_Error
    fm_list_load(FmList* list, Storage* storage, const char* dir, bool show_hidden, bool with_time) {
    fm_list_clear(list);
    File* file = storage_file_alloc(storage);
    FS_Error error = FSE_OK;
    char* name = malloc(FM_DIR_NAME_MAX);
    FuriString* path = furi_string_alloc();

    if(storage_dir_open(file, dir)) {
        FileInfo info;
        while(storage_dir_read(file, &info, name, FM_DIR_NAME_MAX)) {
            if(!show_hidden && name[0] == '.') continue;
            uint32_t mtime = 0;
            if(with_time) {
                path_concat(dir, name, path);
                if(storage_common_timestamp(storage, furi_string_get_cstr(path), &mtime) !=
                   FSE_OK) {
                    mtime = 0;
                }
            }
            if(!fm_list_add(list, dir, name, file_info_is_dir(&info), info.size, mtime)) {
                break;
            }
        }
    } else {
        error = storage_file_get_error(file);
        if(error == FSE_OK) error = FSE_INTERNAL;
    }
    storage_dir_close(file);

    furi_string_free(path);
    free(name);
    storage_file_free(file);
    return error;
}

static FmSort fm_sort_key;
static bool fm_sort_descending;

static int fm_entry_compare_name(const FmEntry* a, const FmEntry* b) {
    int result = strcasecmp(a->name, b->name);
    return result ? result : strcmp(a->name, b->name);
}

static int fm_entry_compare(const void* pa, const void* pb) {
    const FmEntry* a = pa;
    const FmEntry* b = pb;
    // Folders always come first, like qFlipper
    if(fm_entry_is_dir(a) != fm_entry_is_dir(b)) return fm_entry_is_dir(a) ? -1 : 1;

    int result = 0;
    switch(fm_sort_key) {
    case FmSortSize:
        result = (a->size > b->size) - (a->size < b->size);
        break;
    case FmSortDate:
        result = (a->mtime > b->mtime) - (a->mtime < b->mtime);
        break;
    case FmSortType:
        result = strcasecmp(
            fm_path_extension(fm_path_basename(a->name)),
            fm_path_extension(fm_path_basename(b->name)));
        break;
    default:
        break;
    }
    if(!result) result = fm_entry_compare_name(a, b);
    return fm_sort_descending ? -result : result;
}

void fm_list_sort(FmList* list, FmSort sort, bool descending) {
    if(list->count < 2) return;
    fm_sort_key = sort;
    fm_sort_descending = descending;
    // Shell sort (qsort is not available to apps). The comparison ends with the name,
    // so the order is the same however the entries were read.
    static const size_t gaps[] = {701, 301, 132, 57, 23, 10, 4, 1};
    FmEntry* entries = list->entries;
    for(size_t g = 0; g < COUNT_OF(gaps); g++) {
        size_t gap = gaps[g];
        for(size_t i = gap; i < list->count; i++) {
            FmEntry tmp = entries[i];
            size_t j = i;
            while(j >= gap && fm_entry_compare(&entries[j - gap], &tmp) > 0) {
                entries[j] = entries[j - gap];
                j -= gap;
            }
            entries[j] = tmp;
        }
    }
}

void fm_list_swap(FmList* a, FmList* b) {
    FmList tmp = *a;
    *a = *b;
    *b = tmp;
}

int32_t fm_list_find(const FmList* list, const char* name) {
    for(size_t i = 0; i < list->count; i++) {
        if(strcmp(list->entries[i].name, name) == 0) return i;
    }
    return -1;
}

void fm_list_set_marked(FmList* list, size_t index, bool marked) {
    if(index >= list->count) return;
    FmEntry* entry = &list->entries[index];
    if(fm_entry_is_marked(entry) == marked) return;
    if(marked) {
        entry->flags |= FmEntryFlagMarked;
        list->marked++;
    } else {
        entry->flags &= ~FmEntryFlagMarked;
        list->marked--;
    }
}

void fm_list_mark_all(FmList* list, bool marked) {
    for(size_t i = 0; i < list->count; i++) {
        fm_list_set_marked(list, i, marked);
    }
}
