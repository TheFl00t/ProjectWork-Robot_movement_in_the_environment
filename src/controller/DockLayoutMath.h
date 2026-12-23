#pragma once

#include "AppState.h"
#include "../view/Camera2D.h"

#include <algorithm>

// смуги зліва і справа + DockHost між ними, без перекриття
// висота смуг = висота області стиковки (dockTopY..dockBottomY)
struct WorkspaceEdgeLayout {
    Rect2D leftBarRect{ 0.0f, 0.0f, 0.0f, 0.0f };
    Rect2D rightBarRect{ 0.0f, 0.0f, 0.0f, 0.0f };
    Rect2D dockHostRect{ 0.0f, 0.0f, 0.0f, 0.0f };
};

// тільки ліва смуга і DockHost
struct WorkspaceHorizontalSplit {
    Rect2D edgeBarRect{ 0.0f, 0.0f, 0.0f, 0.0f };
    Rect2D dockHostRect{ 0.0f, 0.0f, 0.0f, 0.0f };
};

// ширина лівої смуги: в Simulation тільки вкладки згорнутих панелей,
// в Map Editor ще смуга інструментів біля краю вікна
inline float edgeBarWidthForMode(AppState state, bool showUi, float editorToolStripWidth, float collapsedTabWidth = 0.0f) {
    if (!showUi) {
        return 0.0f;
    }
    if (state == AppState::Editor) {
        return std::max(0.0f, collapsedTabWidth) + std::max(0.0f, editorToolStripWidth);
    }
    return std::max(0.0f, collapsedTabWidth);
}

// ліва область редактора: інструменти біля краю вікна, вкладки біля карти
// tabBarWidth = 0, якщо згорнутих панелей немає
struct EditorLeftBars {
    Rect2D tabBarRect{ 0.0f, 0.0f, 0.0f, 0.0f };
    Rect2D toolStripRect{ 0.0f, 0.0f, 0.0f, 0.0f };
};

inline EditorLeftBars splitEditorLeftBars(const Rect2D& leftRect, float tabBarWidth) {
    const float tabW = std::clamp(tabBarWidth, 0.0f, std::max(0.0f, leftRect.w));
    EditorLeftBars out;
    const float toolW = leftRect.w - tabW;
    out.toolStripRect = Rect2D{ leftRect.x, leftRect.y, toolW, leftRect.h };
    out.tabBarRect = Rect2D{ leftRect.x + toolW, leftRect.y, tabW, leftRect.h };
    return out;
}

inline WorkspaceEdgeLayout computeWorkspaceEdgeLayout(float screenW, float dockTopY, float dockBottomY,
                                                      float reqLeftW, float reqRightW,
                                                      float minDockHostW = 64.0f) {
    const float safeW = std::max(0.0f, screenW);
    const float totalH = std::max(1.0f, dockBottomY - dockTopY);

    // DockHost завжди лишається мінімальна ширина
    const float maxTotalSideW = std::max(0.0f, safeW - std::max(0.0f, minDockHostW));
    const float leftW = std::clamp(reqLeftW, 0.0f, maxTotalSideW);
    const float rightW = std::clamp(reqRightW, 0.0f, std::max(0.0f, maxTotalSideW - leftW));
    const float dockW = std::max(0.0f, safeW - leftW - rightW);

    WorkspaceEdgeLayout layout;
    layout.leftBarRect  = Rect2D{ 0.0f, dockTopY, leftW, totalH };
    layout.rightBarRect = Rect2D{ safeW - rightW, dockTopY, rightW, totalH };
    layout.dockHostRect = Rect2D{ leftW, dockTopY, dockW, totalH };
    return layout;
}

// дві кнопки в шапці панелі: Expand all і Collapse all
// кнопка під курсором ширшає під підпис, інша лишається compactW
enum class HeaderButtonsHover {
    None,
    Expand,               // Expand all росте ліворуч
    Collapse,             // Collapse all росте ліворуч і відсуває малу Expand all
    ExpandAfterCollapse   // курсор перейшов з Collapse all на відсунуту Expand all:
                          // вона росте праворуч, лівий край на місці
};

