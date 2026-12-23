#pragma once

#include "StatusBarFormat.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// Вміст HUD поверх карти (вікно View -> HUD -> Configure HUD...)

// Порядок тут = порядок у списку Available
enum class HudItem : int {
    Speed = 0,
    AngularSpeed,
    Position,
    Heading,
    CommandedSpeed,
    CommandedAngular,
    TaskState,          // режим керування і стан завдання
    TargetDistance,     // відстань до цілі по прямій
    SimTime,
    TaskTime,
    DrivenDistance,
    AverageSpeed,
    CrossTrackError,    // RMS відхилення від запланованого шляху
    Separator,         // лінія між рядками
    EmptySpace,         // порожній проміжок між рядками
    Count
};

struct HudItemDescriptor {
    HudItem id;
    const char* key;     // назва в settings.json -> ui.hud_items
    const char* label;   // короткий підпис у самому HUD
    const char* title;   // повна назва у вікні Configure HUD
};

inline constexpr std::array<HudItemDescriptor, static_cast<size_t>(HudItem::Count)> HUD_ITEMS = {{
    { HudItem::Speed,            "speed",             "v",     "Speed v" },
    { HudItem::AngularSpeed,     "angular_speed",     "w",     "Angular speed w" },
    { HudItem::Position,         "position",          "pos",   "Position (x, y)" },
    { HudItem::Heading,          "heading",           "hdg",   "Heading" },
    { HudItem::CommandedSpeed,   "cmd_speed",         "v cmd", "Commanded speed" },
    { HudItem::CommandedAngular, "cmd_angular_speed", "w cmd", "Commanded angular speed" },
    { HudItem::TaskState,        "task_state",        "task",  "Control mode & task state" },
    { HudItem::TargetDistance,   "target_distance",   "dist",  "Distance to target" },
    { HudItem::SimTime,          "sim_time",          "time",  "Simulation time" },
    { HudItem::TaskTime,         "task_time",         "t task", "Task time" },
    { HudItem::DrivenDistance,   "driven_distance",   "driven", "Driven distance" },
    { HudItem::AverageSpeed,     "average_speed",     "v avg", "Average speed" },
    { HudItem::CrossTrackError,  "cross_track_error", "xtrack", "Cross-track error (RMS)" },
    { HudItem::Separator,        "separator",         "",      "Separator" },
    { HudItem::EmptySpace,       "empty_space",       "",      "Empty space" },
}};

inline const HudItemDescriptor& hudItemInfo(HudItem item) {
    return HUD_ITEMS[static_cast<size_t>(item)];
}

// Пошук за назвою з settings.json, false для невідомої
inline bool hudItemFromKey(const std::string& key, HudItem& out) {
    for (const HudItemDescriptor& desc : HUD_ITEMS) {
        if (key == desc.key) {
            out = desc.id;
            return true;
        }
    }
    return false;
}

// Оформлення (лінія, проміжок) може стояти в HUD кілька разів,
// звичайний елемент - тільки один раз
inline bool isHudDecoration(HudItem item) {
    return item == HudItem::Separator || item == HudItem::EmptySpace;
}

inline std::vector<HudItem> defaultHudItems() {
    return { HudItem::Speed, HudItem::AngularSpeed };
}

inline bool hudListContains(const std::vector<HudItem>& shown, HudItem item) {
    return std::find(shown.begin(), shown.end(), item) != shown.end();
}

// Прибирає неіснуючі значення і повтори звичайних елементів
inline std::vector<HudItem> sanitizeHudItems(const std::vector<HudItem>& items) {
    std::vector<HudItem> out;
    for (HudItem item : items) {
        const int idx = static_cast<int>(item);
        if (idx < 0 || idx >= static_cast<int>(HudItem::Count)) continue;
        if (isHudDecoration(item) || !hudListContains(out, item)) out.push_back(item);
    }
    return out;
}

// Звичайні елементи, яких немає в HUD, у порядку HUD_ITEMS
inline std::vector<HudItem> hiddenHudItems(const std::vector<HudItem>& shown) {
    std::vector<HudItem> out;
    for (const HudItemDescriptor& desc : HUD_ITEMS) {
        if (!isHudDecoration(desc.id) && !hudListContains(shown, desc.id)) out.push_back(desc.id);
    }
    return out;
}

// Рядки HUD адресуються номером, бо оформлення може повторюватись

// Вставка на місце targetIndex (>= розміру списку = у кінець)
inline void insertHudItem(std::vector<HudItem>& shown, HudItem item, int targetIndex) {
    if (!isHudDecoration(item) && hudListContains(shown, item)) return;
    const int index = std::clamp(targetIndex, 0, static_cast<int>(shown.size()));
    shown.insert(shown.begin() + index, item);
}

// Номери рядків - до перенесення, >= розміру = у кінець
inline void moveHudRow(std::vector<HudItem>& shown, int fromIndex, int targetIndex) {
    if (fromIndex < 0 || fromIndex >= static_cast<int>(shown.size())) return;
    const HudItem item = shown[static_cast<size_t>(fromIndex)];
    shown.erase(shown.begin() + fromIndex);
    const int index = std::clamp(targetIndex, 0, static_cast<int>(shown.size()));
    shown.insert(shown.begin() + index, item);
}

inline void removeHudRow(std::vector<HudItem>& shown, int index) {
    if (index < 0 || index >= static_cast<int>(shown.size())) return;
    shown.erase(shown.begin() + index);
}

// --- Положення, масштаб і прозорість HUD ---

