#pragma once
// Спільне для Gui*.cpp: заголовки, сталі, малі допоміжні функції

#include "ActionInput.h"
#include "../model/SpawnMarker.h"
#include "imgui.h"
#include "imgui_internal.h"
#include "ConfigLoader.h"
#include "DockLayoutMath.h"
#include "ModeSwitch.h"
#include "StatusBarFormat.h"
#include "../view/Renderer.h"
#include "LidarProcessor.h"
#include "../constants.h"

#include "../model/Robot.h"
#include "../model/Environment.h"
#include "../model/CircleObstacle.h"
#include "../model/RectObstacle.h"

#include <iostream>
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <filesystem>

namespace GuiInternal {

// Режим програми як біт PieMode
inline unsigned pieModeOf(AppState state) {
    if (state == AppState::Editor) return PieInEditor;
    if (state == AppState::Experiments) return PieInExperiments;
    return PieInSimulation;
}

namespace fs = std::filesystem;

// Висота нижньої панелі Log у типових розкладках
constexpr float DEFAULT_LOG_PANEL_HEIGHT = 150.0f;

inline std::string displayFileName(const std::string& pathStr) {
    fs::path p = fs::u8path(pathStr);
    std::string name = p.filename().u8string();
    return name.empty() ? pathStr : name;
}

inline ImVec4 levelColor(LogLevel level, float alpha = 1.0f) {
    switch (level) {
        case LogLevel::Success: return ImVec4(0.32f, 1.0f, 0.42f, alpha);
        case LogLevel::Warning: return ImVec4(1.0f, 0.85f, 0.32f, alpha);
        case LogLevel::Error:   return ImVec4(1.0f, 0.42f, 0.42f, alpha);
        case LogLevel::Info:
        default:                return ImVec4(0.62f, 0.82f, 1.0f, alpha);
    }
}

inline const char* levelPrefix(LogLevel level) {
    switch (level) {
        case LogLevel::Success: return "[OK]";
        case LogLevel::Warning: return "[!]";
        case LogLevel::Error:   return "[ERR]";
        case LogLevel::Info:
        default:                return "[i]";
    }
}

// Коротке пояснення алгоритму для підказок
inline const char* pathAlgorithmHint(PathAlgorithm algo) {
    switch (algo) {
        case PathAlgorithm::AStarEuclid:
            return "A* with the straight-line (Euclidean) heuristic: priority = path so far + straight distance to the goal.\n"
                   "The planner of the previous version; the path goes from cell centre to cell centre (8 directions).";
        case PathAlgorithm::AStarOctile:
            return "A* with the octile heuristic: the exact distance on an 8-direction grid without obstacles.\n"
                   "The same path length as A* (Euclidean), usually fewer expanded cells.";
        case PathAlgorithm::Dijkstra:
            return "Dijkstra: no heuristic, the search spreads evenly in all directions.\n"
                   "The shortest grid path, but the most expanded cells.";
        case PathAlgorithm::GreedyBestFirst:
            return "Greedy Best-First: always goes to the cell that looks closest to the goal.\n"
                   "Very few expanded cells, but the path can be longer (it walks into dead ends).";
        case PathAlgorithm::ThetaStar:
            return "Theta*: like A*, but a cell is connected straight to an earlier cell when the line between them is free.\n"
                   "The path goes at any angle and has few points: shorter and with fewer turns.";
        default:
            return "";
    }
}

// Вікна налаштувань з'являються по центру вікна програми
inline void centerNextWindowOnAppearing() {
    ImGui::SetNextWindowPos(ImGui::GetMainViewport()->GetCenter(), ImGuiCond_Appearing, ImVec2(0.5f, 0.5f));
}

inline StatusTaskKind taskKindOf(TaskStatus status) {
    switch (status) {
        case TaskStatus::Driving: return StatusTaskKind::Driving;
        case TaskStatus::Arrived: return StatusTaskKind::Arrived;
        case TaskStatus::Blocked: return StatusTaskKind::Blocked;
        case TaskStatus::Waiting: return StatusTaskKind::Waiting;
        case TaskStatus::Idle:
        default:                  return StatusTaskKind::Idle;
    }
}

// Робот помітно рухається (для підпису "Manual: Driving")
inline bool isRobotMoving(const Robot& robot) {
    return std::abs(robot.motion.v) > 1.0f || std::abs(robot.motion.omega) > 0.03f;
}


// Підпис налаштування шару + місце під елемент керування
inline void layerSettingLabel(const char* text) {
    ImGui::AlignTextToFramePadding();
    ImGui::Text("%s", text);
    ImGui::SameLine(110.0f);
    ImGui::SetNextItemWidth(-1.0f);
}

// Колір: поле HEX + квадрат із палітрою (влазить у панель 280 px)
const ImGuiColorEditFlags kLayerColorFlags = ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_AlphaBar;

// Рядки Debug -> Autopilot calculations (вкладка Layers і меню View -> Debug)
struct DebugLayerRow {
    const char* label;
    bool* flag;
    DebugLayerId id;
    const char* colorLabel;  // підпис основного кольору
    const char* color2Label; // nullptr, якщо колір один
    const char* tooltip;
};

inline std::array<DebugLayerRow, 8> autopilotDebugRows(Scene* scene) {
    AutopilotDebugLayers& d = scene->debugLayers;
    return {{
        { "Look-ahead point", &scene->showLookAheadPoint, DebugLayerId::LookPoint, "Color:", nullptr,
          "The point on the path the autopilot aims at" },
        { "Look-ahead line", &d.lookAheadLine, DebugLayerId::LookLine, "Color:", nullptr,
          "Segment from the robot to the look-ahead point; its length is L" },
        { "Heading error", &d.headingError, DebugLayerId::Heading, "Heading:", "Angle:",
          "Robot heading and the angle alpha between it and the direction to the look-ahead point" },
        { "Pursuit arc", &d.pursuitArc, DebugLayerId::PursuitArc, "Color:", nullptr,
          "The arc the robot drives along to the look-ahead point:\nradius R = 1 / kappa, kappa = 2 * sin(alpha) / L" },
        { "Path projection", &d.pathProjection, DebugLayerId::Projection, "Color:", nullptr,
          "Nearest point of the path and the distance from the robot to it" },
        { "Corner marks", &d.cornerMarks, DebugLayerId::Corners, "Sharp:", "Kink:",
          "Path vertices ahead: sharp corners (> 60 deg, stop and turn in place)\nand kinks (20..60 deg, slow down); each kind has its own colour" },
        { "Speed limit", &d.speedLimit, DebugLayerId::SpeedLimit, "Text Color:", nullptr,
          "Commanded speed and what limits it now:\ncruise, turn, goal, sharp corner, kink, rotate in place, arrival" },
        { "Arrival circle", &d.arrivalCircle, DebugLayerId::Arrival, "Color:", nullptr,
          "Arrival tolerance around the goal: inside it the robot stops steering and brakes" },
    }};
}

// Вигляд одного шару Debug: лише поля, які шар використовує
inline void debugLayerStyleSettings(const DebugLayerRow& row, DebugLayerStyle& st) {
    const unsigned fields = debugLayerFields(row.id);

    layerSettingLabel(row.colorLabel);
    ImGui::ColorEdit4("##DebugColor", &st.color.r, kLayerColorFlags);
    if ((fields & DSF_COLOR2) && row.color2Label) {
        layerSettingLabel(row.color2Label);
        ImGui::ColorEdit4("##DebugColor2", &st.color2.r, kLayerColorFlags);
    }
    if (fields & DSF_WIDTH) {
        layerSettingLabel("Line Width:");
        ImGui::SliderFloat("##DebugLineWidth", &st.lineWidth, 1.0f, 5.0f, "%.1f");
    }
    if (fields & DSF_PATTERN) {
        layerSettingLabel("Line Style:");
        int pattern = static_cast<int>(st.pattern); // порядок пунктів = порядок у LinePattern
        if (ImGui::Combo("##DebugLinePattern", &pattern, "Solid\0Dashed\0Dotted\0")) {
            st.pattern = static_cast<LinePattern>(pattern);
        }
        if (row.id == DebugLayerId::Heading) HelpUi::itemTip("Line Style", "Style of the heading ray. The angle arc is always solid.");
    }
    if (fields & DSF_POINT) {
        layerSettingLabel("Point Size:");
        ImGui::SliderFloat("##DebugPointRadius", &st.pointRadius, 2.0f, 10.0f, "%.1f px");
    }
    if (fields & DSF_LABEL) {
        ImGui::Checkbox("Show label", &st.showLabel);
        HelpUi::itemTip("Show Label", "The number next to the line.");
    }
}

// Користувач тягне вікно, вкладку або сплітер (тоді DockBuilder* не викликати)
inline bool isUserDraggingUiOrSplitter() {
    ImGuiContext* ctx = ImGui::GetCurrentContext();
    if (!ctx) return false;
    if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) return true;
    if (ctx->MovingWindow != nullptr) return true;
    if (ctx->DragDropActive) return true;
    return false;
}

