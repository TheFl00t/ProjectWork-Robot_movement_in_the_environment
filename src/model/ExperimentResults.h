#pragma once

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <sstream>
#include <string>
#include <vector>

#include "ChartAxis.h"
#include "TextOrder.h"

// Результати одного запуску: таблиця runs.csv і те, що з неї рахує вкладка Results

// Один рядок runs.csv
struct ResultRun {
    int run = 0;                      // з одиниці
    int group = 0;                    // з нуля
    std::vector<std::string> params;  // у порядку ResultSet::paramKeys
    std::string route;
    int repeat = 0;
    double startX = 0.0, startY = 0.0, startHeadingDeg = 0.0;
    std::string outcome;              // arrived / timeout / blocked, found / not_found
    bool ok = false;                  // вдалий заїзд: входить у статистику групи
    std::vector<double> metrics;      // у порядку ResultSet::metricKeys
};

struct ResultSet {
    // довідка про запуск (run_info.json)
    std::string experimentName;
    std::string mapFile;
    bool drive = true;
    int plannedRuns = 0;       // 0 = невідомо
    bool cancelled = false;
    double durationS = -1.0;   // реальний час запуску, с (-1 = невідомо)
    std::vector<std::string> warnings;

    std::vector<std::string> paramKeys;   // стовпці параметрів перебору
    std::vector<std::string> metricKeys;  // числові стовпці після outcome
    std::vector<ResultRun> runs;

    int failedRuns() const {
        int n = 0;
        for (const ResultRun& r : runs) if (!r.ok) ++n;
        return n;
    }
    int metricIndex(const std::string& key) const {
        for (size_t i = 0; i < metricKeys.size(); ++i) if (metricKeys[i] == key) return static_cast<int>(i);
        return -1;
    }
};

// Опис числового стовпця
struct ResultMetricInfo {
    const char* key;
    const char* label;
    int better;       // -1: менше = краще, +1: більше = краще, 0: не порівнюється
    int decimals;
    const char* tip;
};

inline const ResultMetricInfo& resultMetricInfo(const std::string& key) {
    static const ResultMetricInfo table[] = {
        { "time_s",           "Time, s",        -1, 2, "Time of the run (simulation time)." },
        { "driven_px",        "Driven, px",     -1, 1, "Distance the robot really drove." },
        { "planned_px",       "Planned, px",    -1, 1, "Length of the planned paths to all goals." },
        { "avg_speed",        "Speed, px/s",    +1, 1, "Average speed while moving (waits at points are not counted)." },
        { "contacts",         "Contacts",       -1, 0, "How many times the robot touched an obstacle." },
        { "backoffs",         "Back-offs",      -1, 0, "How many times the autopilot backed off after a contact." },
        { "min_clearance_px", "Min gap, px",    +1, 2, "Smallest distance from the robot body to an obstacle." },
        { "cte_rms_px",       "CTE RMS, px",    -1, 2, "Cross-track error: RMS distance from the planned path." },
        { "cte_max_px",       "CTE max, px",    -1, 2, "Cross-track error: largest distance from the planned path." },
        { "replans",          "Re-plans",       -1, 0, "How many times the path was planned again." },
        { "expanded",         "Expanded",       -1, 0, "Cells processed by the path search." },
        { "goals_reached",    "Goals",          +1, 0, "Waypoints reached." },
        { "goals_total",      "Goals total",     0, 0, "Waypoints of the route." },
        { "wait_s",           "Wait, s",         0, 2, "Time spent waiting at waypoints." },
        { "plan_ms",          "Plan, ms",       -1, 3, "Time of all path searches of the run. Depends on the computer." },
        { "length_px",        "Length, px",     -1, 1, "Length of the found path." },
        { "points",           "Points",         -1, 0, "Points of the found path." },
        { "turn_deg",         "Turns, deg",     -1, 1, "Sum of the turn angles of the path." },
        { "search_ms",        "Search, ms",     -1, 4, "Search time (median of the repeats). Depends on the computer." },
    };
    for (const ResultMetricInfo& info : table) if (key == info.key) return info;
    static const ResultMetricInfo unknown = { "", "", 0, 2, "" };
    return unknown;
}

