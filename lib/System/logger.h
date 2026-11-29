#pragma once
// =============================================================================
// logger.h — Module System: Serial Logger đơn giản
// Cung cấp macro LOG_INFO / LOG_WARN / LOG_ERROR có timestamp.
// Giai đoạn sau sẽ bổ sung stream qua WebSocket.
// =============================================================================

#include <Arduino.h>

// Mức độ log — tăng dần theo mức độ nghiêm trọng
enum class LogLevel : uint8_t {
    DEBUG = 0,
    INFO  = 1,
    WARN  = 2,
    ERROR = 3
};

class Logger {
public:
    // Đặt mức log tối thiểu — các mức thấp hơn sẽ bị bỏ qua
    static void setLevel(LogLevel level);

    // In log có timestamp (ms kể từ boot) và tag module
    static void log(LogLevel level, const char* module, const char* msg);
    static void logf(LogLevel level, const char* module, const char* fmt, ...);

private:
    static LogLevel _minLevel;
    static const char* levelStr(LogLevel level);
};

// --------------- Macro tiện dụng -------------------------------------------
// Dùng: LOG_INFO("Hardware", "MPU6050 OK, WHO_AM_I=0x68");
// Dùng: LOG_INFOF("Sensors", "Accel X: %.3f g", ax);

#define LOG_DEBUG(mod, msg)             Logger::log(LogLevel::DEBUG, mod, msg)
#define LOG_INFO(mod, msg)              Logger::log(LogLevel::INFO,  mod, msg)
#define LOG_WARN(mod, msg)              Logger::log(LogLevel::WARN,  mod, msg)
#define LOG_ERROR(mod, msg)             Logger::log(LogLevel::ERROR, mod, msg)

// Macro có format string — tên rõ ràng hơn, không cần tham số level
#define LOG_DEBUGF(mod, fmt, ...)   Logger::logf(LogLevel::DEBUG, mod, fmt, ##__VA_ARGS__)
#define LOG_INFOF(mod, fmt, ...)    Logger::logf(LogLevel::INFO,  mod, fmt, ##__VA_ARGS__)
#define LOG_WARNF(mod, fmt, ...)    Logger::logf(LogLevel::WARN,  mod, fmt, ##__VA_ARGS__)
#define LOG_ERRORF(mod, fmt, ...)   Logger::logf(LogLevel::ERROR, mod, fmt, ##__VA_ARGS__)
