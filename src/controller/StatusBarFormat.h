#pragma once

#include "AppState.h"
#include "../model/ActionHints.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// Стан завдання автопілота для статус-бару (без OpenGL / ImGui)
enum class StatusTaskKind {
    Idle,
    Driving,
    Arrived,
    Blocked,
    Waiting   // стоїть у точці маршруту й чекає заданий час
};

// Над чим зараз курсор: від цього залежать підказки клавіш у статус-барі
enum class StatusHover {
    Map,            // карта або панелі: загальні клавіші режиму
    Waypoint,       // точка маршруту на карті
    TelemetryPlot,  // графік вкладки Telemetry
    TimeScale,      // поле швидкості часу в плеєрі
    WaypointList,   // рядок списку точок у панелі Route
    Hud,            // HUD (із затиснутим Alt)
    ObjectList      // список Objects у панелі Map (Map Editor)
};

// Вхідні дані для побудови сегментів статус-бару
struct StatusBarInput {
    StatusHover hover = StatusHover::Map;
    int editorTool = 0; // інструмент Map Editor: 0 Select, 1 Create, 2 Spawn point, 3 Waypoint
    // дані для підказок клавіш (statusBarHintContext)
    int hoverWaypointNumber = 0;      // номер точки під курсором (з 1), коли hover == Waypoint
    bool replay = false;              // іде повтор прогону експерименту
    bool movePick = false;            // триває вибір цілі для Move to... у Map Editor
    std::string pieTitle;             // назва відкритого pie-меню, порожньо - меню немає
    bool hasTarget = false;           // ціль автопілота поставлена
    bool singleTargetMode = false;    // Single target: маршрут є, але їдемо до однієї точки
    bool pointSelected = false;       // у Simulation вибрано точку маршруту
    bool editorHasSelection = false;  // у Map Editor щось вибрано
    bool editorCanUndo = true;        // в історії редактора є крок назад / уперед
    bool editorCanRedo = true;
    unsigned heldMods = ModNone;      // затиснуті Ctrl / Shift / Alt
    // скільки підказок показувати (View -> Key Hints), у налаштуваннях типове Essential
    KeyHintMode keyHints = KeyHintMode::All;
    AppState mode = AppState::Simulation;
    bool showUi = true;
    bool paused = false;
    double simTime = 0.0;
    float timeScale = 1.0f;
    bool speedCapped = false;
    float effectiveTimeScale = 1.0f;
    bool autonomousMode = false;
    StatusTaskKind taskKind = StatusTaskKind::Idle;
    bool manualMoving = false;
    int activeWaypointIndex = 1;
};

// Без курсора у вікні ImGui віддає позицію -FLT_MAX, тоді замість чисел риски
inline std::string cursorCoordsText(bool cursorKnown, float worldX, float worldY) {
    if (!cursorKnown) return "x:    - y:    -";
    char buf[64];
    std::snprintf(buf, sizeof(buf), "x:%5.0f y:%5.0f", worldX, worldY);
    return buf;
}

// Сегменти середньої та кінцевої частин статус-бару
struct StatusBarSegments {
    bool useCompactPlayerSummary = false; // true у Simulation, коли інтерфейс прихований
    bool isPaused = false;
    std::string runStateSymbol;   // "▶" або "⏸" для тексту, у GUI малюється іконка
    std::string clockText;        // "00:12.4"
    std::string timeScaleText;    // порожньо при ×1, інакше "×0.25", "×2", "×10"...
    std::string realScaleText;    // порожньо без упору в cap, інакше "(real ×6.7)"
    std::string controlTaskText;  // "Manual", "Manual: Driving", "Autopilot: Driving -> #1"...
    ActionHintLine hints;         // підказки клавіш для місця під курсором, за важливістю
    ActionHintLine allHints;      // усе, що тут працює (таблиця при наведенні на рядок)
    std::string hintsText;        // ті самі підказки одним рядком
    std::string trailingHint;     // "<клавіша>: show UI" при прихованому UI, інакше порожньо
};

