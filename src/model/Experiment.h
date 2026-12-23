#pragma once

#include "../constants.h"
#include "AutopilotParams.h"
#include "MotionModel.h"
#include "PathTypes.h"
#include "RobotProfile.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

// Експеримент = карта + параметри робота + маршрути + старт + що перебираємо

enum class ExperimentKind {
    Drive = 0, // робот проїжджає маршрут
    Search     // лише пошук шляху, без руху
};

// Параметри для перебору, кути в градусах
enum class SweepParam {
    Algorithm = 0, CellSize, SafetyMargin, LookAhead, CruiseSpeed, MaxSpeed, Accel, Brake,
    TurnRateDeg, TurnAccelDeg, MapSource,
    Count
};
inline constexpr int SWEEP_PARAM_COUNT = static_cast<int>(SweepParam::Count);

struct SweepParamInfo {
    const char* key;    // ключ у файлі та назва стовпця CSV
    const char* label;  // назва для інтерфейсу
    const char* unit;
    float minValue;
    float maxValue;
    bool affectsSearch; // впливає на пошук шляху, а не лише на рух
};

inline const SweepParamInfo& sweepParamInfo(SweepParam p) {
    static const SweepParamInfo infos[SWEEP_PARAM_COUNT] = {
        { "algorithm",     "Algorithm",     "",       0.0f, static_cast<float>(PATH_ALGORITHM_COUNT - 1), true },
        { "cell_size",     "Cell size",     "px",     8.0f, 40.0f, true },
        { "safety_margin", "Safety margin", "px",     0.0f, 30.0f, true },
        { "look_ahead",    "Look-ahead",    "px",     AUTOPILOT_LOOKAHEAD_MIN, AUTOPILOT_LOOKAHEAD_MAX, false },
        { "cruise_speed",  "Cruise speed",  "px/s",   AUTOPILOT_CRUISE_MIN, AUTOPILOT_CRUISE_MAX, false },
        { "max_speed",     "Max speed",     "px/s",   20.0f, ROBOT_VELOCITY_MAX, false },
        { "accel",         "Accel",         "px/s2",  MOTION_ACCEL_MIN, MOTION_ACCEL_MAX, false },
        { "brake",         "Braking",       "px/s2",  MOTION_BRAKE_MIN, MOTION_BRAKE_MAX, false },
        { "turn_rate",     "Turn rate",     "deg/s",  MOTION_TURN_RATE_MIN_DEG, MOTION_TURN_RATE_MAX_DEG, false },
        { "turn_accel",    "Turn accel",    "deg/s2", MOTION_TURN_ACCEL_MIN_DEG, MOTION_TURN_ACCEL_MAX_DEG, false },
        { "map_source",    "Map source",    "",       0.0f, 1.0f, false },
    };
    return infos[static_cast<int>(p)];
}

inline bool sweepParamFromKey(const std::string& key, SweepParam& out) {
    for (int i = 0; i < SWEEP_PARAM_COUNT; ++i) {
        if (key == sweepParamInfo(static_cast<SweepParam>(i)).key) {
            out = static_cast<SweepParam>(i);
            return true;
        }
    }
    return false;
}

// Параметри з назвами замість чисел: алгоритм і джерело карти
inline bool sweepParamIsNamed(SweepParam p) { return p == SweepParam::Algorithm || p == SweepParam::MapSource; }

// для підписів груп, CSV і файлу
inline std::string sweepValueText(SweepParam p, float value) {
    if (p == SweepParam::Algorithm) return pathAlgorithmId(pathAlgorithmFromIndex(static_cast<int>(std::lround(value))));
    if (p == SweepParam::MapSource) return std::lround(value) == 1 ? "lidar" : "static";
    char buf[32];
    // ціле число друкуємо без дробової частини: 40, а не 40.00
    if (std::fabs(value - std::round(value)) < 1e-4f) std::snprintf(buf, sizeof(buf), "%.0f", value);
    else std::snprintf(buf, sizeof(buf), "%.2f", value);
    return buf;
}

