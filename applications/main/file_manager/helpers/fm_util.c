#include "fm_util.h"

#include <assets_icons.h>
#include <datetime/datetime.h>
#include <toolbox/path.h>

#define FM_JS_RUNNER_FAP  EXT_PATH("apps/assets/js_app.fap")
#define FM_WAV_PLAYER_FAP EXT_PATH("apps/Media/wav_player.fap")
#define FM_BADUSB_DIR     EXT_PATH("badusb")

typedef struct {
    const char* ext;
    FmFileType type;
} FmExtType;

static const FmExtType fm_ext_types[] = {
    {".sub", FmFileTypeSubGhz},   {".nfc", FmFileTypeNfc},      {".rfid", FmFileTypeRfid},
    {".ir", FmFileTypeInfrared},  {".ibtn", FmFileTypeIButton}, {".js", FmFileTypeJs},
    {".fap", FmFileTypeApp},      {".wav", FmFileTypeAudio},    {".fuf", FmFileTypeUpdate},
    {".txt", FmFileTypeText},     {".md", FmFileTypeText},      {".log", FmFileTypeText},
    {".csv", FmFileTypeText},     {".json", FmFileTypeText},    {".fmf", FmFileTypeText},
    {".ini", FmFileTypeText},     {".cfg", FmFileTypeText},     {".conf", FmFileTypeText},
    {".xml", FmFileTypeText},     {".yml", FmFileTypeText},     {".yaml", FmFileTypeText},
    {".html", FmFileTypeText},    {".py", FmFileTypeText},      {".sh", FmFileTypeText},
    {".dict", FmFileTypeText},    {".u2f", FmFileTypeText},     {".xr", FmFileTypeText},
    {".picopass", FmFileTypeNfc}, {".mag", FmFileTypeText},     {".psf", FmFileTypeSubGhz},
};

typedef struct {
    const Icon* icon;
    const char* name;
} FmTypeInfo;

static const FmTypeInfo fm_type_info[FmFileTypeCount] = {
    [FmFileTypeFolder] = {&I_dir_10px, "Folder"},
    [FmFileTypeSubGhz] = {&I_sub1_10px, "Sub-GHz signal"},
    [FmFileTypeNfc] = {&I_Nfc_10px, "NFC card"},
    [FmFileTypeRfid] = {&I_125_10px, "125 kHz RFID card"},
    [FmFileTypeInfrared] = {&I_ir_10px, "Infrared remote"},
    [FmFileTypeIButton] = {&I_ibutt_10px, "iButton key"},
    [FmFileTypeBadUsb] = {&I_badusb_10px, "Bad USB script"},
    [FmFileTypeJs] = {&I_js_script_10px, "JavaScript"},
    [FmFileTypeApp] = {&I_Apps_10px, "Application"},
    [FmFileTypeAudio] = {&I_music_10px, "Audio"},
    [FmFileTypeUpdate] = {&I_update_10px, "Update package"},
    [FmFileTypeText] = {&I_file_10px, "Text file"},
    [FmFileTypeUnknown] = {&I_unknown_10px, "File"},
};

FmFileType fm_file_type_detect(const char* path, bool is_dir) {
    if(is_dir) return FmFileTypeFolder;
    const char* ext = fm_path_extension(fm_path_basename(path));
    if(!ext[0]) return FmFileTypeUnknown;
    for(size_t i = 0; i < COUNT_OF(fm_ext_types); i++) {
        if(strcasecmp(ext, fm_ext_types[i].ext) == 0) {
            FmFileType type = fm_ext_types[i].type;
            // Scripts in the Bad USB folder open in Bad USB
            if(type == FmFileTypeText && strcasecmp(ext, ".txt") == 0 &&
               fm_path_is_inside(path, FM_BADUSB_DIR)) {
                type = FmFileTypeBadUsb;
            }
            return type;
        }
    }
    return FmFileTypeUnknown;
}

const Icon* fm_file_type_icon(FmFileType type) {
    if(type >= FmFileTypeCount) type = FmFileTypeUnknown;
    return fm_type_info[type].icon;
}

const char* fm_file_type_name(FmFileType type) {
    if(type >= FmFileTypeCount) type = FmFileTypeUnknown;
    return fm_type_info[type].name;
}

bool fm_file_type_app(FmFileType type, const char* path, FuriString* out) {
    const char* app = NULL;
    switch(type) {
    case FmFileTypeSubGhz:
        // .psf ProtoPirate files are not Sub-GHz app files
        if(strcasecmp(fm_path_extension(fm_path_basename(path)), ".sub") == 0) app = "Sub-GHz";
        break;
    case FmFileTypeNfc:
        if(strcasecmp(fm_path_extension(fm_path_basename(path)), ".nfc") == 0) app = "NFC";
        break;
    case FmFileTypeRfid:
        app = "125 kHz RFID";
        break;
    case FmFileTypeInfrared:
        app = "Infrared";
        break;
    case FmFileTypeIButton:
        app = "iButton";
        break;
    case FmFileTypeBadUsb:
        app = "Bad USB";
        break;
    case FmFileTypeApp:
        app = path;
        break;
    case FmFileTypeJs: {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        app = storage_file_exists(storage, FM_JS_RUNNER_FAP) ? FM_JS_RUNNER_FAP : "JS Runner";
        furi_record_close(RECORD_STORAGE);
        break;
    }
    case FmFileTypeAudio: {
        Storage* storage = furi_record_open(RECORD_STORAGE);
        if(storage_file_exists(storage, FM_WAV_PLAYER_FAP)) app = FM_WAV_PLAYER_FAP;
        furi_record_close(RECORD_STORAGE);
        break;
    }
    default:
        // Update packages are left to Archive / qFlipper on purpose: no accidental flashing
        break;
    }
    if(app && out) furi_string_set(out, app);
    return app != NULL;
}