inline std::string formatSimClockText(double simTime) {
    const double clamped = (simTime > 0.0) ? simTime : 0.0;
    const int totalTenths = static_cast<int>(std::floor(clamped * 10.0 + 1e-6));
    const int mins = totalTenths / 600;
    const int remTenths = totalTenths % 600;
    const int secs = remTenths / 10;
    const int tenths = remTenths % 10;
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%02d:%02d.%d", mins, secs, tenths);
    return buf;
}

inline std::string formatTimeScaleCompact(float scale) {
    char buf[32];
    if (std::abs(scale - std::round(scale)) < 0.005f) {
        std::snprintf(buf, sizeof(buf), "\xC3\x97%.0f", std::round(scale));
    } else if (std::abs(scale * 10.0f - std::round(scale * 10.0f)) < 0.05f) {
        std::snprintf(buf, sizeof(buf), "\xC3\x97%.1f", scale);
    } else {
        std::snprintf(buf, sizeof(buf), "\xC3\x97%.2f", scale);
    }
    return buf;
}

// Режим керування і стан завдання: "Manual", "Manual: Driving", "Autopilot: Driving -> #1"...
// Спільне для статус-бару і елемента HUD task
inline std::string formatControlTaskText(bool autonomousMode, StatusTaskKind taskKind, bool manualMoving,
                                         int activeWaypointIndex) {
    if (!autonomousMode) {
        return manualMoving ? "Manual: Driving" : "Manual";
    }
    switch (taskKind) {
        case StatusTaskKind::Driving:
            return "Autopilot: Driving -> #" + std::to_string(activeWaypointIndex > 1 ? activeWaypointIndex : 1);
        case StatusTaskKind::Arrived:
            return "Autopilot: Arrived";
        case StatusTaskKind::Blocked:
            return "Autopilot: Blocked";
        case StatusTaskKind::Waiting:
            return "Autopilot: Waiting at #" + std::to_string(activeWaypointIndex > 1 ? activeWaypointIndex : 1);
        case StatusTaskKind::Idle:
        default:
            return "Autopilot: Idle";
    }
}

// Області дій під курсором. Клавіші дає реєстр дій, відбір і порядок - buildActionHints
// Сторінка Experiments: над чим курсор
enum class ExperimentsHover { Page, Table, Chart, ChartBoxZoom, ChartExport };

// running - іде запуск: вкладки режимів і збереження недоступні
inline ActionHintContext experimentsHintContext(ExperimentsHover hover, bool running, unsigned heldMods,
                                                KeyHintMode keyHints = KeyHintMode::All) {
    ActionHintContext ctx;
    ctx.heldMods = heldMods;
    ctx.mode = keyHints;
    // на цій сторінці немає карти й панелей
    ctx.hidden = { Action::ToggleInterface, Action::OpenMap, Action::SaveMap };
    if (running) ctx.disabled = { Action::ModePie, Action::SaveExperiment };
    switch (hover) {
        case ExperimentsHover::ChartBoxZoom:
            // триває дія: лише її клавіші
            ctx.title = "Box Zoom";
            ctx.scopes = { ActionScope::ChartBoxZoom };
            ctx.stateActions = { Action::BoxZoomCancel }; // вихід зі стану з рядка не зникає
            return ctx;
        case ExperimentsHover::ChartExport:
            ctx.title = "Chart Picture";
            ctx.scopes = { ActionScope::ChartExport };
            return ctx;
        case ExperimentsHover::Chart:
            ctx.title = "Chart";
            ctx.scopes = { ActionScope::Chart, ActionScope::Experiments, ActionScope::Global };
            return ctx;
        case ExperimentsHover::Table:
            ctx.title = "Table";
            ctx.scopes = { ActionScope::ResultsTable, ActionScope::Experiments, ActionScope::Global };
            return ctx;
        case ExperimentsHover::Page:
            break;
    }
    ctx.scopes = { ActionScope::Experiments, ActionScope::Global };
    return ctx;
}