// "ThetaStar" -> 4, "lidar" -> 1, false якщо назва невідома
inline bool sweepValueFromText(SweepParam p, const std::string& text, float& out) {
    if (p == SweepParam::Algorithm) {
        for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
            if (text == pathAlgorithmId(static_cast<PathAlgorithm>(a))) { out = static_cast<float>(a); return true; }
        }
        return false;
    }
    if (p == SweepParam::MapSource) {
        if (text == "static") { out = 0.0f; return true; }
        if (text == "lidar")  { out = 1.0f; return true; }
        return false;
    }
    return false;
}

// Значення параметра у профілі робота і його зміна
inline float profileSweepValue(const RobotProfile& r, SweepParam p) {
    const float radToDeg = 57.29578f;
    switch (p) {
        case SweepParam::Algorithm:    return static_cast<float>(r.algorithm);
        case SweepParam::CellSize:     return r.cellSize;
        case SweepParam::SafetyMargin: return r.safetyMargin;
        case SweepParam::LookAhead:    return r.autopilot.lookAheadDistance;
        case SweepParam::CruiseSpeed:  return r.autopilot.cruiseSpeed;
        case SweepParam::MaxSpeed:     return r.maxSpeed;
        case SweepParam::Accel:        return r.motion.linearAccel;
        case SweepParam::Brake:        return r.motion.brakeDecel;
        case SweepParam::TurnRateDeg:  return r.motion.maxAngularSpeed * radToDeg;
        case SweepParam::TurnAccelDeg: return r.motion.angularAccel * radToDeg;
        case SweepParam::MapSource:    return static_cast<float>(r.costmapSource);
        default:                       return 0.0f;
    }
}

inline void setProfileSweepValue(RobotProfile& r, SweepParam p, float value) {
    const float degToRad = 0.01745329f;
    switch (p) {
        case SweepParam::Algorithm:    r.algorithm = static_cast<int>(std::lround(value)); break;
        case SweepParam::CellSize:     r.cellSize = value; break;
        case SweepParam::SafetyMargin: r.safetyMargin = value; break;
        case SweepParam::LookAhead:    r.autopilot.lookAheadDistance = value; break;
        case SweepParam::CruiseSpeed:  r.autopilot.cruiseSpeed = value; break;
        case SweepParam::MaxSpeed:     r.maxSpeed = value; break;
        case SweepParam::Accel:        r.motion.linearAccel = value; break;
        case SweepParam::Brake:        r.motion.brakeDecel = value; break;
        case SweepParam::TurnRateDeg:  r.motion.maxAngularSpeed = value * degToRad; break;
        case SweepParam::TurnAccelDeg: r.motion.angularAccel = value * degToRad; break;
        case SweepParam::MapSource:    r.costmapSource = static_cast<int>(std::lround(value)); break;
        default: break;
    }
}

// Параметр перебору: список значень або діапазон від / до / крок
struct SweepAxis {
    SweepParam param = SweepParam::Algorithm;
    bool isRange = false;
    std::vector<float> values; // список (isRange == false)
    float from = 0.0f;         // діапазон (isRange == true)
    float to = 0.0f;
    float step = 1.0f;

    static constexpr int MAX_VALUES = 200; // запобіжник від кроку 0.0001

    // діапазон 30..100 з кроком 5 = 15 значень (обидва краї входять)
    std::vector<float> expanded() const {
        if (!isRange) return values;
        std::vector<float> out;
        if (step <= 0.0f || to < from) return out;
        const int count = static_cast<int>(std::floor((to - from) / step + 1e-4f)) + 1;
        for (int i = 0; i < count && i < MAX_VALUES; ++i) out.push_back(from + step * static_cast<float>(i));
        return out;
    }
};

enum class SweepMode {
    AllCombinations = 0, // добуток значень усіх параметрів
    OneAtATime           // базовий набір + по одному зміненому параметру
};

