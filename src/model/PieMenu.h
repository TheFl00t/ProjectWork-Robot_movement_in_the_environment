#pragma once

// Pie-меню (кругове меню): до восьми команд довкола курсора, як у Blender
// Клавішу затиснули - коло з'явилося, мишу повели в бік команди й відпустили - виконалась
// Коротке натискання без руху миші - коло лишається й чекає клацання
// У центрі мертва зона, там нічого не вибрано
// Тут лише математика і правила жесту без ImGui, малювання й миша - GuiPie.cpp

#include "ActionRegistry.h"
#include "CommandSearch.h"
#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

// Вісім місць: спершу чотири головні напрямки, потім діагоналі
enum class PieSlot { W, E, N, S, NW, NE, SW, SE, Count };
constexpr int PIE_SLOT_COUNT = static_cast<int>(PieSlot::Count);

struct PieVec {
    float x = 0.0f;
    float y = 0.0f;
};

// Одиничний вектор напрямку місця на екрані (вісь Y униз, тому північ - це y = -1)
inline PieVec pieSlotDirection(PieSlot slot) {
    const float d = 0.70710678f; // cos 45°
    switch (slot) {
        case PieSlot::W: return { -1.0f, 0.0f };
        case PieSlot::E: return { 1.0f, 0.0f };
        case PieSlot::N: return { 0.0f, -1.0f };
        case PieSlot::S: return { 0.0f, 1.0f };
        case PieSlot::NW: return { -d, -d };
        case PieSlot::NE: return { d, -d };
        case PieSlot::SW: return { -d, d };
        case PieSlot::SE: return { d, d };
        case PieSlot::Count: break;
    }
    return {};
}

inline const char* pieSlotName(PieSlot slot) {
    switch (slot) {
        case PieSlot::W: return "W";
        case PieSlot::E: return "E";
        case PieSlot::N: return "N";
        case PieSlot::S: return "S";
        case PieSlot::NW: return "NW";
        case PieSlot::NE: return "NE";
        case PieSlot::SW: return "SW";
        case PieSlot::SE: return "SE";
        case PieSlot::Count: break;
    }
    return "";
}

// dx, dy - зсув курсора від центра. Вісім секторів по 45° обабіч своїх напрямків
// У мертвій зоні (радіус deadZone) відповідь -1
inline int pieSlotAt(float dx, float dy, float deadZone) {
    if (dx * dx + dy * dy <= deadZone * deadZone) return -1;
    // кут від напрямку праворуч проти годинникової стрілки, град (-180..180), -dy бо вісь Y униз
    const float deg = std::atan2(-dy, dx) * 180.0f / 3.14159265f;
    // +22.5: сектор праворуч займає кути від -22.5° до 22.5°
    int sector = static_cast<int>(std::floor((deg + 22.5f) / 45.0f));
    sector = ((sector % 8) + 8) % 8;
    static const PieSlot bySector[8] = { PieSlot::E, PieSlot::NE, PieSlot::N, PieSlot::NW,
                                         PieSlot::W, PieSlot::SW, PieSlot::S, PieSlot::SE };
    return static_cast<int>(bySector[sector]);
}

struct PieRect {
    float x = 0.0f;
    float y = 0.0f;
    float w = 0.0f;
    float h = 0.0f;

    bool contains(float px, float py) const { return px >= x && px <= x + w && py >= y && py <= y + h; }
    bool overlaps(const PieRect& o) const { return x < o.x + o.w && o.x < x + w && y < o.y + o.h && o.y < y + h; }
};

// Бічне місце того самого боку: для кутових W або E, для решти саме місце
inline PieSlot pieSideSlot(PieSlot slot) {
    if (slot == PieSlot::NW || slot == PieSlot::SW) return PieSlot::W;
    if (slot == PieSlot::NE || slot == PieSlot::SE) return PieSlot::E;
    return slot;
}