// dock-вузол належить кореневому DockSpace (не плаваючому вікну)
inline bool isDockNodeInsideRoot(ImGuiID nodeId, ImGuiID rootDockId) {
    if (nodeId == 0 || rootDockId == 0) return false;
    ImGuiDockNode* node = ImGui::DockBuilderGetNode(nodeId);
    if (!node) return false;
    ImGuiDockNode* cur = node;
    while (cur->ParentNode != nullptr) {
        cur = cur->ParentNode;
    }
    return cur->ID == rootDockId;
}

// Вузол панелі, лише якщо вона пристикована всередині rootDockId
inline ImGuiDockNode* findDockedPanelNodeInRoot(const char* windowName, ImGuiID rootDockId) {
    if (!windowName || rootDockId == 0) return nullptr;
    const ImGuiID winId = ImHashStr(windowName);
    if (ImGuiWindow* win = ImGui::FindWindowByID(winId)) {
        ImGuiDockNode* node = win->DockNode;
        if (!node || node->IsCentralNode() || node->IsFloatingNode()) return nullptr;
        if (!isDockNodeInsideRoot(node->ID, rootDockId)) return nullptr;
        return node;
    }
    if (ImGuiWindowSettings* ws = ImGui::FindWindowSettingsByID(winId)) {
        if (ws->DockId != 0 && isDockNodeInsideRoot(ws->DockId, rootDockId)) {
            ImGuiDockNode* node = ImGui::DockBuilderGetNode(ws->DockId);
            if (node && !node->IsCentralNode() && !node->IsFloatingNode()) return node;
        }
    }
    return nullptr;
}

