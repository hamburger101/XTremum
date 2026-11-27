#pragma once

#include <furi.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Keeps the warning and error lines the firmware logs while Diagnostics is open.
 *
 * The firmware writes its log only to the serial console; there is no log file.
 * This listens to the same output (like the CLI "log" command) without changing
 * the log level or anything else.
 */
typedef struct DiagLog DiagLog;

DiagLog* diag_log_alloc(void);
void diag_log_free(DiagLog* log);

/** Move new lines into the list (call from the app thread) */
void diag_log_update(DiagLog* log);

/** Lines kept, oldest first */
size_t diag_log_count(const DiagLog* log);
const char* diag_log_get(const DiagLog* log, size_t index);

uint32_t diag_log_errors(const DiagLog* log);
uint32_t diag_log_warnings(const DiagLog* log);
/** Lines that came too fast to keep */
uint32_t diag_log_dropped(const DiagLog* log);

#ifdef __cplusplus
}
#endif
