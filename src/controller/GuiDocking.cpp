// розкладка панелей: типові розкладки, згортання до краю, бічні смуги, flyout
#include "GuiManager.h"
#include "GuiManagerInternal.h"

using namespace GuiInternal;

void GuiManager::buildDefaultSimulationLayout(ImGuiID dockId, ImVec2 pos, ImVec2 size) {
    ImGui::DockBuilderRemoveNode(dockId);
    ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(dockId, pos);
    ImGui::DockBuilderSetNodeSize(dockId, size);

    ImGuiID mainId = dockId;
    float bottomRatio = std::clamp(DEFAULT_LOG_PANEL_HEIGHT / std::max(300.0f, size.y), 0.12f, 0.34f);
    ImGuiID bottomId = ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Down, bottomRatio, nullptr, &mainId);

    float leftRatio = std::clamp(330.0f / std::max(450.0f, size.x), 0.21f, 0.34f);
    ImGuiID leftId = ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Left, leftRatio, nullptr, &mainId);

    ImGui::DockBuilderDockWindow("Robot", leftId);
    ImGui::DockBuilderDockWindow("Route", leftId);
    ImGui::DockBuilderDockWindow("Layers", leftId);
    // нижня панель: Telemetry | Compare algorithms | Log, обрана Telemetry
    ImGui::DockBuilderDockWindow("Telemetry", bottomId);
    ImGui::DockBuilderDockWindow("Compare algorithms", bottomId);
    ImGui::DockBuilderDockWindow("Log###SimLogPanel", bottomId);

    if (ImGuiDockNode* leftNode = ImGui::DockBuilderGetNode(leftId)) {
        leftNode->SelectedTabId = ImHashStr("Robot");
    }
    if (ImGuiDockNode* bottomNode = ImGui::DockBuilderGetNode(bottomId)) {
        bottomNode->SelectedTabId = ImHashStr("Telemetry");
    }

    ImGui::DockBuilderFinish(dockId);
}

void GuiManager::buildDefaultEditorLayout(ImGuiID dockId, ImVec2 pos, ImVec2 size) {
    ImGui::DockBuilderRemoveNode(dockId);
    ImGui::DockBuilderAddNode(dockId, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodePos(dockId, pos);
    ImGui::DockBuilderSetNodeSize(dockId, size);

    ImGuiID mainId = dockId;
    float bottomRatio = std::clamp(DEFAULT_LOG_PANEL_HEIGHT / std::max(300.0f, size.y), 0.12f, 0.34f);
    ImGuiID bottomId = ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Down, bottomRatio, nullptr, &mainId);

    // 280 px = SideTabManager::MIN_SIDE_SIZE
    float leftRatio = std::clamp(280.0f / std::max(550.0f, size.x), 0.18f, 0.30f);
    ImGuiID leftId = ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Left, leftRatio, nullptr, &mainId);

    float remWidth = std::max(300.0f, size.x * (1.0f - leftRatio));
    float rightRatio = std::clamp(310.0f / remWidth, 0.22f, 0.36f);
    ImGuiID rightId = ImGui::DockBuilderSplitNode(mainId, ImGuiDir_Right, rightRatio, nullptr, &mainId);

    ImGui::DockBuilderDockWindow("Map", leftId);
    ImGui::DockBuilderDockWindow("Inspector", rightId);
    ImGui::DockBuilderDockWindow("Log###EditorLogPanel", bottomId);

    ImGui::DockBuilderFinish(dockId);
}

void GuiManager::renderPanelBodyById(CollapsiblePanelId id, bool scrollToTop, Scene* scene, MapEditor* editor,
                                     FixedStepper& stepper, const Camera2D& camera, SessionContext& session) {
    const CollapsiblePanelDescriptor& desc = SideTabManager::descriptor(id);
    currentSectionPanel = std::string(desc.modeJsonKey) + "." + desc.panelJsonKey;
    // знімок розділів до малювання, щоб потім побачити, чи щось змінилось
    const SectionStore groupsBefore = session.sectionGroups;
    if (sectionsCommand != SectionsCommand::None) {
        session.sectionGroups.setAllOpen(currentSectionPanel, sectionsCommand == SectionsCommand::ExpandAll);
    }

    switch (id) {
        case CollapsiblePanelId::SimRobot:
        case CollapsiblePanelId::SimNav:
            // під час Replay параметри робота і маршрут видно, але змінити не можна
            if (replay.active) {
                ImGui::TextColored(UiTheme::ColorImportant, "Replay of run #%d: locked", replay.run.runNumber);
                { ImGui::SameLine(0.0f, 6.0f); HelpText markHelp; markHelp.title = "Replay"; markHelp.what = "The values of the recorded run are shown. Use \"Exit replay\" or \"Edit this run\" in the bottom bar."; HelpUi::marker(markHelp); }
            }
            ImGui::BeginDisabled(replay.active);
            if (id == CollapsiblePanelId::SimRobot) renderSimRobotTabBody(scene, editor, stepper, camera, session);
            else renderSimNavTabBody(scene, session);
            ImGui::EndDisabled();
            break;
        case CollapsiblePanelId::SimLayers:   renderSimLayersTabBody(scene, editor, camera, session); break;
        case CollapsiblePanelId::SimTelemetry: renderSimTelemetryPanelBody(scene, session); break;
        case CollapsiblePanelId::SimCompare:   renderSimComparePanelBody(scene, session); break;
        case CollapsiblePanelId::SimLog:
        case CollapsiblePanelId::EditorLog:   renderLogPanelBody(scrollToTop, session); break;
        case CollapsiblePanelId::EditorMap:       renderEditorMapPanelBody(scene, editor, session); break;
        case CollapsiblePanelId::EditorInspector: renderEditorInspectorBody(scene, editor, session); break;
        case CollapsiblePanelId::Count:
        default: break;
    }
    // розділ розкрили або згорнули -> одразу зберігаємо
    if (!(groupsBefore == session.sectionGroups)) {
        saveSessionSettings(scene, editor, camera, session);
    }
    // команду Expand all / Collapse all вміст панелі вже виконав
    sectionsCommand = SectionsCommand::None;
}

