#pragma once

#include <initializer_list>
#include <mutex>
#include <ostream>
#include <string>
#include <string_view>

namespace waferguard {

enum class LogLevel { Info, Warning, Error };

// A key with an already-encoded JSON value.
struct LogField {
    LogField(std::string_view k, std::string_view v);
    LogField(std::string_view k, const char* v) : LogField(k, std::string_view(v)) {}
    LogField(std::string_view k, double v);
    LogField(std::string_view k, bool v);

    std::string key;
    std::string json_value;
};

// Writes one JSON object per line. Thread-safe: lines never interleave.
class Logger {
public:
    explicit Logger(std::ostream& out) : out_(out) {}

    void log(LogLevel level, std::string_view event, std::initializer_list<LogField> fields = {});

private:
    std::mutex mutex_;
    std::ostream& out_;
};

std::string json_quote(std::string_view text);

}  // namespace waferguard