// Прямокутник підпису місця. Бічний, верхній і нижній ростуть від точки на колі назовні
// Кутовий стоїть між сусідами на овалі через середини бічного і верхнього / нижнього
// (півосі a = radius + sideW / 2, b = radius + boxH / 2): y = b / 2, x = 0.866 * a
// sideW - ширина бічного підпису того самого боку (0 - його немає, тоді своя ширина)
// До центра кутовий підпис не ближче, ніж на половину радіуса
inline PieRect pieBoxRect(PieSlot slot, float centerX, float centerY, float radius, float boxW, float boxH, float sideW = 0.0f) {
    const PieVec d = pieSlotDirection(slot);
    const float px = centerX + d.x * radius;
    const float py = centerY + d.y * radius;
    PieRect r;
    r.w = boxW;
    r.h = boxH;
    if (pieSideSlot(slot) != slot) {
        const float a = radius + (sideW > 0.0f ? sideW : boxW) * 0.5f;
        const float b = radius + boxH * 0.5f;
        const float offX = std::max(0.866f * a, radius * 0.5f + boxW * 0.5f); // середина підпису від центра кола
        r.x = centerX + (d.x > 0.0f ? offX : -offX) - boxW * 0.5f;
        r.y = centerY + (d.y > 0.0f ? 0.5f : -0.5f) * b - boxH * 0.5f;
        return r;
    }
    if (d.x > 0.3f) r.x = px;
    else if (d.x < -0.3f) r.x = px - boxW;
    else r.x = px - boxW * 0.5f;
    if (slot == PieSlot::N) r.y = py - boxH;
    else if (slot == PieSlot::S) r.y = py;
    else r.y = py - boxH * 0.5f;
    return r;
}

// Центр кола, за якого всі підписи лишаються в межах area
// boxes - прямокутники підписів для центра (0, 0), ring - радіус кільця в центрі
inline PieVec pieClampCenter(float centerX, float centerY, const PieRect& area, const std::vector<PieRect>& boxes, float ring) {
    float minX = -ring, maxX = ring, minY = -ring, maxY = ring;
    for (const PieRect& b : boxes) {
        minX = std::min(minX, b.x);
        maxX = std::max(maxX, b.x + b.w);
        minY = std::min(minY, b.y);
        maxY = std::max(maxY, b.y + b.h);
    }
    PieVec out{ centerX, centerY };
    const float loX = area.x - minX, hiX = area.x + area.w - maxX;
    const float loY = area.y - minY, hiY = area.y + area.h - maxY;
    // область замала для кола - ставимо посередині
    out.x = (loX <= hiX) ? std::max(loX, std::min(out.x, hiX)) : area.x + area.w * 0.5f;
    out.y = (loY <= hiY) ? std::max(loY, std::min(out.y, hiY)) : area.y + area.h * 0.5f;
    return out;
}

// ---------- Жест ----------

struct PieGesture {
    bool open = false;
    bool clickMode = false; // коротко натиснули й відпустили: коло чекає клацання
    float heldTime = 0.0f;  // скільки секунд клавішу тримають
    int chosen = -1;        // вибране місце (коли pieStep повернув Run)
};

struct PieFrameInput {
    bool keyDown = false; // клавішу меню ще тримають
    float dt = 0.0f;      // тривалість кадру, с
    int hovered = -1;     // місце під курсором, яке можна вибрати
    bool moved = false;   // курсор зрушив відтоді, як меню відкрилось
    bool click = false;   // клацнули лівою кнопкою
    bool cancel = false;  // права кнопка, втрата фокусу, клавішу натиснули вдруге
};

enum class PieOutcome {
    Open,  // меню лишається відкритим
    Run,   // вибрано місце PieGesture::chosen
    Cancel // закрити без дії
};

constexpr float PIE_TAP_TIME = 0.25f; // с, довше - тримали, коротше - коротке натискання