bool& GuiManager::panelVisibleFlag(CollapsiblePanelId id, SessionContext& session) {
    return session.sideTabs.entry(id).open;
}

std::string GuiManager::formatSideTabLabel(CollapsiblePanelId id, const SessionContext& session) const {
    const CollapsiblePanelDescriptor& desc = SideTabManager::descriptor(id);
    if (id == CollapsiblePanelId::SimLog || id == CollapsiblePanelId::EditorLog) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s (%zu)", desc.sideTabLabel, session.statusLog.entries().size());
        return buf;
    }
    return desc.sideTabLabel;
}

namespace {
// колонка панелі: найвищий предок вузла, ширину якого задає спліт по X
// (панелі збоку можуть стояти одна над одною, тоді ширину має вся колонка)
ImGuiDockNode* dockColumnOfNode(ImGuiDockNode* node) {
    ImGuiDockNode* col = node;
    while (col && col->ParentNode && col->ParentNode->SplitAxis != ImGuiAxis_X) {
        col = col->ParentNode;
    }
    return (col && col->ParentNode) ? col : nullptr;
}

// викликати тільки за явною подією (Dock back), не щокадру
// ImGui ділить ширину батька між дітьми за їхніми SizeRef, а після сплітера SizeRef
// лишається стиснутим. Тому задаємо SizeRef і колонці, і сусідньому вузлу
void applyDockColumnWidth(ImGuiDockNode* node, float width) {
    ImGuiDockNode* col = dockColumnOfNode(node);
    if (!col || col->IsCentralNode()) return;
    ImGuiDockNode* parent = col->ParentNode;
    auto keepHeight = [](const ImGuiDockNode* n) {
        if (n->SizeRef.y > 1.0f) return n->SizeRef.y;
        return (n->Size.y > 1.0f) ? n->Size.y : 200.0f;
    };
    ImGui::DockBuilderSetNodeSize(col->ID, ImVec2(width, keepHeight(col)));

    ImGuiDockNode* sibling = (parent->ChildNodes[0] == col) ? parent->ChildNodes[1] : parent->ChildNodes[0];
    const float rest = parent->Size.x - width - ImGui::GetStyle().DockingSeparatorSize;
    if (sibling && rest > 32.0f) {
        ImGui::DockBuilderSetNodeSize(sibling->ID, ImVec2(rest, keepHeight(sibling)));
    }
}

// текст, повернутий на 90°: малюємо горизонтально в запасному місці,
// потім кожну вершину повертаємо навколо центру
// проти годинникової: (dx, dy) -> (dy, -dx), за годинниковою: (dx, dy) -> (-dy, dx)
void addTextRotated90(ImDrawList* dl, ImVec2 targetCenter, ImU32 col, const char* text, bool clockwise) {
    if (!dl || !text || !text[0]) return;
    const ImVec2 sz = ImGui::CalcTextSize(text);
    const ImVec2 srcOrigin(200.0f, 200.0f);
    const float srcCenterX = srcOrigin.x + sz.x * 0.5f;
    const float srcCenterY = srcOrigin.y + sz.y * 0.5f;

    dl->PushClipRect(ImVec2(0.0f, 0.0f), ImVec2(4096.0f, 4096.0f), false);
    const int vtxStart = dl->VtxBuffer.Size;
    dl->AddText(srcOrigin, col, text);
    const int vtxEnd = dl->VtxBuffer.Size;

    for (int i = vtxStart; i < vtxEnd; ++i) {
        ImDrawVert& v = dl->VtxBuffer[i];
        const float dx = v.pos.x - srcCenterX;
        const float dy = v.pos.y - srcCenterY;
        if (clockwise) {
            v.pos.x = std::floor(targetCenter.x - dy + 0.5f);
            v.pos.y = std::floor(targetCenter.y + dx + 0.5f);
        } else {
            v.pos.x = std::floor(targetCenter.x + dy + 0.5f);
            v.pos.y = std::floor(targetCenter.y - dx + 0.5f);
        }
    }
    dl->PopClipRect();
}

// іконка згортання панелі (|< вліво, >| вправо)
void drawCollapseToSideIcon(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, PanelEdgeSide side) {
    const float cx = (a.x + b.x) * 0.5f;
    const float cy = (a.y + b.y) * 0.5f;
    if (side == PanelEdgeSide::Right) {
        dl->AddLine(ImVec2(cx + 5.0f, cy - 4.5f), ImVec2(cx + 5.0f, cy + 4.5f), col, 1.6f);
        dl->AddLine(ImVec2(cx - 3.5f, cy - 4.0f), ImVec2(cx + 1.5f, cy), col, 1.6f);
        dl->AddLine(ImVec2(cx + 1.5f, cy), ImVec2(cx - 3.5f, cy + 4.0f), col, 1.6f);
    } else {
        dl->AddLine(ImVec2(cx - 5.0f, cy - 4.5f), ImVec2(cx - 5.0f, cy + 4.5f), col, 1.6f);
        dl->AddLine(ImVec2(cx + 3.5f, cy - 4.0f), ImVec2(cx - 1.5f, cy), col, 1.6f);
        dl->AddLine(ImVec2(cx - 1.5f, cy), ImVec2(cx + 3.5f, cy + 4.0f), col, 1.6f);
    }
}

void drawPinIcon(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
    const float cx = (a.x + b.x) * 0.5f;
    const float cy = (a.y + b.y) * 0.5f;
    dl->AddLine(ImVec2(cx - 1.0f, cy - 5.2f), ImVec2(cx + 5.0f, cy + 0.8f), col, 1.8f);
    dl->AddLine(ImVec2(cx + 0.5f, cy - 3.6f), ImVec2(cx - 2.6f, cy - 0.5f), col, 1.6f);
    dl->AddLine(ImVec2(cx + 3.6f, cy - 0.5f), ImVec2(cx + 0.5f, cy + 2.6f), col, 1.6f);
    dl->AddLine(ImVec2(cx - 3.4f, cy - 1.3f), ImVec2(cx + 1.3f, cy + 3.4f), col, 1.6f);
    dl->AddLine(ImVec2(cx - 1.2f, cy + 1.2f), ImVec2(cx - 5.2f, cy + 5.2f), col, 1.6f);
}

// розкрити всі розділи: ^ над v, згорнути: v над ^
void drawSectionsIcon(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col, bool expand) {
    const float cx = (a.x + b.x) * 0.5f;
    const float cy = (a.y + b.y) * 0.5f;
    const float halfW = 4.0f;
    const float nearY = 2.0f;    // від центру кнопки до ближнього краю стрілки
    const float farY = 5.5f;
    // вістря назовні (розкрити) або до центру (згорнути)
    const float tip = expand ? farY : nearY;
    const float base = expand ? nearY : farY;
    dl->AddLine(ImVec2(cx - halfW, cy - base), ImVec2(cx, cy - tip), col, 1.6f);
    dl->AddLine(ImVec2(cx, cy - tip), ImVec2(cx + halfW, cy - base), col, 1.6f);
    dl->AddLine(ImVec2(cx - halfW, cy + base), ImVec2(cx, cy + tip), col, 1.6f);
    dl->AddLine(ImVec2(cx, cy + tip), ImVec2(cx + halfW, cy + base), col, 1.6f);
}
} // namespace

