#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "log.h"

static LogLevel current_level = LOG_LEVEL_WARN;

void log_set_level(LogLevel level) {
	current_level = level;
}

static const char *level_name(LogLevel level) {
	switch (level) {
		case LOG_LEVEL_DEBUG: return "DEBUG";
		case LOG_LEVEL_INFO:  return "INFO";
		case LOG_LEVEL_WARN:  return "WARN";
		case LOG_LEVEL_ERROR: return "ERROR";
		default:              return "?";
	}
}

static const char *basename_of(const char *path) {
	const char *s = strrchr(path, '/');
	return s ? s + 1 : path;
}

void log_print(LogLevel level, const char *file, int line, const char *func,
               const char *fmt, ...) {
	if (level < current_level) return;
	fprintf(stderr, "[%s] %s:%d %s: ", level_name(level), basename_of(file), line, func);
	va_list args;
	va_start(args, fmt);
	vfprintf(stderr, fmt, args);
	va_end(args);
	fputc('\n', stderr);
}

void log_bytes(LogLevel level, const char *file, int line, const char *func,
               const char *label, const uint8_t *buf, int n) {
	if (level < current_level) return;
	fprintf(stderr, "[%s] %s:%d %s: %s:", level_name(level), basename_of(file), line, func, label);
	for (int i = 0; i < n; i++) {
		fprintf(stderr, " %02x", buf[i]);
	}
	fputc('\n', stderr);
}