// Один кадр відкритого меню
inline PieOutcome pieStep(PieGesture& g, const PieFrameInput& in, float tapTime = PIE_TAP_TIME) {
    auto close = [&g](PieOutcome outcome, int chosen) {
        g.open = false;
        g.chosen = chosen;
        return outcome;
    };
    if (!g.open) return PieOutcome::Cancel;
    if (in.cancel) return close(PieOutcome::Cancel, -1);
    // клацання працює завжди: по команді - виконати, повз - закрити
    if (in.click) return in.hovered >= 0 ? close(PieOutcome::Run, in.hovered) : close(PieOutcome::Cancel, -1);
    if (g.clickMode) return PieOutcome::Open;
    if (in.keyDown) {
        g.heldTime += in.dt;
        return PieOutcome::Open;
    }
    // Клавішу відпустили. Коротке натискання без руху миші лишає меню відкритим,
    // навіть коли команда вже вибрана сама (меню біля краю вікна)
    if (!in.moved && g.heldTime < tapTime) {
        g.clickMode = true;
        return PieOutcome::Open;
    }
    if (in.hovered >= 0) return close(PieOutcome::Run, in.hovered);
    return close(PieOutcome::Cancel, -1); // потримали й відпустили в центрі або в бік порожнього місця
}

// ---------- Опис меню ----------

// У яких режимах програми меню працює (біти)
enum PieMode : unsigned {
    PieInSimulation = 1,
    PieInEditor = 2,
    PieInExperiments = 4
};

// Одне місце меню: дія реєстру з клавішею або команда палітри без клавіші
// (розділ і назва ті самі, що в GuiPalette.cpp)
struct PieItem {
    PieSlot slot = PieSlot::W;
    Action action = Action::Count; // дія реєстру, або Count - тоді category + name
    std::string category;
    std::string name;
    std::string label;   // коротший підпис у меню, порожньо - назва команди
    bool choice = false; // одне зі значень вибору (режим): позначка горить у поточного
};

struct PieDef {
    std::string title;             // коротка назва в центрі кола і в статус-барі
    Action trigger = Action::Count; // дія реєстру, чия клавіша відкриває меню
    std::vector<PieItem> items;
    unsigned modes = PieInSimulation | PieInEditor; // де меню працює (PieMode)
};

inline PieItem pieAction(PieSlot slot, Action action) {
    PieItem item;
    item.slot = slot;
    item.action = action;
    return item;
}

inline PieItem pieCommand(PieSlot slot, const char* category, const char* name) {
    PieItem item;
    item.slot = slot;
    item.category = category;
    item.name = name;
    return item;
}

// Команда палітри, що є одним зі значень вибору
inline PieItem pieChoice(PieSlot slot, const char* category, const char* name, const char* label) {
    PieItem item = pieCommand(slot, category, name);
    item.label = label;
    item.choice = true;
    return item;
}

// Свій короткий підпис, назва дії з реєстру або назва команди
inline std::string pieItemLabel(const PieItem& item) {
    if (!item.label.empty()) return item.label;
    return item.action != Action::Count ? std::string(actionInfo(item.action).name) : item.name;
}

// Є клавіша, місць не більше восьми, жодне не зайняте двічі, у кожного є команда
inline bool checkPieDef(const PieDef& def, std::string* error = nullptr) {
    auto fail = [error](const std::string& text) {
        if (error) *error = text;
        return false;
    };
    if (def.title.empty()) return fail("no title");
    if (def.trigger == Action::Count) return fail("no trigger action");
    if (def.items.empty()) return fail("no items");
    if (def.modes == 0) return fail("works in no mode");
    if (def.items.size() > static_cast<size_t>(PIE_SLOT_COUNT)) return fail("more than eight items");
    bool used[PIE_SLOT_COUNT] = {};
    for (const PieItem& item : def.items) {
        const int slot = static_cast<int>(item.slot);
        if (slot < 0 || slot >= PIE_SLOT_COUNT) return fail("bad slot");
        if (used[slot]) return fail(std::string("slot ") + pieSlotName(item.slot) + " is used twice");
        used[slot] = true;
        if (item.action == Action::Count && (item.category.empty() || item.name.empty())) {
            return fail(std::string("slot ") + pieSlotName(item.slot) + " has no command");
        }
        // дія реєстру мусить виконуватись одним натисканням клавіші
        if (item.action != Action::Count && !actionRunsFromPalette(actionInfo(item.action))) {
            return fail(std::string("slot ") + pieSlotName(item.slot) + ": the action cannot be run by name");
        }
        if (pieItemLabel(item).size() > 18) return fail(std::string("slot ") + pieSlotName(item.slot) + ": label is longer than 18 characters");
    }
    return true;
}