void GuiManager::executeCollapsePanel(CollapsiblePanelId id, ImGuiID modeDockId, ImVec2 dockHostSize,
                                      Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session) {
    const CollapsiblePanelDescriptor& desc = SideTabManager::descriptor(id);
    ImGuiDockNode* node = findDockedPanelNodeInRoot(desc.windowName, modeDockId);

    // згортаються тільки панелі збоку від карти (плаваючі та верхні / нижні ніколи)
    PanelEdgeSide side = PanelEdgeSide::Left;
    if (collapseAvailabilityForNode(node, centralViewportRect, side) != CollapseAvailability::Allowed) {
        return;
    }

    const float liveWidth = node->Size.x;
    const float hostWidth = std::max(360.0f, dockHostSize.x);

    StoredDockPlacement dockInfo = session.sideTabs.entry(id).storedDock;
    dockInfo.dockNodeId = node->ID;
    dockInfo.splitDir = detectNodeSplitDir(node);
    const float refWidth = (liveWidth >= SideTabManager::MIN_SIDE_SIZE)
        ? liveWidth
        : session.sideTabs.entry(id).comfortableSize;
    dockInfo.splitRatio = std::clamp(refWidth / hostWidth, 0.14f, 0.55f);

    if (session.sideTabs.collapse(id, true, side, liveWidth, &dockInfo)) {
        saveIniAfterReset = true;
        saveSessionSettings(scene, editor, camera, session);
    }
}

void GuiManager::executeRestorePanelDocked(CollapsiblePanelId id, ImGuiID modeDockId, ImVec2 dockHostSize,
                                           Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session) {
    const size_t idx = SideTabManager::indexOf(id);
    const CollapsiblePanelDescriptor& desc = SideTabManager::descriptor(id);
    SidePanelEntry& entry = session.sideTabs.entry(id);
    const PanelEdgeSide side = entry.side;

    // ширина після Dock back: зручна (до стискання) або ширина flyout, >= 280 px
    const float targetWidth = session.sideTabs.dockBackTargetWidth(id, dockHostSize.x);
    entry.comfortableSize = targetWidth;

    const uint32_t oldNodeId = entry.storedDock.dockNodeId;
    ImGuiID targetNodeId = 0;

    // 1. Старий dock-вузол ще існує всередині DockSpace: повертаємо панель у нього.
    // ImGui перевикористовує ID видалених вузлів, тому приймаємо тільки вузол на тому ж боці
    if (oldNodeId != 0 && isDockNodeInsideRoot(oldNodeId, modeDockId)) {
        ImGuiDockNode* existing = ImGui::DockBuilderGetNode(oldNodeId);
        if (existing && !existing->IsCentralNode() && !existing->IsSplitNode()) {
            PanelEdgeSide existingSide = side;
            const bool sameSide = !existing->IsVisible ||
                (SideTabManager::detectCollapsibleSide(
                     Rect2D{ existing->Pos.x, existing->Pos.y, existing->Size.x, existing->Size.y },
                     centralViewportRect, existingSide) && existingSide == side);
            if (sameSide) {
                targetNodeId = oldNodeId;
            }
        }
    }

    // 2. Інша панель цього режиму на тому ж боці: стаємо вкладкою поруч
    if (targetNodeId == 0) {
        for (const auto& other : COLLAPSIBLE_PANELS) {
            if (other.mode != desc.mode || other.id == id || !session.sideTabs.isDocked(other.id)) continue;
            if (!session.sideTabs.entry(other.id).open) continue;
            ImGuiDockNode* otherNode = findDockedPanelNodeInRoot(other.windowName, modeDockId);
            PanelEdgeSide otherSide = PanelEdgeSide::Left;
            if (otherNode && otherNode->IsVisible &&
                SideTabManager::detectCollapsibleSide(
                    Rect2D{ otherNode->Pos.x, otherNode->Pos.y, otherNode->Size.x, otherNode->Size.y },
                    centralViewportRect, otherSide) &&
                otherSide == side) {
                targetNodeId = otherNode->ID;
                break;
            }
        }
    }

    // 3. Новий спліт центрального вузла на тому ж боці
    if (targetNodeId == 0) {
        ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(modeDockId);
        if (central != nullptr) {
            const ImGuiDir dir = (side == PanelEdgeSide::Right) ? ImGuiDir_Right : ImGuiDir_Left;
            const float baseWidth = std::max(360.0f, central->Size.x > 1.0f ? central->Size.x : dockHostSize.x);
            const float ratio = std::clamp(targetWidth / baseWidth, 0.10f, 0.60f);
            targetNodeId = ImGui::DockBuilderSplitNode(central->ID, dir, ratio, nullptr, nullptr);
        } else {
            targetNodeId = modeDockId;
        }
    }

    // інші згорнуті панелі, що пам'ятали той самий вузол, повернуться разом із цією
    if (oldNodeId != 0 && targetNodeId != oldNodeId) {
        session.sideTabs.remapDeletedDockNode(desc.mode, oldNodeId, targetNodeId);
    }
    entry.storedDock.dockNodeId = targetNodeId;

    // ширину колонки задаємо завжди явно: ImGui пам'ятає стиснутий SizeRef вузла
    if (ImGuiDockNode* targetNode = ImGui::DockBuilderGetNode(targetNodeId)) {
        applyDockColumnWidth(targetNode, targetWidth);
        ImGui::DockBuilderDockWindow(desc.windowName, targetNodeId);
        if (targetNode->TabBar) {
            targetNode->TabBar->NextSelectedTabId = ImHashStr(desc.windowName);
        }
        targetNode->SelectedTabId = ImHashStr(desc.windowName);
        ImGui::DockBuilderFinish(modeDockId);
    }

    session.sideTabs.restoreDocked(id);
    pendingFocusPanel[idx] = true;
    if (id == CollapsiblePanelId::SimLog) {
        focusSimLogNextFrame = true;
    } else if (id == CollapsiblePanelId::EditorLog) {
        focusEditorLogNextFrame = true;
    }

    // через кілька кадрів перевіримо фактичну ширину (verifyDockBackWidth)
    dockBackCheckPanel = static_cast<int>(idx);
    dockBackTargetWidth = targetWidth;
    dockBackCheckFrames = 3;
    dockBackRetried = false;

    autoCollapseGraceFrames = 8;
    wasDraggingDockSplitter = false;
    saveIniAfterReset = true;
    saveSessionSettings(scene, editor, camera, session);
}