struct ExperimentRoutes {
    bool random = false;            // false: файли маршрутів, true: випадкові пари
    std::vector<std::string> files; // routes/*.json
    int count = 20;                 // кількість випадкових пар
    unsigned int seed = 42;
    float minDistance = 100.0f;     // найменша відстань старт - ціль, px
};

struct ExperimentStart {
    bool useSpawn = true;            // спавн карти, інакше координати нижче
    glm::vec2 position = glm::vec2(0.0f);
    float headingDeg = 0.0f;
};

// Випадковий зсув старту, маршрут проїжджається repeats разів
struct ExperimentJitter {
    float positionPx = 0.0f; // +- px по X і по Y
    float headingDeg = 0.0f; // +- градусів
    int repeats = 1;
    unsigned int seed = 1;
};

struct Experiment {
    std::string name = "experiment";
    std::string mapFile;     // напр. "maps/maze.json"
    std::string mapChecksum; // сума файлу карти на момент збереження
    ExperimentKind kind = ExperimentKind::Drive;
    float timeLimit = 120.0f; // ліміт одного заїзду, секунди симуляції
    int searchRepeats = 5;    // Search: повторів пошуку, час = медіана
    RobotProfile robot;       // базові параметри робота (знімок)
    ExperimentRoutes routes;
    ExperimentStart start;
    ExperimentJitter jitter;
    SweepMode sweepMode = SweepMode::AllCombinations;
    std::vector<SweepAxis> axes;
};

// Група заїздів = один набір значень параметрів
struct ExperimentGroup {
    std::vector<float> values; // values[i] для axes[i]
    std::string label;         // "algorithm=ThetaStar, look_ahead=40" або "base"
};

inline std::string experimentGroupLabel(const Experiment& exp, const std::vector<float>& values) {
    std::string label;
    for (size_t i = 0; i < exp.axes.size() && i < values.size(); ++i) {
        if (!label.empty()) label += ", ";
        label += std::string(sweepParamInfo(exp.axes[i].param).key) + "=" + sweepValueText(exp.axes[i].param, values[i]);
    }
    return label.empty() ? "base" : label;
}

// Усі групи експерименту (без параметрів - одна група "base")
//   AllCombinations: добуток значень усіх параметрів (2 алгоритми x 3 look-ahead = 6 груп)
//   OneAtATime: базова група, далі кожне значення кожного параметра при базових інших
inline std::vector<ExperimentGroup> buildExperimentGroups(const Experiment& exp) {
    std::vector<ExperimentGroup> groups;
    std::vector<std::vector<float>> lists;
    std::vector<float> base;
    for (const SweepAxis& axis : exp.axes) {
        lists.push_back(axis.expanded());
        base.push_back(profileSweepValue(exp.robot, axis.param));
    }
    auto add = [&](const std::vector<float>& values) {
        groups.push_back(ExperimentGroup{ values, experimentGroupLabel(exp, values) });
    };
    if (exp.axes.empty()) {
        add({});
        return groups;
    }
    if (exp.sweepMode == SweepMode::OneAtATime) {
        add(base);
        for (size_t i = 0; i < lists.size(); ++i) {
            for (float v : lists[i]) {
                if (std::fabs(v - base[i]) < 1e-4f) continue;
                std::vector<float> values = base;
                values[i] = v;
                add(values);
            }
        }
        return groups;
    }
    for (const auto& list : lists) {
        if (list.empty()) return groups; // параметр без значень: груп немає
    }
    // добуток: лічильник з кількох розрядів, останній параметр змінюється найшвидше
    std::vector<size_t> index(lists.size(), 0);
    while (true) {
        std::vector<float> values;
        for (size_t i = 0; i < lists.size(); ++i) values.push_back(lists[i][index[i]]);
        add(values);
        int digit = static_cast<int>(lists.size()) - 1;
        while (digit >= 0 && ++index[static_cast<size_t>(digit)] >= lists[static_cast<size_t>(digit)].size()) {
            index[static_cast<size_t>(digit)] = 0;
            --digit;
        }
        if (digit < 0) break;
    }
    return groups;
}