// View: камера і те, що видно над картою. Simulation і Map Editor
inline const PieDef& viewPieDef() {
    static const PieDef def = {
        "View",
        Action::ViewPie,
        {
            pieCommand(PieSlot::W, "View", "Center On Robot"),
            pieAction(PieSlot::E, Action::CameraFit),
            pieCommand(PieSlot::N, "View", "Follow Robot"),
            pieCommand(PieSlot::S, "View", "Zoom 100 %"),
            pieCommand(PieSlot::NW, "View", "Center On Target"),
            pieCommand(PieSlot::NE, "View", "Fit Route"),
            pieCommand(PieSlot::SW, "View", "Show HUD"),
            pieAction(PieSlot::SE, Action::ToggleInterface),
        },
    };
    return def;
}

// Panels: панелі поточного режиму. У двох режимах панелі різні, тому описів два
// Simulation: ліворуч вкладки лівої панелі, праворуч нижньої, у порядку як на екрані
inline const PieDef& panelsSimPieDef() {
    static const PieDef def = {
        "Panels",
        Action::PanelsPie,
        {
            pieCommand(PieSlot::NW, "Panel", "Robot"),
            pieCommand(PieSlot::W, "Panel", "Route"),
            pieCommand(PieSlot::SW, "Panel", "Layers"),
            pieCommand(PieSlot::NE, "Panel", "Telemetry"),
            pieCommand(PieSlot::E, "Panel", "Compare algorithms"),
            pieCommand(PieSlot::SE, "Panel", "Log"),
        },
        PieInSimulation,
    };
    return def;
}

inline const PieDef& panelsEditorPieDef() {
    static const PieDef def = {
        "Panels",
        Action::PanelsPie,
        {
            pieCommand(PieSlot::W, "Panel", "Map"),
            pieCommand(PieSlot::E, "Panel", "Inspector"),
            pieCommand(PieSlot::S, "Panel", "Log"),
        },
        PieInEditor,
    };
    return def;
}

// Mode: три режими програми, працює і на сторінці Experiments
inline const PieDef& modePieDef() {
    static const PieDef def = {
        "Mode",
        Action::ModePie,
        {
            pieChoice(PieSlot::W, "Mode", "Go To Simulation", "Simulation"),
            pieChoice(PieSlot::N, "Mode", "Go To Map Editor", "Map Editor"),
            pieChoice(PieSlot::E, "Mode", "Go To Experiments", "Experiments"),
        },
        PieInSimulation | PieInEditor | PieInExperiments,
    };
    return def;
}

// Tools: інструменти редактора карти і Delete, два стовпчики в порядку смуги інструментів
inline const PieDef& toolsPieDef() {
    static const PieDef def = {
        "Tools",
        Action::ToolsPie,
        {
            pieAction(PieSlot::NW, Action::ToolSelect),
            pieAction(PieSlot::W, Action::ToolRectangle),
            pieAction(PieSlot::SW, Action::ToolCircle),
            pieAction(PieSlot::NE, Action::ToolSpawn),
            pieAction(PieSlot::E, Action::ToolWaypoint),
            pieAction(PieSlot::SE, Action::EditorDelete),
        },
        PieInEditor,
    };
    return def;
}

// Усі pie-меню програми
inline const std::vector<const PieDef*>& allPieDefs() {
    static const std::vector<const PieDef*> defs = { &viewPieDef(), &panelsSimPieDef(), &panelsEditorPieDef(), &modePieDef(), &toolsPieDef() };
    return defs;
}

// nullptr - у цьому режимі такого меню немає
inline const PieDef* pieDefFor(Action trigger, unsigned mode) {
    for (const PieDef* def : allPieDefs()) {
        if (def->trigger == trigger && (def->modes & mode) != 0) return def;
    }
    return nullptr;
}