// після Dock back: порівнює фактичну ширину колонки з цільовою, пише рядок у Log
// якщо ImGui дав іншу ширину, один раз задає її повторно
void GuiManager::verifyDockBackWidth(ImGuiID modeDockId, bool draggingUiNow, SessionContext& session) {
    if (dockBackCheckPanel < 0 || draggingUiNow) return;
    if (--dockBackCheckFrames > 0) return;

    const CollapsiblePanelId id = static_cast<CollapsiblePanelId>(dockBackCheckPanel);
    const CollapsiblePanelDescriptor& desc = SideTabManager::descriptor(id);
    ImGuiDockNode* node = findDockedPanelNodeInRoot(desc.windowName, modeDockId);
    ImGuiDockNode* col = node ? dockColumnOfNode(node) : nullptr;
    const float actualWidth = col ? col->Size.x : (node ? node->Size.x : 0.0f);
    const bool widthOk = (node != nullptr) && (std::abs(actualWidth - dockBackTargetWidth) <= 2.0f);

    if (node && !widthOk && !dockBackRetried) {
        dockBackRetried = true;
        dockBackCheckFrames = 3;
        autoCollapseGraceFrames = 8;
        applyDockColumnWidth(node, dockBackTargetWidth);
        saveIniAfterReset = true;
        return;
    }

    char msg[160];
    std::snprintf(msg, sizeof(msg), "Dock back %s: target %.0f px -> actual %.0f px%s",
                  desc.displayTitle, dockBackTargetWidth, actualWidth, dockBackRetried ? " (re-applied)" : "");
    if (widthOk) {
        session.statusLog.info(msg);
    } else {
        session.statusLog.warning(msg);
    }
    dockBackCheckPanel = -1;
}