inline ActionHintContext statusBarHintContext(const StatusBarInput& in) {
    ActionHintContext ctx;
    ctx.heldMods = in.heldMods;
    ctx.mode = in.keyHints;

    if (!in.pieTitle.empty()) {
        // відкрите pie-меню: лише його дії (вибрати, скасувати)
        ctx.title = in.pieTitle;
        ctx.scopes = { ActionScope::Pie };
        ctx.stateActions = { Action::PieCancel };
        return ctx;
    }

    if (in.mode == AppState::Editor) {
        if (in.movePick) {
            // триває дія: лише її клавіші
            ctx.title = "Move to";
            ctx.scopes = { ActionScope::EditorMoveTo };
            ctx.stateActions = { Action::MoveToCancel }; // вихід зі стану з рядка не зникає
            return ctx;
        }
        if (in.hover == StatusHover::ObjectList) {
            ctx.title = "Objects";
            ctx.scopes = { ActionScope::ObjectList, ActionScope::Editor, ActionScope::Global };
            if (!in.editorHasSelection) {
                ctx.disabled = { Action::EditorDelete, Action::EditorDeselect, Action::EditorDuplicate };
                ctx.hidden = { Action::EditorFrame }; // без вибору F вписує всю арену
            }
            if (!in.editorCanUndo) ctx.disabled.push_back(Action::EditorUndo);
            if (!in.editorCanRedo) ctx.disabled.push_back(Action::EditorRedo);
            return ctx;
        }
        switch (in.editorTool) {
            case 1:  ctx.title = "Create"; break;
            case 2:  ctx.title = "Spawn Point"; break;
            case 3:  ctx.title = "Waypoint"; break;
            default: ctx.title = "Select"; break;
        }
        ctx.scopes = { in.editorTool == 0 ? ActionScope::EditorSelect : ActionScope::EditorPlace,
                       ActionScope::Editor, ActionScope::MapView, ActionScope::Global };
        if (!in.editorHasSelection) {
            ctx.disabled = { Action::EditorDelete, Action::EditorDeselect, Action::EditorDuplicate };
            ctx.hidden = { Action::EditorFrame }; // без вибору F вписує всю арену (Fit Arena з області камери)
        }
        if (!in.editorCanUndo) ctx.disabled.push_back(Action::EditorUndo);
        if (!in.editorCanRedo) ctx.disabled.push_back(Action::EditorRedo);
        return ctx;
    }

    // Simulation
    if (!in.paused) ctx.disabled.push_back(Action::StepTime); // крок працює лише на паузі
    if (!in.pointSelected) ctx.hidden.push_back(Action::DeselectPoint);
    // вибрана точка - тимчасовий стан: Esc показуємо завжди
    else ctx.stateActions.push_back(Action::DeselectPoint);

    if (in.replay) {
        // повтор: цілі, маршрут і GO / STOP заблоковані, файли недоступні
        ctx.title = "Replay";
        ctx.scopes = { ActionScope::Replay, ActionScope::SimMap, ActionScope::MapView, ActionScope::Global };
        for (Action a : { Action::SetTarget, Action::AddWaypoint, Action::MoveTarget, Action::DeselectPoint,
                          Action::ToggleTask, Action::OpenMap, Action::SaveMap }) ctx.hidden.push_back(a);
        return ctx;
    }
    if (in.hover == StatusHover::TelemetryPlot) {
        // над графіком колесо, середня кнопка, F, R належать графіку
        ctx.title = "Plot";
        ctx.scopes = { ActionScope::TelemetryPlot, ActionScope::SimMap, ActionScope::Global };
        for (Action a : { Action::SetTarget, Action::AddWaypoint, Action::MoveTarget }) ctx.hidden.push_back(a);
        if (!in.autonomousMode || !in.hasTarget) ctx.disabled.push_back(Action::ToggleTask);
        return ctx;
    }
    if (in.hover == StatusHover::TimeScale) {
        // дії поля мишею + клавіші часу й завдання
        ctx.title = "Time Scale";
        ctx.scopes = { ActionScope::TimeScaleField, ActionScope::SimMap, ActionScope::Global };
        for (Action a : { Action::SetTarget, Action::AddWaypoint, Action::MoveTarget }) ctx.hidden.push_back(a);
        if (!in.autonomousMode || !in.hasTarget) ctx.disabled.push_back(Action::ToggleTask);
        return ctx;
    }
    if (in.hover == StatusHover::WaypointList) {
        ctx.title = "Waypoint List";
        ctx.scopes = { ActionScope::WaypointList, ActionScope::SimMap, ActionScope::Global };
        for (Action a : { Action::SetTarget, Action::AddWaypoint, Action::MoveTarget }) ctx.hidden.push_back(a);
        if (in.singleTargetMode) ctx.disabled.push_back(Action::ListReorderPoint); // маршрут лише для читання
        if (!in.autonomousMode || !in.hasTarget) ctx.disabled.push_back(Action::ToggleTask);
        return ctx;
    }
    if (in.hover == StatusHover::Hud) {
        ctx.title = "HUD";
        ctx.scopes = { ActionScope::SimHud, ActionScope::SimMap, ActionScope::MapView, ActionScope::Global };
        if (!in.autonomousMode || !in.hasTarget) ctx.disabled.push_back(Action::ToggleTask);
        return ctx;
    }
    if (!in.autonomousMode) {
        // ручне керування: цілей немає, Enter нічого не запускає
        ctx.scopes = { ActionScope::SimManual, ActionScope::SimMap, ActionScope::MapView, ActionScope::Global };
        for (Action a : { Action::SetTarget, Action::AddWaypoint, Action::MoveTarget }) ctx.hidden.push_back(a);
        ctx.disabled.push_back(Action::ToggleTask);
        return ctx;
    }
    if (in.hover == StatusHover::Waypoint) {
        ctx.title = "Waypoint #" + std::to_string(in.hoverWaypointNumber > 1 ? in.hoverWaypointNumber : 1);
        ctx.scopes = { ActionScope::SimWaypoint, ActionScope::SimMap, ActionScope::MapView, ActionScope::Global };
        if (!in.singleTargetMode) ctx.hidden.push_back(Action::PointAsTarget);
    } else {
        ctx.scopes = { ActionScope::SimMap, ActionScope::MapView, ActionScope::Global };
        if (!in.hasTarget) ctx.hidden.push_back(Action::MoveTarget);
    }
    if (!in.hasTarget) ctx.disabled.push_back(Action::ToggleTask);
    return ctx;
}

