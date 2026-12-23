#pragma once

#include <chrono>
#include <string>
#include <vector>

enum class LogLevel {
    Info,
    Success,
    Warning,
    Error
};

struct LogEntry {
    LogLevel level = LogLevel::Info;
    std::string timeText;                                 // HH:MM:SS
    std::chrono::steady_clock::time_point createdAt{};    // для згасання банера
    std::string message;
};

// Журнал повідомлень (статус-бар і вкладка Log)
class StatusLog {
private:
    static constexpr size_t MAX_ENTRIES = 200;
    std::vector<LogEntry> history;

    void push(LogLevel level, const std::string& text);

public:
    void info(const std::string& text)    { push(LogLevel::Info, text); }
    void success(const std::string& text) { push(LogLevel::Success, text); }
    void warning(const std::string& text) { push(LogLevel::Warning, text); }
    void error(const std::string& text)   { push(LogLevel::Error, text); }

    void clear() { history.clear(); }
    const std::vector<LogEntry>& entries() const { return history; }

    // Останнє повідомлення, якщо воно ще не згасло, і його прозорість
    const LogEntry* activeBanner(double displayDurationSec = 4.2, float* outAlpha = nullptr) const;
};
