#pragma once
// =============================================================================
// logger.h — Module System: Serial Logger (Compile-time Zero-Overhead)
//
// Khi ENABLE_SERIAL_LOG == 0 (chế độ bay thật), toàn bộ macro LOG_* được biên
// dịch thành no-op ((void)0): không tốn RAM/Flash cho chuỗi log, không chiếm
// thời gian UART trên Core 0/Core 1.
// =============================================================================

#include <Arduino.h>
#include "config.h"

enum class LogLevel : uint8_t {
    DEBUG = 0,
    INFO  = 1,
    WARN  = 2,
    ERROR = 3
};

class Logger {
public:
    static void setLevel(LogLevel level);
    static void log(LogLevel level, const char* module, const char* msg);
    static void logf(LogLevel level, const char* module, const char* fmt, ...);

private:
    static LogLevel _minLevel;
    static const char* levelStr(LogLevel level);
};

#if defined(ENABLE_SERIAL_LOG) && (ENABLE_SERIAL_LOG == 1)
    #define LOG_DEBUG(mod, msg)        Logger::log(LogLevel::DEBUG, mod, msg)
    #define LOG_INFO(mod, msg)         Logger::log(LogLevel::INFO,  mod, msg)
    #define LOG_WARN(mod, msg)         Logger::log(LogLevel::WARN,  mod, msg)
    #define LOG_ERROR(mod, msg)        Logger::log(LogLevel::ERROR, mod, msg)
    #define LOG_DEBUGF(mod, fmt, ...)  Logger::logf(LogLevel::DEBUG, mod, fmt, ##__VA_ARGS__)
    #define LOG_INFOF(mod, fmt, ...)   Logger::logf(LogLevel::INFO,  mod, fmt, ##__VA_ARGS__)
    #define LOG_WARNF(mod, fmt, ...)   Logger::logf(LogLevel::WARN,  mod, fmt, ##__VA_ARGS__)
    #define LOG_ERRORF(mod, fmt, ...)  Logger::logf(LogLevel::ERROR, mod, fmt, ##__VA_ARGS__)
#else
    #define LOG_DEBUG(mod, msg)        ((void)0)
    #define LOG_INFO(mod, msg)         ((void)0)
    #define LOG_WARN(mod, msg)         ((void)0)
    #define LOG_ERROR(mod, msg)        ((void)0)
    #define LOG_DEBUGF(mod, fmt, ...)  ((void)0)
    #define LOG_INFOF(mod, fmt, ...)   ((void)0)
    #define LOG_WARNF(mod, fmt, ...)   ((void)0)
    #define LOG_ERRORF(mod, fmt, ...)  ((void)0)
#endif
