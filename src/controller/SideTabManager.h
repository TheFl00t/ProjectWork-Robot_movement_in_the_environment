#pragma once

#include "AppState.h"
#include "../view/Camera2D.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <string>

// край, у який згортається панель (тільки лівий і правий)
enum class PanelEdgeSide : int {
    Left = 0,
    Right = 1
};

// Docked -> Collapsed -> Flyout -> Collapsed -> Docked
enum class PanelDockState : int {
    Docked = 0,
    Collapsed = 1,
    Flyout = 2
};

enum class CollapsiblePanelId : int {
    SimRobot = 0,
    SimNav = 1,
    SimLayers = 2,
    SimLog = 3,
    SimTelemetry = 4,
    SimCompare = 5,
    EditorMap = 6,
    EditorInspector = 7,
    EditorLog = 8,
    Count = 9
};

struct CollapsiblePanelDescriptor {
    CollapsiblePanelId id;
    AppState mode;
    const char* windowName;
    const char* displayTitle;
    const char* sideTabLabel;
    const char* modeJsonKey;
    const char* panelJsonKey;
    PanelEdgeSide defaultSide;
    float defaultSize;       // типова ширина збоку, px
};

inline constexpr std::array<CollapsiblePanelDescriptor, static_cast<size_t>(CollapsiblePanelId::Count)> COLLAPSIBLE_PANELS = {{
    { CollapsiblePanelId::SimRobot,        AppState::Simulation, "Robot",                "Robot",     "Robot",     "sim",    "robot",     PanelEdgeSide::Left,  330.0f },
    // ключ у settings.json "nav": так він записаний у старих файлах
    { CollapsiblePanelId::SimNav,          AppState::Simulation, "Route",                "Route",     "Route",     "sim",    "nav",       PanelEdgeSide::Left,  330.0f },
    { CollapsiblePanelId::SimLayers,       AppState::Simulation, "Layers",               "Layers",    "Layers",    "sim",    "layers",    PanelEdgeSide::Left,  330.0f },
    // Log за замовчуванням знизу, згортається тільки якщо пристикувати збоку
    { CollapsiblePanelId::SimLog,          AppState::Simulation, "Log###SimLogPanel",    "Log",       "Log",       "sim",    "log",       PanelEdgeSide::Left,  330.0f },
    { CollapsiblePanelId::SimTelemetry,    AppState::Simulation, "Telemetry",            "Telemetry", "Telemetry", "sim",    "telemetry", PanelEdgeSide::Left,  330.0f },
    { CollapsiblePanelId::SimCompare,      AppState::Simulation, "Compare algorithms",   "Compare algorithms", "Compare", "sim", "compare", PanelEdgeSide::Left,  330.0f },
    { CollapsiblePanelId::EditorMap,       AppState::Editor,     "Map",  "Map",       "Map",       "editor", "map",       PanelEdgeSide::Left,  280.0f },
    { CollapsiblePanelId::EditorInspector, AppState::Editor,     "Inspector",            "Inspector", "Inspector", "editor", "inspector", PanelEdgeSide::Right, 310.0f },
    { CollapsiblePanelId::EditorLog,       AppState::Editor,     "Log###EditorLogPanel", "Log",       "Log",       "editor", "log",       PanelEdgeSide::Left,  330.0f }
}};

// позиція dock-вузла до згортання, для Dock back
struct StoredDockPlacement {
    uint32_t dockNodeId = 0;   // ImGuiID вузла
    int splitDir = 0;          // 0=Left, 1=Right, 2=Up, 3=Down (як ImGuiDir)
    float splitRatio = 0.25f;  // частка ширини відносно батьківського вузла
};

struct SidePanelEntry {
    PanelDockState state = PanelDockState::Docked;
    PanelEdgeSide side = PanelEdgeSide::Left;
    float comfortableSize = 330.0f; // зручна ширина збоку, вона ж ширина flyout і після Dock back
    StoredDockPlacement storedDock;
    bool open = true;               // false = закрита хрестиком
    // для старого settings.json, де Log був згорнутий у нижню смугу:
    // на першому кадрі один раз пристикувати знизу, у файл не зберігається
    bool needsBottomRedock = false;
    // висота панелі над / під картою до згортання в рядок вкладок (row_height)
    float rowHeight = 150.0f;
};

// над картою, під картою або ніде (плаває / збоку)
enum class VerticalDock { None, Top, Bottom };

// автомат згортання панелей на лівий / правий край, без ImGui
class SideTabManager {
public:
    static constexpr size_t PANEL_COUNT = static_cast<size_t>(CollapsiblePanelId::Count);
    static constexpr float EDGE_BAR_THICKNESS = 26.0f;