// Параметри робота для групи: базові + значення групи
inline RobotProfile experimentGroupProfile(const Experiment& exp, const ExperimentGroup& group) {
    RobotProfile profile = exp.robot;
    for (size_t i = 0; i < exp.axes.size() && i < group.values.size(); ++i) {
        setProfileSweepValue(profile, exp.axes[i].param, group.values[i]);
    }
    return profile;
}

// Search завжди один раз: пошук не залежить від зсуву старту
inline int experimentRepeats(const Experiment& exp) {
    return exp.kind == ExperimentKind::Search ? 1 : std::max(1, exp.jitter.repeats);
}

// перевірка полів без файлів і карти, порожній список = усе гаразд
// warnings: із ними експеримент запускати можна
inline std::vector<std::string> checkExperimentFields(const Experiment& exp, std::vector<std::string>* warnings = nullptr) {
    std::vector<std::string> errors;
    auto warn = [&](const std::string& text) { if (warnings) warnings->push_back(text); };
    if (exp.name.empty()) errors.push_back("the experiment has no name");
    if (exp.mapFile.empty()) errors.push_back("no map file");
    if (exp.timeLimit <= 0.0f) errors.push_back("the time limit must be above 0");
    if (exp.routes.random) {
        if (exp.routes.count <= 0) errors.push_back("random pairs: the count must be above 0");
        if (exp.routes.minDistance < 0.0f) errors.push_back("random pairs: the minimal distance is negative");
    } else if (exp.routes.files.empty()) {
        errors.push_back("no route files (and random pairs are off)");
    }
    if (exp.jitter.repeats < 1) errors.push_back("repeats must be 1 or more");
    if (exp.jitter.positionPx < 0.0f || exp.jitter.headingDeg < 0.0f) errors.push_back("the start jitter is negative");
    if (exp.kind == ExperimentKind::Drive && exp.jitter.repeats > 1
        && exp.jitter.positionPx <= 0.0f && exp.jitter.headingDeg <= 0.0f) {
        warn("repeats > 1 without start jitter: every repeat gives exactly the same run");
    }
    for (size_t i = 0; i < exp.axes.size(); ++i) {
        const SweepAxis& axis = exp.axes[i];
        const SweepParamInfo& info = sweepParamInfo(axis.param);
        for (size_t j = 0; j < i; ++j) {
            if (exp.axes[j].param == axis.param) errors.push_back(std::string("parameter '") + info.key + "' is swept twice");
        }
        if (axis.isRange && axis.step <= 0.0f) errors.push_back(std::string("parameter '") + info.key + "': the step must be above 0");
        if (axis.isRange && axis.to < axis.from) errors.push_back(std::string("parameter '") + info.key + "': 'to' is below 'from'");
        const std::vector<float> values = axis.expanded();
        if (values.empty()) errors.push_back(std::string("parameter '") + info.key + "' has no values");
        for (float v : values) {
            if (v < info.minValue - 1e-4f || v > info.maxValue + 1e-4f) {
                errors.push_back(std::string("parameter '") + info.key + "': value " + sweepValueText(axis.param, v)
                                 + " is outside " + sweepValueText(axis.param, info.minValue) + "..."
                                 + sweepValueText(axis.param, info.maxValue));
                break;
            }
        }
        if (exp.kind == ExperimentKind::Search && !info.affectsSearch) {
            warn(std::string("parameter '") + info.key + "' does not change a path search (type Search)");
        }
    }
    return errors;
}

// FNV-1a, 64 біти: щоб помітити, що карту змінили після збереження експерименту
inline std::string fnv1a64Hex(const std::string& bytes) {
    std::uint64_t hash = 14695981039346656037ull;
    for (unsigned char c : bytes) {
        hash ^= c;
        hash *= 1099511628211ull;
    }
    char buf[32];
    std::snprintf(buf, sizeof(buf), "fnv1a64:%016llx", static_cast<unsigned long long>(hash));
    return buf;
}