// кнопки Expand all / Collapse all для шапки панелі і flyout, rightEdgeX у координатах вікна
// натискання тільки записує sectionsCommand, виконує її вміст панелі в цьому ж кадрі
bool GuiManager::renderHeaderSectionButtons(CollapsiblePanelId id, float rightEdgeX, float btnW, float btnH) {
    if (!SideTabManager::hasSections(id)) {
        return false;
    }

    static constexpr const char* kLabels[2] = { "Expand all", "Collapse all" };
    static constexpr const char* kIds[2] = { "##ExpandAllSectionsBtn", "##CollapseAllSectionsBtn" };
    const float textPad = 7.0f;   // відступ підпису від лівого краю широкої кнопки
    const float gap = 3.0f;

    // ширина з підписом = підпис + місце під іконку
    float wideW[2];
    for (int i = 0; i < 2; ++i) {
        wideW[i] = textPad + ImGui::CalcTextSize(kLabels[i]).x + btnW;
    }

    // ставимо курсор ImGui у рядок шапки, щоб узнати екранні координати рядка кнопок
    ImGui::SameLine(rightEdgeX);
    const ImVec2 rowPos = ImGui::GetCursorScreenPos();
    const ImVec2 mouse = ImGui::GetIO().MousePos;
    const float mouseX = mouse.x - (rowPos.x - rightEdgeX);   // у координатах вікна, як rightEdgeX
    // курсор у рядку кнопок: над цим вікном, на висоті кнопок
    // і мишею не тягнуть щось стороннє (сплітер, повзунок)
    const ImGuiID activeId = GImGui->ActiveId;
    const bool otherItemActive = activeId != 0 && activeId != ImGui::GetID(kIds[0]) && activeId != ImGui::GetID(kIds[1]);
    const bool mouseInRow = !otherItemActive &&
                            ImGui::IsWindowHovered(ImGuiHoveredFlags_AllowWhenBlockedByActiveItem) &&
                            mouse.y >= rowPos.y && mouse.y < rowPos.y + btnH;

    // стан кнопок: з розкладки попереднього кадру і положення курсора (DockLayoutMath.h)
    HeaderButtonsHover& hover = headerButtonsHover[SideTabManager::indexOf(id)];
    const HeaderButtonsLayout prevLay = layoutHeaderSectionButtons(rightEdgeX, btnW, wideW[0], wideW[1], gap, hover);
    hover = nextHeaderButtonsHover(hover, prevLay, mouseX, mouseInRow);

    const HeaderButtonsLayout lay = layoutHeaderSectionButtons(rightEdgeX, btnW, wideW[0], wideW[1], gap, hover);
    const float xs[2] = { lay.expandX, lay.collapseX };
    const float ws[2] = { lay.expandW, lay.collapseW };
    const float minX = ImGui::GetWindowContentRegionMin().x;   // не виходимо за лівий край вмісту вікна

    bool anyHovered = false;
    for (int i = 0; i < 2; ++i) {
        ImGui::SameLine(std::max(minX, xs[i]));
        const bool clicked = ImGui::Button(kIds[i], ImVec2(ws[i], btnH));
        const bool isHovered = ImGui::IsItemHovered();
        anyHovered = anyHovered || isHovered;

        const ImVec2 a = ImGui::GetItemRectMin();
        const ImVec2 b = ImGui::GetItemRectMax();
        const ImU32 col = isHovered ? IM_COL32(245, 250, 255, 255) : IM_COL32(190, 200, 218, 230);
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const float textY = a.y + (b.y - a.y - ImGui::GetTextLineHeight()) * 0.5f;
        // іконка лишається там, де була до розширення
        if (i == 0 && hover == HeaderButtonsHover::ExpandAfterCollapse) {
            // Expand all виросла праворуч: іконка ліворуч, підпис за нею
            drawSectionsIcon(dl, a, ImVec2(a.x + btnW, b.y), col, true);
            dl->AddText(ImVec2(a.x + btnW, textY), col, kLabels[i]);
        } else {
            // мала або виросла ліворуч: іконка праворуч, підпис ліворуч від неї
            drawSectionsIcon(dl, ImVec2(b.x - btnW, a.y), b, col, i == 0);
            if (ws[i] > btnW + 0.5f) {
                dl->AddText(ImVec2(a.x + textPad, textY), col, kLabels[i]);
            }
        }

        if (clicked) {
            sectionsCommand = (i == 0) ? SectionsCommand::ExpandAll : SectionsCommand::CollapseAll;
        }
    }
    return anyHovered;
}

void GuiManager::renderDockedPanelHeader(CollapsiblePanelId id, const char* subtitle, ImGuiID modeDockId) {
    const CollapsiblePanelDescriptor& desc = SideTabManager::descriptor(id);
    ImGuiDockNode* dockedNode = findDockedPanelNodeInRoot(desc.windowName, modeDockId);

    // підзаголовок обрізаємо по ширині: звичайний текст ImGui розширює вміст панелі,
    // і вона починає прокручуватись убік. Повний текст у підказці
    {
        const float buttonsW = 3.0f * (22.0f + 3.0f) + 6.0f; // Expand all, Collapse all, кнопка панелі
        const float availW = std::max(20.0f, ImGui::GetContentRegionAvail().x - buttonsW);
        const float textW = ImGui::CalcTextSize(subtitle).x;
        const float shownW = std::min(textW, availW);
        const ImVec2 p = ImGui::GetCursorScreenPos();
        const float rowH = ImGui::GetFrameHeight();
        ImGui::Dummy(ImVec2(shownW, rowH));
        ImDrawList* dl = ImGui::GetWindowDrawList();
        dl->PushClipRect(p, ImVec2(p.x + shownW, p.y + rowH), true);
        dl->AddText(ImVec2(p.x, p.y + ImGui::GetStyle().FramePadding.y), ImGui::GetColorU32(UiTheme::ColorLight), subtitle);
        dl->PopClipRect();
        if (textW > availW) HelpUi::itemTip(subtitle, "");
    }

    // Collapse to side тільки в панелей збоку від карти
    PanelEdgeSide side = PanelEdgeSide::Left;
    const bool canCollapse =
        collapseAvailabilityForNode(dockedNode, centralViewportRect, side) == CollapseAvailability::Allowed;
    const bool canMinimize = !canCollapse && verticalDockOfNode(dockedNode, centralViewportRect) != VerticalDock::None;

    // Expand all / Collapse all ліворуч від кнопки згортання панелі
    {
        const float btnW = 22.0f;
        const float btnH = 20.0f;
        const float contentRightX = ImGui::GetWindowContentRegionMax().x;
        const float sectionsRightX = (canCollapse || canMinimize) ? contentRightX - btnW - 3.0f : contentRightX;
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.21f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.30f, 0.38f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.24f, 0.32f, 1.0f));
        renderHeaderSectionButtons(id, sectionsRightX, btnW, btnH);
        ImGui::PopStyleColor(3);
    }

    if (canCollapse) {
        const float btnW = 22.0f;
        const float btnH = 20.0f;
        const float rightX = ImGui::GetWindowContentRegionMax().x - btnW;
        if (rightX > ImGui::GetCursorPosX() + 6.0f) {
            ImGui::SameLine(rightX);
        } else {
            ImGui::SameLine();
        }

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.21f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.30f, 0.38f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.24f, 0.32f, 1.0f));
        char btnId[64];
        std::snprintf(btnId, sizeof(btnId), "##CollapseSideBtn_%s_%s", desc.modeJsonKey, desc.panelJsonKey);
        const bool clicked = ImGui::Button(btnId, ImVec2(btnW, btnH));
        ImGui::PopStyleColor(3);

        ImVec2 a = ImGui::GetItemRectMin();
        ImVec2 b = ImGui::GetItemRectMax();
        ImU32 iconCol = ImGui::IsItemHovered() ? IM_COL32(245, 250, 255, 255) : IM_COL32(190, 200, 218, 230);
        drawCollapseToSideIcon(ImGui::GetWindowDrawList(), a, b, iconCol, side);

        HelpUi::itemTip("Collapse to Side", "Hide the panel into a tab on the edge bar. The same on a double-click on the tab.", { Action::PanelToggleDock });
        if (clicked) {
            pendingCollapseRequest[SideTabManager::indexOf(id)] = true;
        }
    } else if (canMinimize) {
        // панель над / під картою: кнопка згортання до заголовка
        const float btnW = 22.0f;
        const float btnH = 20.0f;
        const float rightX = ImGui::GetWindowContentRegionMax().x - btnW;
        if (rightX > ImGui::GetCursorPosX() + 6.0f) {
            ImGui::SameLine(rightX);
        } else {
            ImGui::SameLine();
        }

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.21f, 0.85f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.30f, 0.38f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.24f, 0.32f, 1.0f));
        char btnId[64];
        std::snprintf(btnId, sizeof(btnId), "##MinimizeRowBtn_%s_%s", desc.modeJsonKey, desc.panelJsonKey);
        const bool clicked = ImGui::Button(btnId, ImVec2(btnW, btnH));
        ImGui::PopStyleColor(3);

        const ImVec2 a = ImGui::GetItemRectMin();
        const ImVec2 b = ImGui::GetItemRectMax();
        const ImU32 iconCol = ImGui::IsItemHovered() ? IM_COL32(245, 250, 255, 255) : IM_COL32(190, 200, 218, 230);
        ImGui::GetWindowDrawList()->AddLine(ImVec2(a.x + 6.0f, b.y - 6.0f), ImVec2(b.x - 6.0f, b.y - 6.0f), iconCol, 2.0f);

        HelpUi::itemTip("Minimize to Header", "Shrink the panel row to its tab strip. The same on a double-click on the tab.", { Action::PanelToggleDock });
        if (clicked) {
            pendingRowToggle[SideTabManager::indexOf(id)] = true;
        }
    }
    ImGui::Separator();
}

