#pragma once

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <utility>
#include <vector>

// Текст для консолі: кольори, вирівняний блок назва - значення, рядок прогресу
// Лише рядки й числа, сам вивід у Console.h
namespace ConsoleText {

// Коди оформлення тексту (послідовності VT: ESC [ код m)
namespace Style {
    constexpr const char* Bold = "1";
    constexpr const char* Dim = "2";
    constexpr const char* Red = "31";
    constexpr const char* Green = "32";
    constexpr const char* Yellow = "33";
    constexpr const char* Cyan = "36";
    constexpr const char* BoldRed = "1;31";
    constexpr const char* BoldGreen = "1;32";
}

// Текст у кольорі, при enabled = false без змін
inline std::string paint(const std::string& text, const char* code, bool enabled) {
    if (!enabled || text.empty()) return text;
    return std::string("\x1b[") + code + "m" + text + "\x1b[0m";
}

// Тривалість: 7 с -> "0:07", 125 с -> "2:05", 3723 с -> "1:02:03"
inline std::string formatDuration(double seconds) {
    if (!(seconds >= 0.0)) seconds = 0.0; // від'ємне або NaN
    const long long total = static_cast<long long>(std::llround(seconds));
    const long long h = total / 3600, m = (total / 60) % 60, s = total % 60;
    char buf[32];
    if (h > 0) std::snprintf(buf, sizeof(buf), "%lld:%02lld:%02lld", h, m, s);
    else std::snprintf(buf, sizeof(buf), "%lld:%02lld", m, s);
    return buf;
}

// Скільки ще чекати: минулий час / зроблене * те, що лишилось
// -1, поки нічого не зроблено
inline double etaSeconds(int done, int total, double elapsedSeconds) {
    if (done <= 0 || total <= 0) return -1.0;
    if (done >= total) return 0.0;
    return elapsedSeconds / static_cast<double>(done) * static_cast<double>(total - done);
}

// Ширина тексту UTF-8 у знакомісцях: байти-продовження (10xxxxxx) не рахуються
inline size_t displayWidth(const std::string& text) {
    size_t n = 0;
    for (unsigned char c : text) {
        if ((c & 0xC0) != 0x80) ++n;
    }
    return n;
}

// Обрізати текст до ширини, в кінці "...". Літеру з кількох байтів не розрізає
inline std::string fitToWidth(const std::string& text, size_t width) {
    if (displayWidth(text) <= width) return text;
    if (width <= 3) return std::string(width, '.');
    std::string out;
    size_t n = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        const unsigned char c = static_cast<unsigned char>(text[i]);
        if ((c & 0xC0) != 0x80) {
            if (n == width - 3) break; // місце лишилось тільки на три крапки
            ++n;
        }
        out += text[i];
    }
    return out + "...";
}

// Текст без послідовностей кольору (ESC [ ... літера)
inline std::string stripCodes(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\x1b') {
            ++i; // '['
            while (i + 1 < text.size() && !(text[i + 1] >= '@' && text[i + 1] <= '~')) ++i;
            ++i; // остання літера послідовності
            continue;
        }
        out += text[i];
    }
    return out;
}

// Як fitToWidth, але для розфарбованого тексту: коди кольору місця не займають
// В кінці обрізаного "..." і скидання кольору
inline std::string fitPainted(const std::string& text, size_t width) {
    if (displayWidth(stripCodes(text)) <= width) return text;
    const size_t keep = (width > 3) ? width - 3 : 0;
    std::string out;
    size_t n = 0;
    for (size_t i = 0; i < text.size(); ++i) {
        if (text[i] == '\x1b') {
            const size_t from = i;
            ++i;
            while (i + 1 < text.size() && !(text[i + 1] >= '@' && text[i + 1] <= '~')) ++i;
            ++i;
            out += text.substr(from, i - from + 1);
            continue;
        }
        if ((static_cast<unsigned char>(text[i]) & 0xC0) != 0x80) {
            if (n == keep) break;
            ++n;
        }
        out += text[i];
    }
    return out + "\x1b[0m" + std::string(std::min<size_t>(3, width), '.');
}

// Смужка прогресу: заповнена й порожня частини окремо
struct ProgressBar {
    std::string filled;
    std::string empty;
};
inline ProgressBar progressBar(int done, int total, int cells) {
    ProgressBar bar;
    if (cells <= 0) return bar;
    const double fraction = (total > 0) ? std::clamp(static_cast<double>(done) / static_cast<double>(total), 0.0, 1.0) : 0.0;
    const int full = static_cast<int>(std::floor(fraction * cells + 1e-9));
    for (int i = 0; i < cells; ++i) {
        // "█" і "░": обидва знаки є в усіх шрифтах консолі Windows
        if (i < full) bar.filled += "\xE2\x96\x88";
        else bar.empty += "\xE2\x96\x91";
    }
    return bar;
}

// Числа прогресу одним рядком: "37/200  18 %  0:12 elapsed, about 0:53 left"
inline std::string progressNumbers(int done, int total, double elapsedSeconds) {
    const int percent = (total > 0) ? static_cast<int>(std::floor(100.0 * done / total + 1e-9)) : 0;
    std::string text = std::to_string(done) + "/" + std::to_string(total) + "  " + std::to_string(percent) + " %  "
                     + formatDuration(elapsedSeconds) + " elapsed";
    const double eta = etaSeconds(done, total, elapsedSeconds);
    if (eta >= 0.5) text += ", about " + formatDuration(eta) + " left"; // менше пів секунди - не показуємо "0:00 left"
    return text;
}

// Блок назва - значення: назви доповнюються пробілами до найдовшої
// Рядок із порожньою назвою - продовження попереднього значення
using Row = std::pair<std::string, std::string>;
// color - назви тьмяніші за значення
inline std::string alignedRows(const std::vector<Row>& rows, bool color = false, const std::string& indent = "  ") {
    size_t width = 0;
    for (const Row& r : rows) width = std::max(width, displayWidth(r.first));
    std::string out;
    for (const Row& r : rows) {
        out += indent + paint(r.first, Style::Dim, color) + std::string(width - displayWidth(r.first) + 2, ' ') + r.second + "\n";
    }
    return out;
}

// Число з фіксованою кількістю знаків після коми: fixedNumber(6.957, 2) -> "6.96"
inline std::string fixedNumber(double value, int decimals) {
    char buf[64];
    std::snprintf(buf, sizeof(buf), "%.*f", decimals, value);
    return buf;
}

// Розфарбувати довідку: заголовки жирні, ключі зліва кольорові
inline std::string paintHelp(const std::string& help, bool enabled) {
    if (!enabled) return help;
    std::string out;
    size_t start = 0;
    while (start < help.size()) {
        size_t end = help.find('\n', start);
        if (end == std::string::npos) end = help.size();
        const std::string line = help.substr(start, end - start);
        if (!line.empty() && line[0] != ' ' && line.back() == ':') {
            out += paint(line, Style::Bold, true);
        } else if (line.rfind("  --", 0) == 0) {
            // ключ і назва значення - до двох пробілів поспіль
            const size_t gap = line.find("  ", 2);
            if (gap == std::string::npos) out += "  " + paint(line.substr(2), Style::Cyan, true);
            else out += "  " + paint(line.substr(2, gap - 2), Style::Cyan, true) + line.substr(gap);
        } else {
            out += line;
        }
        if (end < help.size()) out += '\n';
        start = end + 1;
    }
    return out;
}

} // namespace ConsoleText