inline constexpr float HUD_SCALE_MIN = 0.75f;
inline constexpr float HUD_SCALE_MAX = 2.0f;
inline constexpr float HUD_OPACITY_MIN = 0.10f;
inline constexpr float HUD_OPACITY_MAX = 1.0f;
inline constexpr float HUD_EDGE_MARGIN = 12.0f;    // відступ від країв області карти, px
inline constexpr float HUD_SNAP_DISTANCE = 14.0f;  // відстань прилипання до краю або центру, px

// Положення зберігається як частка вільного ходу по осі, а не в px:
// 0 = біля лівого (верхнього) краю, 0.5 = центр, 1 = біля правого (нижнього)
struct HudStyle {
    float posX = 0.0f;       // 0..1
    float posY = 0.0f;       // 0..1
    float scale = 1.0f;
    float opacity = 0.76f;   // непрозорість фону
};

inline HudStyle sanitizeHudStyle(HudStyle s) {
    s.posX = std::clamp(s.posX, 0.0f, 1.0f);
    s.posY = std::clamp(s.posY, 0.0f, 1.0f);
    s.scale = std::clamp(s.scale, HUD_SCALE_MIN, HUD_SCALE_MAX);
    s.opacity = std::clamp(s.opacity, HUD_OPACITY_MIN, HUD_OPACITY_MAX);
    return s;
}

// Координата лівого (верхнього) краю HUD для частки f, одна вісь
// межі: [areaStart + margin, areaStart + areaSize - margin - hudSize]
inline float hudAxisPosition(float areaStart, float areaSize, float hudSize, float f) {
    const float freeTravel = std::max(0.0f, areaSize - hudSize - 2.0f * HUD_EDGE_MARGIN);
    return areaStart + HUD_EDGE_MARGIN + std::clamp(f, 0.0f, 1.0f) * freeTravel;
}

// Обернена задача для перетягування: pos -> частка 0..1
// Ближче HUD_SNAP_DISTANCE до краю або центру - прилипає
inline float hudAxisFraction(float pos, float areaStart, float areaSize, float hudSize) {
    const float freeTravel = std::max(0.0f, areaSize - hudSize - 2.0f * HUD_EDGE_MARGIN);
    if (freeTravel <= 0.0f) return 0.0f;   // HUD не вміщується, тримаємо біля початку
    const float f = std::clamp((pos - areaStart - HUD_EDGE_MARGIN) / freeTravel, 0.0f, 1.0f);
    for (float snapTo : { 0.0f, 0.5f, 1.0f }) {
        if (std::abs(f - snapTo) * freeTravel <= HUD_SNAP_DISTANCE) return snapTo;
    }
    return f;
}

struct HudData {
    float v = 0.0f;               // px/s
    float omega = 0.0f;           // рад/с
    float x = 0.0f;               // px
    float y = 0.0f;
    float headingDeg = 0.0f;      // градуси
    float cmdV = 0.0f;            // px/s
    float cmdOmega = 0.0f;        // рад/с
    std::string taskText;         // "Manual", "Autopilot: Driving -> #1", ...
    bool hasTarget = false;
    float targetDistance = 0.0f;  // px
    double simTime = 0.0;         // с
    // метрики заїзду
    float taskTime = 0.0f;        // с
    float drivenDistance = 0.0f;  // px
    float averageSpeed = 0.0f;    // px/s
    float crossTrackRms = 0.0f;   // px
};

inline std::string formatHudValue(HudItem item, const HudData& d) {
    const float radToDeg = 57.29578f;
    char buf[96];
    switch (item) {
        case HudItem::Speed:
            std::snprintf(buf, sizeof(buf), "%6.1f px/s", d.v);
            return buf;
        case HudItem::AngularSpeed:
            std::snprintf(buf, sizeof(buf), "%+6.2f rad/s  (%+4.0f\xC2\xB0/s)", d.omega, d.omega * radToDeg);
            return buf;
        case HudItem::Position:
            std::snprintf(buf, sizeof(buf), "(%.1f, %.1f)", d.x, d.y);
            return buf;
        case HudItem::Heading:
            std::snprintf(buf, sizeof(buf), "%.1f\xC2\xB0", d.headingDeg);
            return buf;
        case HudItem::CommandedSpeed:
            std::snprintf(buf, sizeof(buf), "%6.1f px/s", d.cmdV);
            return buf;
        case HudItem::CommandedAngular:
            std::snprintf(buf, sizeof(buf), "%+6.2f rad/s", d.cmdOmega);
            return buf;
        case HudItem::TaskState:
            return d.taskText;
        case HudItem::TargetDistance:
            if (!d.hasTarget) return "no target";
            std::snprintf(buf, sizeof(buf), "%.0f px", d.targetDistance);
            return buf;
        case HudItem::SimTime:
            return formatSimClockText(d.simTime);
        case HudItem::TaskTime:
            return formatSimClockText(d.taskTime);
        case HudItem::DrivenDistance:
            std::snprintf(buf, sizeof(buf), "%.0f px", d.drivenDistance);
            return buf;
        case HudItem::AverageSpeed:
            std::snprintf(buf, sizeof(buf), "%6.1f px/s", d.averageSpeed);
            return buf;
        case HudItem::CrossTrackError:
            std::snprintf(buf, sizeof(buf), "%.1f px", d.crossTrackRms);
            return buf;
        case HudItem::Separator:
        case HudItem::EmptySpace:
        case HudItem::Count:
        default:
            return "";
    }
}