// вкладки згорнутих панелей у поточному вікні ImGui, згори вниз від startY
// повертає y під останньою вкладкою
float GuiManager::renderEdgeBarTabs(AppState mode, PanelEdgeSide barSide, float tabX, float tabW, float startY,
                                    SessionContext& session) {
    const bool onRight = (barSide == PanelEdgeSide::Right);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImU32 lineCol = ImGui::GetColorU32(ImGuiCol_Border);
    const float tabPad = 12.0f;
    float cursorY = startY;

    for (const auto& desc : COLLAPSIBLE_PANELS) {
        if (desc.mode != mode || !session.sideTabs.isCollapsedOrFlyout(desc.id)) continue;
        if (session.sideTabs.entry(desc.id).side != barSide) continue;

        const bool isFlyoutOpen = session.sideTabs.isFlyout(desc.id);
        const std::string label = formatSideTabLabel(desc.id, session);
        const ImVec2 textSz = ImGui::CalcTextSize(label.c_str());
        const float tabH = std::ceil(textSz.x + tabPad * 2.0f);

        ImGui::SetCursorPos(ImVec2(tabX, cursorY));
        char btnId[64];
        std::snprintf(btnId, sizeof(btnId), "##EdgeTab_%s_%s", desc.modeJsonKey, desc.panelJsonKey);
        const bool clicked = ImGui::InvisibleButton(btnId, ImVec2(tabW, tabH));
        const bool hovered = ImGui::IsItemHovered();
        const ImVec2 rMin = ImGui::GetItemRectMin();
        const ImVec2 rMax = ImGui::GetItemRectMax();

        ImU32 textCol = IM_COL32(190, 198, 212, 235);
        if (isFlyoutOpen) {
            dl->AddRectFilled(rMin, rMax, hovered ? IM_COL32(52, 108, 168, 245) : IM_COL32(42, 92, 146, 240));
            if (onRight) {
                dl->AddRectFilled(ImVec2(rMax.x - 2.0f, rMin.y), rMax, IM_COL32(128, 205, 255, 255));
            } else {
                dl->AddRectFilled(rMin, ImVec2(rMin.x + 2.0f, rMax.y), IM_COL32(128, 205, 255, 255));
            }
            textCol = IM_COL32(245, 250, 255, 255);
        } else if (hovered) {
            dl->AddRectFilled(rMin, rMax, IM_COL32(54, 60, 74, 240));
            textCol = IM_COL32(236, 242, 252, 255);
        }

        const ImVec2 tabCenter((rMin.x + rMax.x) * 0.5f, (rMin.y + rMax.y) * 0.5f);
        // в обох смугах текст іде знизу вгору
        addTextRotated90(dl, tabCenter, textCol, label.c_str(), false);

        dl->AddLine(ImVec2(rMin.x, rMax.y + 0.5f), ImVec2(rMax.x, rMax.y + 0.5f), lineCol, 1.0f);

        HelpUi::delayedTooltip(ImGui::GetID(desc.displayTitle), hovered,
                               HelpUi::actionHelp(desc.displayTitle, isFlyoutOpen ? "Click to hide the panel." : "Click to slide the panel out over the map.",
                                                  { Action::PanelToggleDock, Action::FlyoutClose }));
        // подвійний клік по вкладці = Dock back. Перший клік встигає відкрити flyout,
        // другий повертає панель у розкладку
        const size_t tabIdx = SideTabManager::indexOf(desc.id);
        if (hovered && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            pendingRestoreRequest[tabIdx] = true;
        } else if (clicked && !pendingRestoreRequest[tabIdx]) {
            session.sideTabs.toggleFlyout(desc.id);
        }

        cursorY += tabH + 1.0f;
    }
    return cursorY;
}