void fm_format_size(uint64_t size, char* out, size_t out_size) {
    static const char units[] = {'K', 'M', 'G', 'T'};
    if(size < 1024) {
        snprintf(out, out_size, "%uB", (unsigned)size);
        return;
    }
    uint32_t unit = 0;
    uint64_t scaled = size * 10 / 1024; // tenths of the unit
    while(scaled >= 10240 && unit < COUNT_OF(units) - 1) {
        scaled /= 1024;
        unit++;
    }
    if(scaled < 100) {
        snprintf(
            out,
            out_size,
            "%u.%u%c",
            (unsigned)(scaled / 10),
            (unsigned)(scaled % 10),
            units[unit]);
    } else {
        snprintf(out, out_size, "%u%c", (unsigned)((scaled + 5) / 10), units[unit]);
    }
}

void fm_format_size_long(uint64_t size, FuriString* out) {
    char compact[12];
    fm_format_size(size, compact, sizeof(compact));
    if(size < 1024) {
        furi_string_printf(out, "%u bytes", (unsigned)size);
    } else if(size <= UINT32_MAX) {
        furi_string_printf(out, "%s (%lu bytes)", compact, (uint32_t)size);
    } else {
        furi_string_set(out, compact);
    }
}

void fm_format_time(uint32_t timestamp, FuriString* out) {
    if(!timestamp) {
        furi_string_set(out, "Unknown");
        return;
    }
    DateTime dt;
    datetime_timestamp_to_datetime(timestamp, &dt);
    furi_string_printf(
        out, "%04u-%02u-%02u %02u:%02u", dt.year, dt.month, dt.day, dt.hour, dt.minute);
}

const char* fm_path_basename(const char* path) {
    const char* slash = strrchr(path, '/');
    return slash ? slash + 1 : path;
}

const char* fm_path_extension(const char* name) {
    const char* dot = strrchr(name, '.');
    // ".hidden" has no extension
    if(!dot || dot == name) return "";
    return dot;
}

bool fm_path_is_inside(const char* path, const char* parent) {
    // FAT ignores case: /ext/Foo and /ext/foo are the same folder
    size_t len = strlen(parent);
    while(len > 1 && parent[len - 1] == '/')
        len--;
    if(strncasecmp(path, parent, len) != 0) return false;
    return path[len] == '\0' || path[len] == '/';
}

bool fm_name_is_valid(const char* name, FuriString* error) {
    size_t len = strlen(name);
    const char* reason = NULL;
    if(len == 0) {
        reason = "Name is empty";
    } else if(len > FM_NAME_MAX) {
        reason = "Name is too long";
    } else if(strcmp(name, ".") == 0 || strcmp(name, "..") == 0) {
        reason = "Reserved name";
    } else if(name[len - 1] == ' ' || name[len - 1] == '.') {
        reason = "Can't end with space or dot";
    } else {
        for(size_t i = 0; i < len; i++) {
            unsigned char c = name[i];
            if(c < 0x20 || strchr("/\\:*?\"<>|", c)) {
                reason = "Not allowed: / \\ : * ? \" < > |";
                break;
            }
        }
    }
    if(reason && error) furi_string_set(error, reason);
    return reason == NULL;
}

bool fm_unique_path(
    Storage* storage,
    const char* dir,
    const char* name,
    bool is_dir,
    FuriString* out) {
    path_concat(dir, name, out);
    if(!storage_common_exists(storage, furi_string_get_cstr(out))) return true;

    const char* ext = is_dir ? "" : fm_path_extension(name);
    size_t base_len = strlen(name) - strlen(ext);
    FuriString* candidate = furi_string_alloc();
    bool found = false;
    for(uint32_t i = 1; i < 100 && !found; i++) {
        furi_string_printf(candidate, "%.*s (%lu)%s", (int)base_len, name, i, ext);
        path_concat(dir, furi_string_get_cstr(candidate), out);
        found = !storage_common_exists(storage, furi_string_get_cstr(out));
    }
    furi_string_free(candidate);
    return found;
}

void fm_path_breadcrumb(const char* path, FuriString* out) {
    furi_string_set(out, "SD");
    if(!fm_path_is_inside(path, FM_ROOT)) {
        furi_string_set(out, path);
        return;
    }
    const char* p = path + strlen(FM_ROOT);
    while(*p == '/') {
        p++;
        const char* next = strchr(p, '/');
        size_t len = next ? (size_t)(next - p) : strlen(p);
        if(len) furi_string_cat_printf(out, " > %.*s", (int)len, p);
        p += len;
    }
}
