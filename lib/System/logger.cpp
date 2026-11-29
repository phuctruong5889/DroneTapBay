// =============================================================================
// logger.cpp — Hiện thực Logger
// =============================================================================

#include "logger.h"
#include <stdarg.h>

// Mặc định: in từ INFO trở lên (bỏ qua DEBUG khi không cần)
LogLevel Logger::_minLevel = LogLevel::INFO;

void Logger::setLevel(LogLevel level) {
    _minLevel = level;
}

const char* Logger::levelStr(LogLevel level) {
    switch (level) {
        case LogLevel::DEBUG: return "DBG";
        case LogLevel::INFO:  return "INF";
        case LogLevel::WARN:  return "WRN";
        case LogLevel::ERROR: return "ERR";
        default:              return "???";
    }
}

void Logger::log(LogLevel level, const char* module, const char* msg) {
    if (level < _minLevel) return;
    // Format: [timestamp_ms][LEVEL][Module] message
    Serial.printf("[%8lu][%s][%-12s] %s\n",
        millis(), levelStr(level), module, msg);
}

void Logger::logf(LogLevel level, const char* module, const char* fmt, ...) {
    if (level < _minLevel) return;

    char buf[256];
    va_list args;
    va_start(args, fmt);
    vsnprintf(buf, sizeof(buf), fmt, args);
    va_end(args);

    Serial.printf("[%8lu][%s][%-12s] %s\n",
        millis(), levelStr(level), module, buf);
}