inline std::string resultMetricLabel(const std::string& key) {
    const ResultMetricInfo& info = resultMetricInfo(key);
    return info.label[0] ? std::string(info.label) : key;
}

inline std::string formatResultNumber(double value, int decimals) {
    std::ostringstream ss;
    ss.setf(std::ios::fixed);
    ss.precision(std::max(0, decimals));
    ss << value;
    return ss.str();
}

// Порівняння з еталоном: ratio = value / base, percent = (ratio - 1) * 100
// 2720 проти 1480 -> "x1.84", "+84 %". Еталон 0 -> "-"
enum class RatioFormat { Times, Percent, Both };

inline std::string resultRatioText(double value, double base, RatioFormat format) {
    if (std::abs(base) < 1e-12) return "-";
    const double ratio = value / base;
    const double percent = (ratio - 1.0) * 100.0;
    const std::string times = "x" + formatResultNumber(ratio, 2);
    const std::string pct = std::string(percent >= 0.0 ? "+" : "") + formatResultNumber(percent, std::abs(percent) < 10.0 ? 1 : 0) + " %";
    if (format == RatioFormat::Times) return times;
    if (format == RatioFormat::Percent) return pct;
    return times + " (" + pct + ")";
}

inline std::vector<std::string> splitCsvLine(const std::string& line) {
    std::vector<std::string> out;
    std::string cell;
    for (char c : line) {
        if (c == ',') { out.push_back(cell); cell.clear(); }
        else if (c != '\r') cell += c;
    }
    out.push_back(cell);
    return out;
}

inline bool resultTextToNumber(const std::string& text, double& out) {
    if (text.empty()) return false;
    char* end = nullptr;
    out = std::strtod(text.c_str(), &end);
    return end != text.c_str() && *end == '\0';
}

// числа як числа (8 < 10), назви у природному порядку ("pair 2" < "pair 10")
inline bool resultTextLess(const std::string& a, const std::string& b) {
    double x = 0.0, y = 0.0;
    if (resultTextToNumber(a, x) && resultTextToNumber(b, y)) return x < y;
    return naturalTextLess(a, b);
}

// Розбір runs.csv: параметри перебору - усе між group і route,
// числа - усе після outcome
inline bool parseRunsCsv(const std::string& text, ResultSet& out, std::string& error) {
    out.paramKeys.clear();
    out.metricKeys.clear();
    out.runs.clear();
    error.clear();

    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line)) { error = "runs.csv is empty"; return false; }
    const std::vector<std::string> head = splitCsvLine(line);
    int routeCol = -1, outcomeCol = -1;
    for (size_t i = 0; i < head.size(); ++i) {
        if (head[i] == "route" && routeCol < 0) routeCol = static_cast<int>(i);
        if (head[i] == "outcome" && outcomeCol < 0) outcomeCol = static_cast<int>(i);
    }
    if (head.size() < 9 || head[0] != "run" || head[1] != "group" || routeCol < 2 || outcomeCol != routeCol + 5) {
        error = "runs.csv has an unknown header";
        return false;
    }
    for (int i = 2; i < routeCol; ++i) out.paramKeys.push_back(head[static_cast<size_t>(i)]);
    for (size_t i = static_cast<size_t>(outcomeCol) + 1; i < head.size(); ++i) out.metricKeys.push_back(head[i]);

    while (std::getline(in, line)) {
        if (line.empty() || line == "\r") continue;
        const std::vector<std::string> cells = splitCsvLine(line);
        if (cells.size() != head.size()) continue; // обірваний рядок (програму закрили посеред запису)
        ResultRun r;
        r.run = std::atoi(cells[0].c_str());
        r.group = std::atoi(cells[1].c_str());
        for (int i = 2; i < routeCol; ++i) r.params.push_back(cells[static_cast<size_t>(i)]);
        const size_t rc = static_cast<size_t>(routeCol);
        r.route = cells[rc];
        r.repeat = std::atoi(cells[rc + 1].c_str());
        r.startX = std::atof(cells[rc + 2].c_str());
        r.startY = std::atof(cells[rc + 3].c_str());
        r.startHeadingDeg = std::atof(cells[rc + 4].c_str());
        r.outcome = cells[rc + 5];
        r.ok = (r.outcome == "arrived" || r.outcome == "found");
        for (size_t i = rc + 6; i < cells.size(); ++i) r.metrics.push_back(std::atof(cells[i].c_str()));
        out.runs.push_back(r);
    }
    return true;
}