// крайова смуга зі згорнутими панелями: 26 px, висота = висота області стиковки
void GuiManager::renderEdgeBar(AppState mode, const Rect2D& barRect, PanelEdgeSide barSide, SessionContext& session) {
    if (barRect.w <= 1.0f || barRect.h <= 1.0f) return;
    const bool onRight = (barSide == PanelEdgeSide::Right);

    ImGui::SetNextWindowPos(ImVec2(barRect.x, barRect.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(barRect.w, barRect.h), ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f); // межу малюємо самі: одна лінія з боку панелей
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0.0f, 0.0f));
    // ImGui не робить вікно вужчим за WindowMinSize (32 px), а смуга 26 px:
    // без цього фон вікна на 6 px заходить на область стиковки
    ImGui::PushStyleVar(ImGuiStyleVar_WindowMinSize, ImVec2(1.0f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.095f, 0.098f, 0.110f, 0.98f)); // фон плеєра

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;

    if (ImGui::Begin(onRight ? "##SimRightEdgeBar" : "##SimLeftEdgeBar", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();
        const ImU32 lineCol = ImGui::GetColorU32(ImGuiCol_Border);
        const float tabW = barRect.w - 1.0f;           // 1 px з боку панелей: межа з областю стиковки
        const float tabX = onRight ? 1.0f : 0.0f;
        renderEdgeBarTabs(mode, barSide, tabX, tabW, 0.0f, session);

        const float borderX = onRight ? (barRect.x + 0.5f) : (barRect.x + barRect.w - 0.5f);
        dl->AddLine(ImVec2(borderX, barRect.y), ImVec2(borderX, barRect.y + barRect.h), lineCol, 1.0f);
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(5);
}

void GuiManager::renderFlyoutOverlay(AppState mode, const WorkspaceEdgeLayout& wsLayout, bool anyPopupOpenBefore,
                                     Scene* scene, MapEditor* editor, FixedStepper& stepper,
                                     const Camera2D& camera, SessionContext& session) {
    const int activeIdx = session.sideTabs.activeFlyoutIndex(mode);
    if (activeIdx < 0) {
        activeResizingFlyoutIdx = -1;
        return;
    }

    const CollapsiblePanelId panelId = static_cast<CollapsiblePanelId>(activeIdx);
    const CollapsiblePanelDescriptor& desc = SideTabManager::descriptor(panelId);
    const PanelEdgeSide side = session.sideTabs.entry(panelId).side;
    const bool onRight = (side == PanelEdgeSide::Right);
    const bool isLogPanel = (panelId == CollapsiblePanelId::SimLog || panelId == CollapsiblePanelId::EditorLog);
    bool& focusLogFlag = (mode == AppState::Editor) ? focusEditorLogNextFrame : focusSimLogNextFrame;

    // flyout притиснутий до своєї смуги на всю висоту області стиковки
    // вільний край (за який тягнуть): правий у лівого flyout, лівий у правого
    Rect2D dockRect = wsLayout.dockHostRect;
    dockRect.h = std::max(80.0f, dockRect.h);
    auto currentFlyoutRect = [&]() {
        const float w = SideTabManager::clampFlyoutWidth(session.sideTabs.entry(panelId).comfortableSize, dockRect.w);
        return SideTabManager::flyoutRect(side, w, dockRect);
    };
    Rect2D fr = currentFlyoutRect();
    auto freeEdgeX = [&]() { return onRight ? fr.x : (fr.x + fr.w); };

    // зона захоплення вільного краю, трохи виступає назовні
    const ImVec2 mp = ImGui::GetMousePos();
    const bool anyPopupEarly = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    const bool hoveringFreeEdgeOuter = !anyPopupOpenBefore && !anyPopupEarly &&
        (mp.x >= freeEdgeX() - 5.0f && mp.x <= freeEdgeX() + 5.0f && mp.y >= fr.y && mp.y <= fr.y + fr.h);

    if (activeResizingFlyoutIdx != activeIdx && hoveringFreeEdgeOuter && ImGui::GetActiveID() == 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
            activeResizingFlyoutIdx = activeIdx;
        }
    }

    if (activeResizingFlyoutIdx == activeIdx) {
        if (ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
            ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            ImGui::GetIO().WantCaptureMouse = true;
            session.sideTabs.resizeFlyout(panelId, SideTabManager::flyoutWidthFromMouse(side, mp.x, dockRect), dockRect.w);
            fr = currentFlyoutRect();
        } else {
            activeResizingFlyoutIdx = -1;
            saveSessionSettings(scene, editor, camera, session);
        }
    }

    ImGui::SetNextWindowPos(ImVec2(fr.x, fr.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(fr.w, fr.h), ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 8.0f));
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.105f, 0.110f, 0.125f, 0.97f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.38f, 0.58f, 0.82f, 0.85f));

    ImGuiWindowFlags flyoutFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoDocking |
                                   ImGuiWindowFlags_NoSavedSettings;

    char winName[64];
    std::snprintf(winName, sizeof(winName), "##FlyoutOverlay_%s_%s", desc.modeJsonKey, desc.panelJsonKey);

    bool dockBackRequested = false;
    bool innerGripHovered = false;
    bool innerGripHeld = false;

    if (ImGui::Begin(winName, nullptr, flyoutFlags)) {
        // внутрішня смуга захоплення вільного краю (тримає ActiveId під час ресайзу)
        {
            ImGuiWindow* flyWin = ImGui::GetCurrentWindow();
            const ImGuiID gripId = flyWin->GetID("##FlyoutFreeEdgeGrip");
            const ImRect innerGrip = onRight
                ? ImRect(fr.x, fr.y, fr.x + 5.0f, fr.y + fr.h)
                : ImRect(fr.x + fr.w - 5.0f, fr.y, fr.x + fr.w, fr.y + fr.h);
            ImGui::KeepAliveID(gripId);
            ImGui::PushClipRect(innerGrip.Min, innerGrip.Max, false);
            ImGui::ButtonBehavior(innerGrip, gripId, &innerGripHovered, &innerGripHeld, ImGuiButtonFlags_FlattenChildren);
            ImGui::PopClipRect();

            if (innerGripHovered || innerGripHeld) {
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeEW);
            }
            if (innerGripHeld && activeResizingFlyoutIdx != activeIdx) {
                activeResizingFlyoutIdx = activeIdx;
            }
        }

        // заголовок flyout: назва панелі і тільки шпилька Dock back
        const std::string headerTitle = isLogPanel
            ? formatSideTabLabel(panelId, session)
            : std::string(desc.displayTitle);

        const float headerTopY = ImGui::GetWindowPos().y;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(UiTheme::ColorAccent, "%s", headerTitle.c_str());

        const float btnW = 24.0f;
        const float btnH = 22.0f;
        const float rightStart = ImGui::GetWindowContentRegionMax().x - btnW - (onRight ? 0.0f : 4.0f);

        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.24f, 0.34f, 0.95f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.42f, 0.62f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.34f, 0.52f, 1.0f));

        const bool sectionButtonsHovered = renderHeaderSectionButtons(panelId, rightStart - 3.0f, btnW, btnH);

        if (rightStart > ImGui::GetCursorPosX() + 8.0f) {
            ImGui::SameLine(rightStart);
        } else {
            ImGui::SameLine();
        }
        dockBackRequested = ImGui::Button("##FlyoutPinBtn", ImVec2(btnW, btnH));
        ImGui::PopStyleColor(3);
        const bool pinHovered = ImGui::IsItemHovered();
        drawPinIcon(ImGui::GetWindowDrawList(), ImGui::GetItemRectMin(), ImGui::GetItemRectMax(),
                    pinHovered ? IM_COL32(255, 255, 255, 255) : IM_COL32(205, 224, 248, 245));
        HelpUi::itemTip("Dock Back", "Put the panel back into its place. The same on a double-click on the header.", { Action::PanelToggleDock });

        ImGui::Separator();

        // подвійний клік по заголовку (крім шпильки та краю ресайзу) = Dock back
        const float headerBottomY = ImGui::GetCursorScreenPos().y;
        const bool mouseInHeader = (mp.x >= fr.x && mp.x <= fr.x + fr.w && mp.y >= headerTopY && mp.y < headerBottomY);
        if (mouseInHeader && !pinHovered && !sectionButtonsHovered && !innerGripHovered && !innerGripHeld &&
            ImGui::IsWindowHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
            dockBackRequested = true;
        }

        // з боку вільного краю лишаємо 4 px під зону захоплення
        ImGui::BeginChild("##FlyoutScrollContent", ImVec2(onRight ? 0.0f : -4.0f, 0.0f), false);
        const bool scrollLogTop = isLogPanel && focusLogFlag;
        renderPanelBodyById(panelId, scrollLogTop, scene, editor, stepper, camera, session);
        if (isLogPanel) {
            focusLogFlag = false;
        }
        ImGui::EndChild();
    }
    ImGui::End();

    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);

    if (hoveringFreeEdgeOuter || innerGripHovered || innerGripHeld || activeResizingFlyoutIdx == activeIdx) {
        ImDrawList* fg = ImGui::GetForegroundDrawList();
        const ImU32 edgeCol = (innerGripHeld || activeResizingFlyoutIdx == activeIdx)
            ? IM_COL32(120, 200, 255, 255)
            : IM_COL32(105, 175, 240, 210);
        const float lineX = onRight ? (fr.x + 0.5f) : (fr.x + fr.w - 0.5f);
        fg->AddLine(ImVec2(lineX, fr.y), ImVec2(lineX, fr.y + fr.h), edgeCol, 2.0f);
    }

    if (dockBackRequested) {
        activeResizingFlyoutIdx = -1;
        pendingRestoreRequest[static_cast<size_t>(activeIdx)] = true;
        return;
    }

    // ховаємо flyout по Esc або кліку поза ним (якщо немає popup і не тягнуть край)
    const bool anyPopupNow = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    if (!anyPopupOpenBefore && !anyPopupNow && activeResizingFlyoutIdx < 0 && !innerGripHeld) {
        if (!ImGui::GetIO().WantTextInput && ActionInput::uiPressed(Action::FlyoutClose)) {
            session.sideTabs.closeFlyout(mode);
            return;
        }

        const bool anyMouseClicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) ||
                                     ImGui::IsMouseClicked(ImGuiMouseButton_Right) ||
                                     ImGui::IsMouseClicked(ImGuiMouseButton_Middle);
        if (anyMouseClicked) {
            auto inside = [&](const Rect2D& r, float margin) {
                return r.w > 0.0f && mp.x >= r.x - margin && mp.x <= r.x + r.w + margin &&
                       mp.y >= r.y - margin && mp.y <= r.y + r.h + margin;
            };
            // клік по самому flyout або по крайовій смузі (там свої вкладки) його не ховає
            if (!inside(fr, 5.0f) && !inside(wsLayout.leftBarRect, 0.0f) && !inside(wsLayout.rightBarRect, 0.0f)) {
                session.sideTabs.closeFlyout(mode);
            }
        }
    }
}