inline StatusBarSegments buildStatusBarSegments(const StatusBarInput& in) {
    StatusBarSegments out;
    out.isPaused = in.paused;
    out.trailingHint = in.showUi ? "" : actionKeyText(Action::ToggleInterface) + ": show UI"; // клавіша з реєстру дій

    // У Map Editor підказки є завжди, у Simulation - поки інтерфейс видно
    if (in.mode == AppState::Editor || in.showUi) {
        out.useCompactPlayerSummary = false;
        ActionHintContext ctx = statusBarHintContext(in);
        out.hints = buildActionHints(ctx);
        out.hintsText = actionHintLineText(out.hints);
        if (ctx.mode != KeyHintMode::Off) {
            // повний список для таблиці: усі рівні, без модифікаторів
            ctx.mode = KeyHintMode::All;
            ctx.heldMods = ModNone;
            out.allHints = buildActionHints(ctx);
        }
        return out;
    }

    // Прихований інтерфейс у Simulation: замість підказок дані плеєра
    out.useCompactPlayerSummary = true;
    out.runStateSymbol = in.paused ? "\xE2\x8F\xB8" : "\xE2\x96\xB6"; // ⏸ / ▶
    out.clockText = formatSimClockText(in.simTime);

    // Швидкість часу показуємо лише коли вона не ×1
    if (std::abs(in.timeScale - 1.0f) > 0.005f) {
        out.timeScaleText = formatTimeScaleCompact(in.timeScale);
    }

    if (!in.paused && in.speedCapped) {
        char realBuf[32];
        std::snprintf(realBuf, sizeof(realBuf), "(real \xC3\x97%.1f)", in.effectiveTimeScale);
        out.realScaleText = realBuf;
    }

    out.controlTaskText = formatControlTaskText(in.autonomousMode, in.taskKind, in.manualMoving, in.activeWaypointIndex);

    return out;
}

// HUD поверх карти: у Simulation, якщо шар увімкнений і не схований разом з UI
inline bool shouldShowSimulationHud(AppState mode, bool showHudLayer, bool showUi, bool hideHudWithUi) {
    if (mode != AppState::Simulation) return false;
    if (!showHudLayer) return false;
    if (!showUi && hideHudWithUi) return false;
    return true;
}
