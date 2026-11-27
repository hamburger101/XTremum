#pragma once

#include <furi.h>
#include <gui/gui.h>
#include <gui/view_dispatcher.h>
#include <gui/scene_manager.h>
#include <gui/modules/submenu.h>
#include <gui/modules/text_input.h>
#include <gui/modules/dialog_ex.h>
#include <gui/modules/widget.h>
#include <gui/modules/text_box.h>
#include <gui/modules/variable_item_list.h>
#include <storage/storage.h>
#include <loader/loader.h>

#include "helpers/fm_util.h"
#include "helpers/fm_list.h"
#include "helpers/fm_ops.h"
#include "helpers/fm_store.h"
#include "views/fm_browser_view.h"
#include "views/fm_progress_view.h"
#include "views/fm_storage_view.h"
#include "scenes/fm_scene.h"

#define TAG "FileManager"

/** Name the loader knows this app by (application.fam name) */
#define FM_APP_NAME "File Manager"

#define FM_TICK_MS (200)

typedef enum {
    FmViewBrowser,
    FmViewSubmenu,
    FmViewTextInput,
    FmViewDialogEx,
    FmViewProgress,
    FmViewWidget,
    FmViewTextBox,
    FmViewStorage,
    FmViewVarItemList,
} FmView;

typedef enum {
    FmEventBrowserBase = 0, // + FmBrowserEvent
    FmEventOpDone = 100,
    FmEventOpCancel,
    FmEventInputDone,
    FmEventDialogLeft,
    FmEventDialogRight,
    FmEventDialogCenter,
    FmEventAnalyze,
    FmEventItemBase = 1000, // + submenu index
} FmEvent;

typedef enum {
    FmInputRename,
    FmInputNewFolder,
    FmInputSearch,
} FmInputMode;

typedef enum {
    FmClipNone,
    FmClipCopy,
    FmClipCut,
} FmClipMode;

typedef struct {
    Gui* gui;
    Storage* storage;
    ViewDispatcher* view_dispatcher;
    SceneManager* scene_manager;

    FmBrowserView* browser;
    Submenu* submenu;
    TextInput* text_input;
    DialogEx* dialog_ex;
    FmProgressView* progress;
    Widget* widget;
    TextBox* text_box;
    FmStorageView* storage_view;
    VariableItemList* var_item_list;

    FmSettings settings;
    FuriString* dir; /**< Folder being browsed */
    FmList list; /**< Its contents */
    bool reload; /**< Read the folder again when the browser shows up */
    FuriString* select_after_reload; /**< Name to put the cursor on after reloading */
    int32_t select_index_after_reload; /**< Row to keep when there is no name (-1: top) */

    bool in_results; /**< Search results are shown instead of a folder */
    FmList results;
    FuriString* results_root;
    FuriString* query;
    bool results_truncated;
    bool results_stopped;

    FuriString** targets; /**< Items the next action applies to (full paths) */
    size_t target_count;

    FmClipMode clip_mode;
    FuriString** clip;
    size_t clip_count;

    FmOp* op;
    FmList analysis; /**< Storage view: what uses the space */
    bool analysis_done;

    FmPathList recent;
    FmPathList favorites;

    FmInputMode input_mode;
    char text_buf[FM_NAME_MAX + 1];
    FuriString* text; /**< Scratch / info / preview text */
    FuriString* message_header;
    FuriString* message_text;
    bool exit_after_message;
} FmApp;

/** List and folder the browser view currently works on */
FmList* fm_app_active_list(FmApp* app);
const char* fm_app_active_base(FmApp* app);

/** Full path of an entry of the active list */
void fm_app_entry_path(FmApp* app, size_t index, FuriString* out);

/** Read the current folder (walks up to an existing folder if it disappeared)
 * @param select name to put the cursor on, or NULL for the first row
 */
void fm_app_load_dir(FmApp* app, const char* select);

/** Show the current folder in the browser view (title, list, ".." row) */
void fm_app_show_dir(FmApp* app);

/** Go to a folder, or to the folder of a file with the file selected */
void fm_app_navigate(FmApp* app, const char* path, bool is_dir);

/** Collect the marked entries, or the selected one if none is marked, into targets
 * @return number of targets
 */
size_t fm_app_collect_targets(FmApp* app);
void fm_app_clear_targets(FmApp* app);

/** Unmark everything in the active list */
void fm_app_unmark_all(FmApp* app);

/** Start an operation on the targets and switch to the progress screen */
void fm_app_start_op(FmApp* app, FmOp* op);

/** Show a message screen */
void fm_app_show_message(FmApp* app, const char* header, const char* text);

/** Remember a file as recently opened */
void fm_app_add_recent(FmApp* app, const char* path);

/** Add or remove one favorite; shows a message when the list is full */
void fm_app_toggle_favorite(FmApp* app, const char* path);

/** Keep clipboard paths valid after a rename */
void fm_app_clip_rename(FmApp* app, const char* old_path, const char* new_path);

/** Hand a file to its app, then come back to the File Manager */
bool fm_app_open_in_app(FmApp* app, const char* path);

/** Build the info text for one file into app->text */
void fm_app_file_info(FmApp* app, const char* path);

/** Browser events that work the same in a folder and in search results */
bool fm_scene_browser_handle_common(FmApp* app, FmBrowserEvent event);

/** Build the preview text for one file into app->text
 * @return true for a hex dump (binary file)
 */
bool fm_app_file_preview(FmApp* app, const char* path);