// --- Статистика ---------------------------------------------------------------------------------

enum class ResultStat { Mean, Median, Min, Max, Spread };

inline const char* resultStatName(ResultStat stat) {
    switch (stat) {
        case ResultStat::Mean:   return "Mean";
        case ResultStat::Median: return "Median";
        case ResultStat::Min:    return "Min";
        case ResultStat::Max:    return "Max";
        case ResultStat::Spread: return "Spread (std dev)";
    }
    return "";
}

// Spread = стандартне відхилення: корінь із середнього квадрата відхилень від середнього
// порожній набір дає 0
inline double resultStatValue(std::vector<double> values, ResultStat stat) {
    if (values.empty()) return 0.0;
    const double n = static_cast<double>(values.size());
    double sum = 0.0;
    for (double v : values) sum += v;
    const double mean = sum / n;
    switch (stat) {
        case ResultStat::Mean: return mean;
        case ResultStat::Median: {
            std::sort(values.begin(), values.end());
            const size_t mid = values.size() / 2;
            return (values.size() % 2 == 1) ? values[mid] : 0.5 * (values[mid - 1] + values[mid]);
        }
        case ResultStat::Min: return *std::min_element(values.begin(), values.end());
        case ResultStat::Max: return *std::max_element(values.begin(), values.end());
        case ResultStat::Spread: {
            double squares = 0.0;
            for (double v : values) squares += (v - mean) * (v - mean);
            return std::sqrt(squares / n);
        }
    }
    return 0.0;
}

// --- Групи ----------------------------------------------------------------------------------------

// Група = один набір значень параметрів перебору
struct ResultGroup {
    int index = 0;                    // номер групи з runs.csv
    std::vector<std::string> params;
    std::string label;                // "algorithm=ThetaStar, look_ahead=40" або "base"
    std::vector<int> runs;            // індекси в ResultSet::runs
    int okCount = 0;
    int contactRuns = 0;              // заїзди з дотиками (-1: такого стовпця немає)
};

inline std::string resultGroupLabel(const std::vector<std::string>& keys, const std::vector<std::string>& values) {
    if (keys.empty()) return "base";
    std::string label;
    for (size_t i = 0; i < keys.size() && i < values.size(); ++i) {
        if (i > 0) label += ", ";
        label += keys[i] + "=" + values[i];
    }
    return label;
}

inline std::vector<ResultGroup> buildResultGroups(const ResultSet& set) {
    std::vector<ResultGroup> groups;
    const int contactsCol = set.metricIndex("contacts");
    for (size_t i = 0; i < set.runs.size(); ++i) {
        const ResultRun& r = set.runs[i];
        ResultGroup* g = nullptr;
        for (ResultGroup& existing : groups) if (existing.index == r.group) g = &existing;
        if (!g) {
            ResultGroup fresh;
            fresh.index = r.group;
            fresh.params = r.params;
            fresh.label = resultGroupLabel(set.paramKeys, r.params);
            fresh.contactRuns = (contactsCol >= 0) ? 0 : -1;
            groups.push_back(fresh);
            g = &groups.back();
        }
        g->runs.push_back(static_cast<int>(i));
        if (r.ok) ++g->okCount;
        if (contactsCol >= 0 && r.metrics[static_cast<size_t>(contactsCol)] > 0.5) ++g->contactRuns;
    }
    std::sort(groups.begin(), groups.end(), [](const ResultGroup& a, const ResultGroup& b) { return a.index < b.index; });
    return groups;
}