enum class CollapseAvailability {
    Allowed,       // ліворуч або праворуч від карти
    NotSideDocked  // плаваюче вікно або панель над/під картою
};

// Чи можна згорнути панель із таким вузлом і в який край
inline CollapseAvailability collapseAvailabilityForNode(const ImGuiDockNode* node, const Rect2D& centralRect, PanelEdgeSide& outSide) {
    if (!node) return CollapseAvailability::NotSideDocked;
    const Rect2D nodeRect{ node->Pos.x, node->Pos.y, node->Size.x, node->Size.y };
    if (!SideTabManager::detectCollapsibleSide(nodeRect, centralRect, outSide)) {
        return CollapseAvailability::NotSideDocked;
    }
    return CollapseAvailability::Allowed;
}

// Найменша ширина вузла: панель 280 px, карта 120 px.
// Спліт по X: сума + сплітер, один над одним: більша з двох
inline float dockNodeMinWidth(const ImGuiDockNode* node) {
    if (!node || !node->IsVisible) return 0.0f;
    const ImGuiDockNode* a = node->ChildNodes[0];
    const ImGuiDockNode* b = node->ChildNodes[1];
    if (!a && !b) return node->IsCentralNode() ? 120.0f : SideTabManager::MIN_SIDE_SIZE;
    const float minA = dockNodeMinWidth(a);
    const float minB = dockNodeMinWidth(b);
    if (node->SplitAxis != ImGuiAxis_X) return std::max(minA, minB);
    const bool both = a && b && a->IsVisible && b->IsVisible;
    return minA + minB + (both ? ImGui::GetStyle().DockingSeparatorSize : 0.0f);
}

