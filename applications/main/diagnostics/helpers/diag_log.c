#include "diag_log.h"

#include <string.h>

#define DIAG_LOG_LINE  (96)
#define DIAG_LOG_KEEP  (24)
#define DIAG_LOG_QUEUE (8)

struct DiagLog {
    FuriLogHandler handler;
    FuriMessageQueue* queue;

    // Only touched by the log callback, which the log mutex serializes
    char line[DIAG_LOG_LINE];
    size_t line_len;
    bool in_escape;
    volatile uint32_t dropped;

    // App thread
    char lines[DIAG_LOG_KEEP][DIAG_LOG_LINE];
    size_t head;
    size_t count;
    uint32_t errors;
    uint32_t warnings;
};

static void diag_log_line_done(DiagLog* log) {
    while(log->line_len && log->line[log->line_len - 1] == ' ')
        log->line_len--;
    log->line[log->line_len] = '\0';
    if(strstr(log->line, "[E]") || strstr(log->line, "[W]")) {
        // No waiting here: this runs inside whichever thread is logging
        if(furi_message_queue_put(log->queue, log->line, 0) != FuriStatusOk) {
            log->dropped++;
        }
    }
    log->line_len = 0;
}

static void diag_log_callback(const uint8_t* data, size_t size, void* context) {
    // Keep this small: it runs on the stack of the thread that logs.
    DiagLog* log = context;
    for(size_t i = 0; i < size; i++) {
        uint8_t c = data[i];
        if(log->in_escape) {
            // Colour codes: ESC [ ... letter
            if((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) log->in_escape = false;
        } else if(c == 0x1B) {
            log->in_escape = true;
        } else if(c == '\n') {
            diag_log_line_done(log);
        } else if(c >= ' ' && log->line_len < DIAG_LOG_LINE - 1) {
            log->line[log->line_len++] = c;
        }
    }
}

DiagLog* diag_log_alloc(void) {
    DiagLog* log = malloc(sizeof(DiagLog));
    memset(log, 0, sizeof(DiagLog));
    log->queue = furi_message_queue_alloc(DIAG_LOG_QUEUE, DIAG_LOG_LINE);
    log->handler.callback = diag_log_callback;
    log->handler.context = log;
    furi_log_add_handler(log->handler);
    return log;
}

void diag_log_free(DiagLog* log) {
    // Takes the log mutex: no callback is running once this returns
    furi_log_remove_handler(log->handler);
    furi_message_queue_free(log->queue);
    free(log);
}

void diag_log_update(DiagLog* log) {
    char line[DIAG_LOG_LINE];
    while(furi_message_queue_get(log->queue, line, 0) == FuriStatusOk) {
        if(strstr(line, "[E]")) {
            log->errors++;
        } else {
            log->warnings++;
        }
        size_t slot = (log->head + log->count) % DIAG_LOG_KEEP;
        if(log->count == DIAG_LOG_KEEP) {
            log->head = (log->head + 1) % DIAG_LOG_KEEP;
        } else {
            log->count++;
        }
        strlcpy(log->lines[slot], line, DIAG_LOG_LINE);
    }
}

size_t diag_log_count(const DiagLog* log) {
    return log->count;
}

const char* diag_log_get(const DiagLog* log, size_t index) {
    if(index >= log->count) return "";
    return log->lines[(log->head + index) % DIAG_LOG_KEEP];
}

uint32_t diag_log_errors(const DiagLog* log) {
    return log->errors;
}

uint32_t diag_log_warnings(const DiagLog* log) {
    return log->warnings;
}

uint32_t diag_log_dropped(const DiagLog* log) {
    return log->dropped;
}
