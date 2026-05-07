#ifndef LOG_H
#define LOG_H

#include <stdint.h>

typedef enum {
	LOG_LEVEL_DEBUG = 0,
	LOG_LEVEL_INFO  = 1,
	LOG_LEVEL_WARN  = 2,
	LOG_LEVEL_ERROR = 3,
	LOG_LEVEL_NONE  = 4
} LogLevel;

void log_set_level(LogLevel level);
void log_print(LogLevel level, const char *file, int line, const char *func, const char *fmt, ...);
void log_bytes(LogLevel level, const char *file, int line, const char *func, const char *label, const uint8_t *buf, int n);

#define log_debug(...)             log_print(LOG_LEVEL_DEBUG, __FILE__, __LINE__, __func__, __VA_ARGS__)
#define log_info(...)              log_print(LOG_LEVEL_INFO,  __FILE__, __LINE__, __func__, __VA_ARGS__)
#define log_warn(...)              log_print(LOG_LEVEL_WARN,  __FILE__, __LINE__, __func__, __VA_ARGS__)
#define log_error(...)             log_print(LOG_LEVEL_ERROR, __FILE__, __LINE__, __func__, __VA_ARGS__)
#define log_debug_bytes(lbl, b, n) log_bytes(LOG_LEVEL_DEBUG, __FILE__, __LINE__, __func__, (lbl), (const uint8_t *)(b), (n))
#define log_warn_bytes(lbl, b, n)  log_bytes(LOG_LEVEL_WARN,  __FILE__, __LINE__, __func__, (lbl), (const uint8_t *)(b), (n))

#endif