// Повертає колонкам панелей мінімальну ширину (запас віддає карта).
// Викликати лише в кадр відпускання сплітера. true = щось змінено
inline bool enforceDockMinWidths(ImGuiDockNode* node, float width) {
    if (!node || !node->IsVisible) return false;
    ImGuiDockNode* a = node->ChildNodes[0];
    ImGuiDockNode* b = node->ChildNodes[1];
    if (!a || !b) return false; // лист: ширину вже задав батьківський вузол
    if (!a->IsVisible) return enforceDockMinWidths(b, width);
    if (!b->IsVisible) return enforceDockMinWidths(a, width);
    if (node->SplitAxis != ImGuiAxis_X) {
        const bool changedA = enforceDockMinWidths(a, width);
        const bool changedB = enforceDockMinWidths(b, width);
        return changedA || changedB;
    }
    const float total = width - ImGui::GetStyle().DockingSeparatorSize;
    const SplitWidths split = splitWidthsWithMin(total, a->Size.x, dockNodeMinWidth(a), dockNodeMinWidth(b));
    bool changed = false;
    if (split.fits && std::abs(split.first - a->Size.x) > 0.5f) {
        auto keepHeight = [](const ImGuiDockNode* n) {
            if (n->SizeRef.y > 1.0f) return n->SizeRef.y;
            return (n->Size.y > 1.0f) ? n->Size.y : 200.0f;
        };
        ImGui::DockBuilderSetNodeSize(a->ID, ImVec2(split.first, keepHeight(a)));
        ImGui::DockBuilderSetNodeSize(b->ID, ImVec2(split.second, keepHeight(b)));
        changed = true;
    }
    const float widthA = split.fits ? split.first : a->Size.x;
    const float widthB = split.fits ? split.second : b->Size.x;
    const bool changedA = enforceDockMinWidths(a, widthA);
    const bool changedB = enforceDockMinWidths(b, widthB);
    return changed || changedA || changedB;
}

// Рядок панелі над/під картою: найвищий предок із вертикальним сплітом (SplitAxis Y)
inline ImGuiDockNode* dockRowOfNode(ImGuiDockNode* node) {
    ImGuiDockNode* row = node;
    while (row && row->ParentNode && row->ParentNode->SplitAxis != ImGuiAxis_Y) {
        row = row->ParentNode;
    }
    return (row && row->ParentNode) ? row : nullptr;
}

// Задає рядку панелі висоту (лише за явною подією), залишок бере сусідній вузол
inline void applyDockRowHeight(ImGuiDockNode* node, float height) {
    ImGuiDockNode* row = dockRowOfNode(node);
    if (!row || row->IsCentralNode()) return;
    ImGuiDockNode* parent = row->ParentNode;
    auto keepWidth = [](const ImGuiDockNode* n) {
        if (n->SizeRef.x > 1.0f) return n->SizeRef.x;
        return (n->Size.x > 1.0f) ? n->Size.x : 200.0f;
    };
    ImGui::DockBuilderSetNodeSize(row->ID, ImVec2(keepWidth(row), height));

    ImGuiDockNode* sibling = (parent->ChildNodes[0] == row) ? parent->ChildNodes[1] : parent->ChildNodes[0];
    const float rest = parent->Size.y - height - ImGui::GetStyle().DockingSeparatorSize;
    if (sibling && rest > 32.0f) {
        ImGui::DockBuilderSetNodeSize(sibling->ID, ImVec2(keepWidth(sibling), rest));
    }
}

// Вузол над або під картою (тоді панель згортається до заголовка)
inline VerticalDock verticalDockOfNode(const ImGuiDockNode* node, const Rect2D& centralRect) {
    if (!node) return VerticalDock::None;
    const Rect2D nodeRect{ node->Pos.x, node->Pos.y, node->Size.x, node->Size.y };
    return SideTabManager::detectVerticalDock(nodeRect, centralRect);
}

// Напрям спліту відносно батьківського вузла (0=Left, 1=Right, 2=Up, 3=Down)
inline int detectNodeSplitDir(const ImGuiDockNode* node) {
    if (!node || !node->ParentNode || !node->ParentNode->IsSplitNode()) {
        return 0;
    }
    const ImGuiDockNode* parent = node->ParentNode;
    const bool isFirst = (parent->ChildNodes[0] == node);
    if (parent->SplitAxis == ImGuiAxis_X) {
        return isFirst ? 0 : 1;
    }
    return isFirst ? 2 : 3;
}

} // namespace GuiInternal
