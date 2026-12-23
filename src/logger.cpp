#include "waferguard/logger.hpp"

#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <iomanip>
#include <locale>
#include <sstream>

namespace waferguard {
namespace {

const char* level_name(LogLevel level) {
    switch (level) {
        case LogLevel::Info: return "info";
        case LogLevel::Warning: return "warning";
        case LogLevel::Error: return "error";
    }
    return "unknown";
}

std::string utc_timestamp() {
    using namespace std::chrono;
    const auto now = system_clock::now();
    const std::time_t seconds = system_clock::to_time_t(now);
    const auto ms = duration_cast<milliseconds>(now.time_since_epoch()).count() % 1000;
    std::tm tm{};
#ifdef _WIN32
    gmtime_s(&tm, &seconds);
#else
    gmtime_r(&seconds, &tm);
#endif
    std::ostringstream os;
    os << std::put_time(&tm, "%Y-%m-%dT%H:%M:%S") << '.' << std::setw(3) << std::setfill('0') << ms
       << 'Z';
    return os.str();
}

}  // namespace

std::string json_quote(std::string_view text) {
    std::string out = "\"";
    for (const char c : text) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (static_cast<unsigned char>(c) < 0x20) {
                    char buffer[7];
                    std::snprintf(buffer, sizeof buffer, "\\u%04x",
                                  static_cast<unsigned>(static_cast<unsigned char>(c)));
                    out += buffer;
                } else {
                    out += c;
                }
        }
    }
    return out + '"';
}

LogField::LogField(std::string_view k, std::string_view v) : key(k), json_value(json_quote(v)) {}

LogField::LogField(std::string_view k, double v) : key(k) {
    if (!std::isfinite(v)) {
        json_value = "null";  // JSON has no NaN or infinity
        return;
    }
    std::ostringstream os;
    os.imbue(std::locale::classic());
    os << std::setprecision(6) << v;
    json_value = os.str();
}

LogField::LogField(std::string_view k, bool v) : key(k), json_value(v ? "true" : "false") {}

void Logger::log(LogLevel level, std::string_view event, std::initializer_list<LogField> fields) {
    std::string body = ",\"level\":" + json_quote(level_name(level)) + ",\"event\":" +
                       json_quote(event);
    for (const LogField& field : fields) {
        body += "," + json_quote(field.key) + ":" + field.json_value;
    }
    body += "}\n";

    // Timestamp under the lock so file order matches time order.
    std::lock_guard<std::mutex> lock(mutex_);
    out_ << "{\"ts\":\"" << utc_timestamp() << '"' << body;
    out_.flush();
}

}  // namespace waferguard