    // поріг автозгортання, перевіряється тільки при відпусканні миші
    static constexpr float AUTO_COLLAPSE_WIDTH = 80.0f;

    // мінімальна зручна ширина панелі збоку
    static constexpr float MIN_SIDE_SIZE = 280.0f;
    static constexpr float MIN_FLYOUT_WIDTH = MIN_SIDE_SIZE;
    static constexpr float MAX_FLYOUT_RATIO = 0.60f;
    static constexpr float ABSOLUTE_MAX_SIDE_SIZE = 960.0f;

    std::array<SidePanelEntry, PANEL_COUNT> panels{};

    SideTabManager() {
        initDefaults();
    }

    static size_t indexOf(CollapsiblePanelId id) {
        return static_cast<size_t>(id);
    }

    static const CollapsiblePanelDescriptor& descriptor(CollapsiblePanelId id) {
        return COLLAPSIBLE_PANELS[indexOf(id)];
    }

    // панелі з розділами: тільки в них є кнопки Expand all / Collapse all
    static bool hasSections(CollapsiblePanelId id) {
        switch (id) {
            case CollapsiblePanelId::SimRobot:
            case CollapsiblePanelId::SimNav:
            case CollapsiblePanelId::SimLayers:
            case CollapsiblePanelId::EditorMap:
            case CollapsiblePanelId::EditorInspector:
                return true;
            default:
                return false;
        }
    }

    static const char* sideToString(PanelEdgeSide side) {
        return (side == PanelEdgeSide::Right) ? "right" : "left";
    }

    static PanelEdgeSide sideFromString(const std::string& str, PanelEdgeSide fallback = PanelEdgeSide::Left) {
        if (str == "left")  return PanelEdgeSide::Left;
        if (str == "right") return PanelEdgeSide::Right;
        return fallback; // сюди ж "bottom" зі старих settings.json
    }

    static int defaultSplitDirForSide(PanelEdgeSide side) {
        return (side == PanelEdgeSide::Right) ? 1 : 0; // ImGuiDir_Right : ImGuiDir_Left
    }

    // не більше ~60 % ширини області стиковки, якщо вона відома
    static float maxSideSize(float dockAreaWidth = 0.0f) {
        if (dockAreaWidth > 1.0f) {
            return std::max(MIN_SIDE_SIZE, std::floor(dockAreaWidth * MAX_FLYOUT_RATIO));
        }
        return ABSOLUTE_MAX_SIDE_SIZE;
    }

    static float clampSideSize(float value, float dockAreaWidth = 0.0f) {
        return std::clamp(value, MIN_SIDE_SIZE, maxSideSize(dockAreaWidth));
    }

    // від 280 px до ~60 % області, у вузькому вікні мінімум важливіший
    static float clampFlyoutWidth(float value, float dockAreaWidth = 0.0f) {
        const float maxW = std::max(MIN_FLYOUT_WIDTH, maxSideSize(dockAreaWidth));
        return std::clamp(value, MIN_FLYOUT_WIDTH, maxW);
    }

    // при відпусканні сплітера (не під час перетягування): < 80 px -> згорнути,
    // 80..280 px -> повернути до 280 px
    enum class SqueezeAction { None, SnapToMin, Collapse };

    static SqueezeAction squeezeActionOnRelease(float width) {
        if (width <= 1.0f) return SqueezeAction::None; // вузол ще не має розміру
        if (width < AUTO_COLLAPSE_WIDTH) return SqueezeAction::Collapse;
        if (width < MIN_SIDE_SIZE - 1.0f) return SqueezeAction::SnapToMin; // 1 px запасу на округлення
        return SqueezeAction::None;
    }

    static Rect2D flyoutRect(PanelEdgeSide side, float width, const Rect2D& dockRect) {
        const float x = (side == PanelEdgeSide::Right) ? (dockRect.x + dockRect.w - width) : dockRect.x;
        return Rect2D{ x, dockRect.y, width, dockRect.h };
    }

    // вільний край flyout: у лівого правий, у правого лівий
    static float flyoutWidthFromMouse(PanelEdgeSide side, float mouseX, const Rect2D& dockRect) {
        return (side == PanelEdgeSide::Right) ? (dockRect.x + dockRect.w - mouseX) : (mouseX - dockRect.x);
    }

    // згортаються тільки вузли повністю ліворуч або праворуч від вузла карти
    static bool detectCollapsibleSide(const Rect2D& nodeRect, const Rect2D& centralRect, PanelEdgeSide& outSide) {
        if (nodeRect.w <= 1.0f || nodeRect.h <= 1.0f || centralRect.w <= 1.0f || centralRect.h <= 1.0f) {
            return false;
        }
        constexpr float eps = 6.0f; // запас на товщину сплітера
        if (nodeRect.x + nodeRect.w <= centralRect.x + eps) {
            outSide = PanelEdgeSide::Left;
            return true;
        }
        if (nodeRect.x >= centralRect.x + centralRect.w - eps) {
            outSide = PanelEdgeSide::Right;
            return true;
        }
        return false;
    }

