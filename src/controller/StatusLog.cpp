#include "StatusLog.h"

#include <algorithm>
#include <ctime>
#include <iomanip>
#include <sstream>

void StatusLog::push(LogLevel level, const std::string& text) {
    auto nowSys = std::chrono::system_clock::now();
    std::time_t rawTime = std::chrono::system_clock::to_time_t(nowSys);
    std::tm localTm{};
#ifdef _WIN32
    localtime_s(&localTm, &rawTime);
#else
    localtime_r(&rawTime, &localTm);
#endif

    std::ostringstream ts;
    ts << std::setfill('0')
       << std::setw(2) << localTm.tm_hour << ":"
       << std::setw(2) << localTm.tm_min << ":"
       << std::setw(2) << localTm.tm_sec;

    if (history.size() >= MAX_ENTRIES) {
        history.erase(history.begin());
    }

    LogEntry entry;
    entry.level = level;
    entry.timeText = ts.str();
    entry.createdAt = std::chrono::steady_clock::now();
    entry.message = text;
    history.push_back(std::move(entry));
}

const LogEntry* StatusLog::activeBanner(double displayDurationSec, float* outAlpha) const {
    if (history.empty()) {
        if (outAlpha) *outAlpha = 0.0f;
        return nullptr;
    }

    const LogEntry& last = history.back();
    double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - last.createdAt).count();
    if (elapsed >= displayDurationSec) {
        if (outAlpha) *outAlpha = 0.0f;
        return nullptr;
    }

    // Останні 0.8 с повідомлення згасає
    const double fadeDuration = 0.8;
    const double fadeStart = std::max(0.0, displayDurationSec - fadeDuration);
    float alpha = 1.0f;
    if (elapsed > fadeStart && fadeDuration > 1e-6) {
        alpha = static_cast<float>(std::clamp((displayDurationSec - elapsed) / fadeDuration, 0.0, 1.0));
    }

    if (outAlpha) *outAlpha = alpha;
    return &last;
}