// лише по вдалих заїздах зі списку, false якщо таких немає
inline bool resultRunsStat(const ResultSet& set, const std::vector<int>& runIndices, int metric, ResultStat stat, double& out) {
    std::vector<double> values;
    for (int i : runIndices) {
        const ResultRun& r = set.runs[static_cast<size_t>(i)];
        if (r.ok && metric >= 0 && metric < static_cast<int>(r.metrics.size())) values.push_back(r.metrics[static_cast<size_t>(metric)]);
    }
    if (values.empty()) return false;
    out = resultStatValue(values, stat);
    return true;
}

// -1, якщо порівнювати нема чого або всі значення однакові
inline int resultBestIndex(const std::vector<double>& values, const std::vector<bool>& has, int better) {
    if (better == 0) return -1;
    int best = -1;
    bool differ = false;
    double first = 0.0;
    bool haveFirst = false;
    for (size_t i = 0; i < values.size(); ++i) {
        if (!has[i]) continue;
        if (!haveFirst) { first = values[i]; haveFirst = true; }
        else if (values[i] != first) differ = true;
        if (best < 0 || (better < 0 ? values[i] < values[static_cast<size_t>(best)] : values[i] > values[static_cast<size_t>(best)])) {
            best = static_cast<int>(i);
        }
    }
    return differ ? best : -1;
}

// --- Швидкий вибір заїзду ---------------------------------------------------------------------------

enum class ResultPick { Best, Worst, Typical };

// найкращий / найгірший / типовий (найближчий до медіани) вдалий заїзд, індекс або -1
// якщо для числа краще не визначено, найкращим вважається найменше
inline int pickResultRun(const ResultSet& set, const std::vector<int>& runIndices, int metric, ResultPick pick) {
    std::vector<int> okRuns;
    std::vector<double> values;
    for (int i : runIndices) {
        const ResultRun& r = set.runs[static_cast<size_t>(i)];
        if (!r.ok || metric < 0 || metric >= static_cast<int>(r.metrics.size())) continue;
        okRuns.push_back(i);
        values.push_back(r.metrics[static_cast<size_t>(metric)]);
    }
    if (okRuns.empty()) return -1;
    const int better = resultMetricInfo(set.metricKeys[static_cast<size_t>(metric)]).better;
    const bool lowerIsBetter = (better <= 0);
    size_t chosen = 0;
    if (pick == ResultPick::Typical) {
        const double median = resultStatValue(values, ResultStat::Median);
        for (size_t i = 1; i < values.size(); ++i) {
            if (std::abs(values[i] - median) < std::abs(values[chosen] - median)) chosen = i;
        }
    } else {
        const bool wantLowest = (pick == ResultPick::Best) == lowerIsBetter;
        for (size_t i = 1; i < values.size(); ++i) {
            if (wantLowest ? values[i] < values[chosen] : values[i] > values[chosen]) chosen = i;
        }
    }
    return okRuns[chosen];
}

// --- Матриця двох параметрів ------------------------------------------------------------------------

struct ResultMatrix {
    std::vector<std::string> rowValues;      // значення параметра рядків
    std::vector<std::string> colValues;      // значення параметра стовпців (один порожній, якщо параметр один)
    std::vector<std::vector<double>> cells;  // [рядок][стовпець]
    std::vector<std::vector<bool>> has;      // у клітинці є вдалі заїзди
    double minValue = 0.0, maxValue = 0.0;   // межі для кольору клітинок
    bool any = false;
};

