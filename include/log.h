#ifndef LOG_H
#define LOG_H

int  log_init(const char *path);
void log_close(void);
void log_msg(const char *fmt, ...);

#endif