struct HeaderButtonsLayout {
    float expandX = 0.0f;    // лівий край кнопки Expand all
    float expandW = 0.0f;
    float collapseX = 0.0f;  // лівий край кнопки Collapse all
    float collapseW = 0.0f;
};

// рахуємо справа наліво від rightX (правий край Collapse all нерухомий)
inline HeaderButtonsLayout layoutHeaderSectionButtons(float rightX, float compactW, float expandWideW,
                                                      float collapseWideW, float gap, HeaderButtonsHover hover) {
    const float collapseWide = std::max(compactW, collapseWideW);
    HeaderButtonsLayout out;
    out.collapseW = (hover == HeaderButtonsHover::Collapse) ? collapseWide : compactW;
    out.collapseX = rightX - out.collapseW;
    if (hover == HeaderButtonsHover::ExpandAfterCollapse) {
        // лівий край там, де мала Expand all стояла біля широкої Collapse all,
        // правий - біля стиснутої, без проміжку між кнопками
        out.expandX = rightX - collapseWide - gap - compactW;
        out.expandW = (out.collapseX - gap) - out.expandX;
    } else {
        out.expandW = (hover == HeaderButtonsHover::Expand) ? std::max(compactW, expandWideW) : compactW;
        out.expandX = out.collapseX - gap - out.expandW;
    }
    return out;
}

// prevLayout - розкладка попереднього кадру, mouseX у тих самих координатах
inline HeaderButtonsHover nextHeaderButtonsHover(HeaderButtonsHover prev, const HeaderButtonsLayout& prevLayout,
                                                 float mouseX, bool mouseInRow) {
    if (!mouseInRow) {
        return HeaderButtonsHover::None;
    }
    const float expandRight = prevLayout.expandX + prevLayout.expandW;
    if (mouseX >= prevLayout.collapseX && mouseX < prevLayout.collapseX + prevLayout.collapseW) {
        return HeaderButtonsHover::Collapse;
    }
    if (mouseX >= prevLayout.expandX && mouseX < expandRight) {
        const bool cameFromCollapse =
            (prev == HeaderButtonsHover::Collapse || prev == HeaderButtonsHover::ExpandAfterCollapse);
        return cameFromCollapse ? HeaderButtonsHover::ExpandAfterCollapse : HeaderButtonsHover::Expand;
    }
    if (mouseX >= expandRight && mouseX < prevLayout.collapseX) {
        return prev;   // проміжок між кнопками: стан не міняємо, щоб не стрибали
    }
    return HeaderButtonsHover::None;
}

inline WorkspaceHorizontalSplit computeEdgeBarAndDockHost(float screenW, float dockTopY, float dockBottomY,
                                                          float requestedEdgeBarW, float minDockHostW = 64.0f) {
    const WorkspaceEdgeLayout full = computeWorkspaceEdgeLayout(
        screenW, dockTopY, dockBottomY, requestedEdgeBarW, 0.0f, minDockHostW);
    WorkspaceHorizontalSplit split;
    split.edgeBarRect = full.leftBarRect;
    split.dockHostRect = full.dockHostRect;
    return split;
}

// два сусідні вузли ділять ширину total: завузький отримує свій мінімум,
// решта йде сусіду. Мінімуми не вміщаються -> fits = false, ширини як були
struct SplitWidths {
    float first = 0.0f;
    float second = 0.0f;
    bool fits = true;
};
inline SplitWidths splitWidthsWithMin(float total, float first, float minFirst, float minSecond) {
    SplitWidths out;
    out.first = first;
    out.second = total - first;
    if (minFirst + minSecond > total) {
        out.fits = false;
        return out;
    }
    if (out.first < minFirst) out.first = minFirst;
    if (total - out.first < minSecond) out.first = total - minSecond;
    out.second = total - out.first;
    return out;
}