// клітинка = статистика metric по вдалих заїздах із цими двома значеннями
// інші параметри усереднюються, colParam < 0 = один стовпець
inline ResultMatrix buildResultMatrix(const ResultSet& set, int rowParam, int colParam, int metric, ResultStat stat) {
    ResultMatrix m;
    const int paramCount = static_cast<int>(set.paramKeys.size());
    if (rowParam < 0 || rowParam >= paramCount || colParam >= paramCount) return m;
    auto addUnique = [](std::vector<std::string>& list, const std::string& value) {
        if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
    };
    for (const ResultRun& r : set.runs) {
        addUnique(m.rowValues, r.params[static_cast<size_t>(rowParam)]);
        if (colParam >= 0) addUnique(m.colValues, r.params[static_cast<size_t>(colParam)]);
    }
    if (colParam < 0) m.colValues.push_back("");
    std::sort(m.rowValues.begin(), m.rowValues.end(), resultTextLess);
    std::sort(m.colValues.begin(), m.colValues.end(), resultTextLess);

    m.cells.assign(m.rowValues.size(), std::vector<double>(m.colValues.size(), 0.0));
    m.has.assign(m.rowValues.size(), std::vector<bool>(m.colValues.size(), false));
    for (size_t row = 0; row < m.rowValues.size(); ++row) {
        for (size_t col = 0; col < m.colValues.size(); ++col) {
            std::vector<int> runs;
            for (size_t i = 0; i < set.runs.size(); ++i) {
                const ResultRun& r = set.runs[i];
                if (r.params[static_cast<size_t>(rowParam)] != m.rowValues[row]) continue;
                if (colParam >= 0 && r.params[static_cast<size_t>(colParam)] != m.colValues[col]) continue;
                runs.push_back(static_cast<int>(i));
            }
            double value = 0.0;
            if (!resultRunsStat(set, runs, metric, stat, value)) continue;
            m.cells[row][col] = value;
            m.has[row][col] = true;
            if (!m.any || value < m.minValue) m.minValue = value;
            if (!m.any || value > m.maxValue) m.maxValue = value;
            m.any = true;
        }
    }
    return m;
}

// --- Графіки ----------------------------------------------------------------------------------------

// ключ графіка: 0..paramCount-1 = параметр перебору, paramCount = маршрут
inline int resultChartKeyCount(const ResultSet& set) { return static_cast<int>(set.paramKeys.size()) + 1; }

inline std::string resultChartKeyName(const ResultSet& set, int key) {
    if (key >= 0 && key < static_cast<int>(set.paramKeys.size())) return set.paramKeys[static_cast<size_t>(key)];
    return "route";
}

inline std::string resultChartKeyValue(const ResultSet& set, const ResultRun& r, int key) {
    if (key >= 0 && key < static_cast<int>(set.paramKeys.size()) && key < static_cast<int>(r.params.size())) {
        return r.params[static_cast<size_t>(key)];
    }
    return r.route;
}

// Дані графіка: по осі X значення одного ключа, окрема лінія на кожне значення другого
struct ResultChart {
    bool numericX = false;                    // усі значення осі X числа
    std::vector<std::string> xLabels;         // значення осі X за зростанням
    std::vector<double> xNumbers;             // ті самі значення числами (лише коли numericX)
    std::vector<std::string> series;          // назви ліній (одна порожня, якщо не розділяли)
    std::vector<std::vector<double>> values;  // [лінія][точка X], статистика по вдалих заїздах
    std::vector<std::vector<double>> spread;  // стандартне відхилення тих самих заїздів
    std::vector<std::vector<int>> count;      // скільки вдалих заїздів (0 = точки немає)
    double minValue = 0.0, maxValue = 0.0;    // межі значень
    double minLow = 0.0, maxHigh = 0.0;       // межі з урахуванням розкиду (значення -/+ відхилення)
    bool any = false;
};

