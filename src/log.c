#include "../include/log.h"

#include <stdarg.h>
#include <stdio.h>

static FILE *g_log = NULL;

/*
 * log_init - Open the optional log file used by log_msg().
 * path: file to append to, or NULL to log to the console only.
 * Returns 0 on success (including path == NULL), -1 if the file cannot be
 * opened.
 */
int log_init(const char *path) {
    if (path == NULL) {
        return 0;                 /* logging disabled, not an error */
    }
    g_log = fopen(path, "a");     /* append; use "w" to truncate each run */
    if (g_log == NULL) {
        perror("fopen");
        fprintf(stderr, "Failed to open log file: %s\n", path);
        return -1;
    }
    return 0;
}

/*
 * log_close - Close the log file if one is open.
 * Safe to call when no file was opened; subsequent log_msg() calls simply
 * go to the console only.
 */
void log_close(void) {
    if (g_log != NULL) {
        fclose(g_log);
        g_log = NULL;
    }
}

/*
 * log_msg - Print a printf-style message to stdout and, if configured, the log file.
 * fmt: printf format string.
 * ...: format arguments.
 *
 * Both destinations are flushed so output is visible immediately and the
 * log file stays consistent if the process is interrupted.
 */
void log_msg(const char *fmt, ...) {
    va_list ap, ap_copy;
    va_start(ap, fmt);

    /*
     * Each va_list can only be consumed once, and the message is formatted
     * twice (stdout and file), so keep a copy for the second pass.
     */
    va_copy(ap_copy, ap);

    vprintf(fmt, ap);
    fflush(stdout);               /* make console output immediate */
    if (g_log != NULL) {
        vfprintf(g_log, fmt, ap_copy);
        fflush(g_log);            /* make the log line durable */
    }

    va_end(ap_copy);
    va_end(ap);
}