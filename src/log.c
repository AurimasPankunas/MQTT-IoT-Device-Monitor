#include "../include/log.h"

#include <stdarg.h>
#include <stdio.h>

static FILE *g_log = NULL;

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

void log_close(void) {
    if (g_log != NULL) {
        fclose(g_log);
        g_log = NULL;
    }
}

void log_msg(const char *fmt, ...) {
    va_list ap, ap_copy;
    va_start(ap, fmt);
    va_copy(ap_copy, ap);         /* need a second copy for the file */

    vprintf(fmt, ap);
    fflush(stdout);               /* make console output immediate */
    if (g_log != NULL) {
        vfprintf(g_log, fmt, ap_copy);
        fflush(g_log);            /* make the log line durable */
    }

    va_end(ap_copy);
    va_end(ap);
}