    // ---------- панелі над / під картою: згортання до заголовка ----------
    // панель стискається на місці до рядка вкладок, друга дія повертає висоту

    // нижче цієї висоти панель вважається згорнутою до заголовка
    static constexpr float MIN_ROW_HEIGHT = 80.0f;
    static constexpr float DEFAULT_ROW_HEIGHT = 150.0f;
    static constexpr float MAX_ROW_RATIO = 0.60f;

    // не збоку від центрального вузла і повністю вище або нижче нього
    static VerticalDock detectVerticalDock(const Rect2D& nodeRect, const Rect2D& centralRect) {
        PanelEdgeSide unusedSide = PanelEdgeSide::Left;
        if (detectCollapsibleSide(nodeRect, centralRect, unusedSide)) return VerticalDock::None;
        if (nodeRect.w <= 1.0f || nodeRect.h <= 1.0f || centralRect.w <= 1.0f || centralRect.h <= 1.0f) {
            return VerticalDock::None;
        }
        constexpr float eps = 6.0f; // запас на товщину сплітера
        if (nodeRect.y + nodeRect.h <= centralRect.y + eps) return VerticalDock::Top;
        if (nodeRect.y >= centralRect.y + centralRect.h - eps) return VerticalDock::Bottom;
        return VerticalDock::None;
    }

    // окремого прапорця немає: стан визначається висотою вузла
    static bool isRowMinimized(float height) {
        return height < MIN_ROW_HEIGHT;
    }

    // при відпусканні сплітера: стиснуту нижче 80 px згорнути до заголовка
    // headerHeight - висота рядка вкладок (якщо панель уже така, нічого не робимо)
    static bool shouldMinimizeRowOnRelease(float height, float headerHeight) {
        if (height <= 1.0f) return false; // вузол ще не має розміру
        return height < MIN_ROW_HEIGHT && height > headerHeight + 2.0f;
    }

    // не менше 80 px і не більше ~60 % висоти області стиковки
    static float clampRowHeight(float value, float dockAreaHeight = 0.0f) {
        float maxH = 2000.0f;
        if (dockAreaHeight > 1.0f) {
            maxH = std::max(MIN_ROW_HEIGHT, std::floor(dockAreaHeight * MAX_ROW_RATIO));
        }
        return std::clamp(value, MIN_ROW_HEIGHT, maxH);
    }

    // висоту запам'ятовуємо тільки в спокої і коли панель розгорнута (>= 80 px)
    void trackRowHeight(CollapsiblePanelId id, float liveHeight) {
        if (!isRowMinimized(liveHeight)) {
            entry(id).rowHeight = clampRowHeight(liveHeight);
        }
    }

    float restoreRowHeight(CollapsiblePanelId id, float dockAreaHeight) const {
        return clampRowHeight(entry(id).rowHeight, dockAreaHeight);
    }

    float dockBackTargetWidth(CollapsiblePanelId id, float dockAreaWidth) const {
        return clampSideSize(entry(id).comfortableSize, dockAreaWidth);
    }