// seriesKey < 0 = одна лінія. Заїзди з різними іншими параметрами йдуть в одну точку
inline ResultChart buildResultChart(const ResultSet& set, int xKey, int seriesKey, int metric, ResultStat stat) {
    ResultChart chart;
    auto addUnique = [](std::vector<std::string>& list, const std::string& value) {
        if (std::find(list.begin(), list.end(), value) == list.end()) list.push_back(value);
    };
    for (const ResultRun& r : set.runs) {
        addUnique(chart.xLabels, resultChartKeyValue(set, r, xKey));
        if (seriesKey >= 0) addUnique(chart.series, resultChartKeyValue(set, r, seriesKey));
    }
    if (seriesKey < 0) chart.series.push_back("");
    std::sort(chart.xLabels.begin(), chart.xLabels.end(), resultTextLess);
    std::sort(chart.series.begin(), chart.series.end(), resultTextLess);

    chart.numericX = !chart.xLabels.empty();
    for (const std::string& label : chart.xLabels) {
        double number = 0.0;
        if (!resultTextToNumber(label, number)) chart.numericX = false;
        chart.xNumbers.push_back(number);
    }
    if (!chart.numericX) chart.xNumbers.clear();

    const size_t seriesCount = chart.series.size(), xCount = chart.xLabels.size();
    chart.values.assign(seriesCount, std::vector<double>(xCount, 0.0));
    chart.spread.assign(seriesCount, std::vector<double>(xCount, 0.0));
    chart.count.assign(seriesCount, std::vector<int>(xCount, 0));
    for (size_t sIdx = 0; sIdx < seriesCount; ++sIdx) {
        for (size_t x = 0; x < xCount; ++x) {
            std::vector<int> runs;
            int okRuns = 0;
            for (size_t i = 0; i < set.runs.size(); ++i) {
                const ResultRun& r = set.runs[i];
                if (resultChartKeyValue(set, r, xKey) != chart.xLabels[x]) continue;
                if (seriesKey >= 0 && resultChartKeyValue(set, r, seriesKey) != chart.series[sIdx]) continue;
                runs.push_back(static_cast<int>(i));
                if (r.ok) ++okRuns;
            }
            double value = 0.0, deviation = 0.0;
            if (!resultRunsStat(set, runs, metric, stat, value)) continue;
            resultRunsStat(set, runs, metric, ResultStat::Spread, deviation);
            chart.values[sIdx][x] = value;
            chart.spread[sIdx][x] = deviation;
            chart.count[sIdx][x] = okRuns;
            if (!chart.any) {
                chart.minValue = chart.maxValue = value;
                chart.minLow = value - deviation;
                chart.maxHigh = value + deviation;
            }
            chart.minValue = std::min(chart.minValue, value);
            chart.maxValue = std::max(chart.maxValue, value);
            chart.minLow = std::min(chart.minLow, value - deviation);
            chart.maxHigh = std::max(chart.maxHigh, value + deviation);
            chart.any = true;
        }
    }
    return chart;
}

// --- Експорт ----------------------------------------------------------------------------------------

// Таблиця як на екрані: заголовки і текст клітинок
struct TextTable {
    std::vector<std::string> headers;
    std::vector<std::vector<std::string>> rows;
};

inline std::string tableToCsv(const TextTable& table) {
    auto safe = [](std::string cell) {
        std::replace(cell.begin(), cell.end(), ',', ';'); // кома в клітинці зламала б стовпці
        return cell;
    };
    std::string out;
    for (size_t i = 0; i < table.headers.size(); ++i) out += (i ? "," : "") + safe(table.headers[i]);
    out += "\n";
    for (const std::vector<std::string>& row : table.rows) {
        for (size_t i = 0; i < row.size(); ++i) out += (i ? "," : "") + safe(row[i]);
        out += "\n";
    }
    return out;
}

inline std::string tableToMarkdown(const TextTable& table) {
    auto safe = [](std::string cell) {
        std::replace(cell.begin(), cell.end(), '|', '/'); // | розділяє стовпці Markdown
        return cell;
    };
    std::string out = "|";
    for (const std::string& h : table.headers) out += " " + safe(h) + " |";
    out += "\n|";
    for (size_t i = 0; i < table.headers.size(); ++i) out += (i == 0 ? " --- |" : " ---: |"); // числа праворуч
    out += "\n";
    for (const std::vector<std::string>& row : table.rows) {
        out += "|";
        for (const std::string& cell : row) out += " " + safe(cell) + " |";
        out += "\n";
    }
    return out;
}
