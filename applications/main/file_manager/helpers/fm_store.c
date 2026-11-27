#include "fm_store.h"

#include <toolbox/saved_struct.h>
#include <toolbox/stream/file_stream.h>

#define TAG "FmStore"

#define FM_SETTINGS_MAGIC   (0x46)
#define FM_SETTINGS_VERSION (1)

static void fm_settings_defaults(FmSettings* settings) {
    memset(settings, 0, sizeof(FmSettings));
    settings->sort = FmSortName;
    strlcpy(settings->last_dir, FM_ROOT, sizeof(settings->last_dir));
}

void fm_settings_load(FmSettings* settings) {
    if(!saved_struct_load(
           FM_SETTINGS_PATH, settings, sizeof(FmSettings), FM_SETTINGS_MAGIC, FM_SETTINGS_VERSION)) {
        fm_settings_defaults(settings);
        return;
    }
    // Never trust what is on the card
    settings->last_dir[sizeof(settings->last_dir) - 1] = '\0';
    if(settings->sort >= FmSortCount) settings->sort = FmSortName;
    settings->sort_desc = !!settings->sort_desc;
    settings->show_hidden = !!settings->show_hidden;
    if(!fm_path_is_inside(settings->last_dir, FM_ROOT)) {
        strlcpy(settings->last_dir, FM_ROOT, sizeof(settings->last_dir));
    }
}

void fm_settings_save(const FmSettings* settings) {
    FmSettings stored;
    if(saved_struct_load(
           FM_SETTINGS_PATH, &stored, sizeof(FmSettings), FM_SETTINGS_MAGIC, FM_SETTINGS_VERSION) &&
       memcmp(&stored, settings, sizeof(FmSettings)) == 0) {
        return; // Unchanged: spare the SD card a write
    }
    if(!saved_struct_save(
           FM_SETTINGS_PATH, settings, sizeof(FmSettings), FM_SETTINGS_MAGIC, FM_SETTINGS_VERSION)) {
        FURI_LOG_E(TAG, "Settings save failed");
    }
}

void fm_path_list_init(FmPathList* list, size_t max) {
    list->items = malloc(sizeof(FuriString*) * max);
    list->count = 0;
    list->max = max;
}

void fm_path_list_free(FmPathList* list) {
    for(size_t i = 0; i < list->count; i++) {
        furi_string_free(list->items[i]);
    }
    free(list->items);
    list->items = NULL;
    list->count = 0;
}

void fm_path_list_load(FmPathList* list, const char* file) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);
    FuriString* line = furi_string_alloc();
    if(file_stream_open(stream, file, FSAM_READ, FSOM_OPEN_EXISTING)) {
        while(list->count < list->max && stream_read_line(stream, line)) {
            furi_string_trim(line);
            // Only absolute SD card paths, no duplicates
            if(!fm_path_is_inside(furi_string_get_cstr(line), FM_ROOT)) continue;
            if(fm_path_list_find(list, furi_string_get_cstr(line)) >= 0) continue;
            list->items[list->count++] = furi_string_alloc_set(line);
        }
    }
    file_stream_close(stream);
    furi_string_free(line);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
}

bool fm_path_list_save(const FmPathList* list, const char* file) {
    Storage* storage = furi_record_open(RECORD_STORAGE);
    Stream* stream = file_stream_alloc(storage);
    bool ok = file_stream_open(stream, file, FSAM_WRITE, FSOM_CREATE_ALWAYS);
    for(size_t i = 0; ok && i < list->count; i++) {
        ok = stream_write_format(stream, "%s\n", furi_string_get_cstr(list->items[i])) > 0;
    }
    file_stream_close(stream);
    stream_free(stream);
    furi_record_close(RECORD_STORAGE);
    if(!ok) FURI_LOG_E(TAG, "Can't save %s", file);
    return ok;
}

int32_t fm_path_list_find(const FmPathList* list, const char* path) {
    for(size_t i = 0; i < list->count; i++) {
        if(furi_string_equal_str(list->items[i], path)) return i;
    }
    return -1;
}

static void fm_path_list_remove_at(FmPathList* list, size_t index) {
    furi_string_free(list->items[index]);
    memmove(
        &list->items[index],
        &list->items[index + 1],
        (list->count - index - 1) * sizeof(FuriString*));
    list->count--;
}

void fm_path_list_add(FmPathList* list, const char* path, bool front) {
    int32_t existing = fm_path_list_find(list, path);
    if(existing >= 0) fm_path_list_remove_at(list, existing);
    if(list->count == list->max) {
        fm_path_list_remove_at(list, front ? list->count - 1 : 0);
    }
    FuriString* item = furi_string_alloc_set(path);
    if(front) {
        memmove(&list->items[1], &list->items[0], list->count * sizeof(FuriString*));
        list->items[0] = item;
    } else {
        list->items[list->count] = item;
    }
    list->count++;
}

bool fm_path_list_remove(FmPathList* list, const char* path) {
    bool changed = false;
    for(size_t i = 0; i < list->count;) {
        if(fm_path_is_inside(furi_string_get_cstr(list->items[i]), path)) {
            fm_path_list_remove_at(list, i);
            changed = true;
        } else {
            i++;
        }
    }
    return changed;
}

bool fm_path_list_remove_exact(FmPathList* list, const char* path) {
    int32_t index = fm_path_list_find(list, path);
    if(index < 0) return false;
    fm_path_list_remove_at(list, index);
    return true;
}

bool fm_path_list_rename(FmPathList* list, const char* old_path, const char* new_path) {
    bool changed = false;
    size_t old_len = strlen(old_path);
    for(size_t i = 0; i < list->count; i++) {
        if(fm_path_is_inside(furi_string_get_cstr(list->items[i]), old_path)) {
            furi_string_replace_at(list->items[i], 0, old_len, new_path);
            changed = true;
        }
    }
    return changed;
}