    // перший старт без settings.json: усі панелі пристиковані й відкриті
    void initDefaults() {
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            SidePanelEntry& e = entry(desc.id);
            e = SidePanelEntry{};
            e.side = desc.defaultSide;
            e.comfortableSize = desc.defaultSize;
            e.storedDock.splitDir = defaultSplitDirForSide(desc.defaultSide);
            e.storedDock.splitRatio = 0.258f;
        }
    }

    // Window -> Reset Layout
    void resetAllDocked() {
        initDefaults();
    }

    SidePanelEntry& entry(CollapsiblePanelId id) {
        return panels[indexOf(id)];
    }

    const SidePanelEntry& entry(CollapsiblePanelId id) const {
        return panels[indexOf(id)];
    }

    bool isDocked(CollapsiblePanelId id) const {
        return entry(id).state == PanelDockState::Docked;
    }

    bool isCollapsed(CollapsiblePanelId id) const {
        return entry(id).state == PanelDockState::Collapsed;
    }

    bool isFlyout(CollapsiblePanelId id) const {
        return entry(id).state == PanelDockState::Flyout;
    }

    bool isCollapsedOrFlyout(CollapsiblePanelId id) const {
        return entry(id).state != PanelDockState::Docked;
    }

    bool hasAnyCollapsed(AppState mode) const {
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode == mode && isCollapsedOrFlyout(desc.id)) {
                return true;
            }
        }
        return false;
    }

    bool hasCollapsedOnSide(AppState mode, PanelEdgeSide side) const {
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode == mode && isCollapsedOrFlyout(desc.id) && entry(desc.id).side == side) {
                return true;
            }
        }
        return false;
    }

    float desiredEdgeBarThickness(AppState mode, PanelEdgeSide side) const {
        return hasCollapsedOnSide(mode, side) ? EDGE_BAR_THICKNESS : 0.0f;
    }

    int activeFlyoutIndex(AppState mode) const {
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode == mode && entry(desc.id).state == PanelDockState::Flyout) {
                return static_cast<int>(indexOf(desc.id));
            }
        }
        return -1;
    }

    // ширину і вузол запам'ятовуємо тільки коли панель збоку від карти, >= 280 px
    // і сплітер не тягнуть (інакше запам'яталась би стиснута ширина)
    void trackDockedGeometry(CollapsiblePanelId id, bool isSideDocked, bool isDraggingSplitter,
                             PanelEdgeSide detectedSide, float liveWidth, const StoredDockPlacement& liveDock) {
        SidePanelEntry& e = entry(id);
        if (!isSideDocked || isDraggingSplitter || e.state != PanelDockState::Docked) {
            return;
        }
        e.side = detectedSide;
        if (liveWidth >= MIN_SIDE_SIZE) {
            e.comfortableSize = clampSideSize(liveWidth);
        }
        if (liveDock.dockNodeId != 0) {
            e.storedDock = liveDock;
        }
    }

    // тільки для панелей збоку від карти: плаваючі і над / під картою -> false
    bool collapse(CollapsiblePanelId id, bool isSideDocked, PanelEdgeSide targetSide,
                  float currentWidth = 0.0f, const StoredDockPlacement* dockInfo = nullptr) {
        if (!isSideDocked) {
            return false;
        }
        SidePanelEntry& e = entry(id);
        e.side = targetSide;
        // стиснута ширина (< 280 px) не запам'ятовується
        if (currentWidth >= MIN_SIDE_SIZE) {
            e.comfortableSize = clampSideSize(currentWidth);
        } else {
            e.comfortableSize = clampSideSize(e.comfortableSize);
        }
        if (dockInfo && dockInfo->dockNodeId != 0) {
            e.storedDock = *dockInfo;
        }
        e.state = PanelDockState::Collapsed;
        return true;
    }

    // ширина flyout 280 px .. ~60 % області, вона ж піде в Dock back
    void resizeFlyout(CollapsiblePanelId id, float newWidth, float dockAreaWidth) {
        entry(id).comfortableSize = clampFlyoutWidth(newWidth, dockAreaWidth);
    }

    // клік по вкладці на крайовій смузі: відкрити flyout (інший закрити) або сховати
    void toggleFlyout(CollapsiblePanelId id) {
        SidePanelEntry& target = entry(id);
        if (target.state == PanelDockState::Flyout) {
            target.state = PanelDockState::Collapsed;
            return;
        }
        if (target.state == PanelDockState::Collapsed) {
            closeFlyout(descriptor(id).mode);
            target.state = PanelDockState::Flyout;
        }
    }

    // відкрити flyout напряму (клік по повідомленню в статус-барі, коли Log згорнутий)
    void openFlyout(CollapsiblePanelId id) {
        SidePanelEntry& target = entry(id);
        if (target.state == PanelDockState::Collapsed) {
            closeFlyout(descriptor(id).mode);
            target.state = PanelDockState::Flyout;
        }
    }

    bool closeFlyout() {
        bool closed = false;
        for (auto& p : panels) {
            if (p.state == PanelDockState::Flyout) {
                p.state = PanelDockState::Collapsed;
                closed = true;
            }
        }
        return closed;
    }

    bool closeFlyout(AppState mode) {
        bool closed = false;
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode == mode && entry(desc.id).state == PanelDockState::Flyout) {
                entry(desc.id).state = PanelDockState::Collapsed;
                closed = true;
            }
        }
        return closed;
    }

    void restoreDocked(CollapsiblePanelId id) {
        SidePanelEntry& e = entry(id);
        e.comfortableSize = clampSideSize(e.comfortableSize);
        e.state = PanelDockState::Docked;
        e.open = true;
    }

    void remapDeletedDockNode(AppState mode, uint32_t oldNodeId, uint32_t newNodeId) {
        if (oldNodeId == 0 || newNodeId == 0) return;
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode == mode && entry(desc.id).storedDock.dockNodeId == oldNodeId) {
                entry(desc.id).storedDock.dockNodeId = newNodeId;
            }
        }
    }
};
