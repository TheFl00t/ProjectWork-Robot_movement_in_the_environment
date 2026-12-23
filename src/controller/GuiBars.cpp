// Смуги GuiManager: вкладки режимів, інструменти редактора, плеєр, рядок стану
#include "GuiManager.h"
#include "GuiManagerInternal.h"

using namespace GuiInternal;

void GuiManager::renderStatusBar(Scene* scene, const FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState currentState, float screenW, float screenH) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, screenH - STATUS_BAR_HEIGHT), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(screenW, STATUS_BAR_HEIGHT), ImGuiCond_Always);

    // Текст по центру смуги по висоті
    const float statusPadY = std::floor((STATUS_BAR_HEIGHT - ImGui::GetTextLineHeight()) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(8.0f, statusPadY));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.08f, 0.08f, 0.09f, 0.96f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;

    if (ImGui::Begin("##StatusBar", NULL, flags)) {
        StatusBarInput sbIn;
        sbIn.mode = currentState;
        sbIn.showUi = showUi;
        sbIn.paused = stepper.paused;
        sbIn.simTime = stepper.simTime;
        sbIn.timeScale = stepper.timeScale;
        sbIn.speedCapped = stepper.speedCapped;
        sbIn.effectiveTimeScale = stepper.effectiveTimeScale;
        sbIn.autonomousMode = (scene != nullptr && scene->autonomousMode);
        if (scene) {
            sbIn.taskKind = taskKindOf(scene->taskStatus);
            sbIn.activeWaypointIndex = scene->activeWaypointNumber();
            if (const Robot* r = scene->getRobot()) {
                sbIn.manualMoving = isRobotMoving(*r);
            }
        }
        // Що під курсором і що зараз можна - для підказок клавіш
        sbIn.editorTool = lastEditorToolKey / 10;
        sbIn.replay = replay.active;
        sbIn.movePick = movePick.active;
        sbIn.pieTitle = pieTitle();
        sbIn.keyHints = session.keyHints;
        {
            const ImGuiIO& io = ImGui::GetIO();
            if (io.KeyCtrl) sbIn.heldMods |= ModCtrl;
            if (io.KeyShift) sbIn.heldMods |= ModShift;
            if (io.KeyAlt) sbIn.heldMods |= ModAlt;
        }
        if (scene) {
            sbIn.hasTarget = scene->targetPoint && scene->targetPoint->active;
            sbIn.singleTargetMode = !scene->routeMode && !scene->mission.empty();
            sbIn.pointSelected = scene->mission.validIndex(scene->mission.selectedIndex);
            sbIn.editorHasSelection = statusEditorHasSelection;
            sbIn.editorCanUndo = statusEditorCanUndo;
            sbIn.editorCanRedo = statusEditorCanRedo;
        }
        if (currentState == AppState::Editor && ImGui::GetFrameCount() - objectListHoverFrame <= 1) {
            sbIn.hover = StatusHover::ObjectList;
        }
        if (currentState == AppState::Simulation && scene) {
            const int frame = ImGui::GetFrameCount();
            if (frame - hudHoverFrame <= 1) {
                sbIn.hover = StatusHover::Hud;
            } else if (frame - waypointListHoverFrame <= 1) {
                sbIn.hover = StatusHover::WaypointList;
            } else if (timeScaleFieldHovered) {
                sbIn.hover = StatusHover::TimeScale;
            } else if (telemetryPlotHovered()) {
                sbIn.hover = StatusHover::TelemetryPlot;
            } else if (!ImGui::GetIO().WantCaptureMouse && scene->showWaypoints && !scene->mission.empty()) {
                const ImVec2 mouse = ImGui::GetMousePos();
                const glm::vec2 world = camera.screenToWorld(glm::vec2(mouse.x, mouse.y));
                const int hit = scene->mission.hitTest(world);
                if (hit >= 0) {
                    sbIn.hover = StatusHover::Waypoint;
                    sbIn.hoverWaypointNumber = hit + 1;
                }
            }
        }
        timeScaleFieldHovered = false; // плеєр виставить знову, якщо курсор над полем
        const StatusBarSegments seg = buildStatusBarSegments(sbIn);
        {
            // Для палітри команд: те саме, але без курсора над чимось і без модифікаторів
            StatusBarInput neutral = sbIn;
            neutral.hover = StatusHover::Map;
            neutral.pieTitle.clear();
            neutral.heldMods = ModNone;
            neutral.keyHints = KeyHintMode::All;
            paletteContext = statusBarHintContext(neutral);
        }

        // 1. Ім'я карти (+ * якщо є незбережені зміни)
        std::string mapShort = displayFileName(session.currentMapPath);
        ImGui::TextUnformatted(mapShort.c_str());
        HelpUi::itemTip("Map File", (session.currentMapPath + (session.mapDirty ? " (unsaved changes)" : "")).c_str());
        if (session.mapDirty) {
            ImGui::SameLine(0.0f, 3.0f);
            ImGui::TextColored(UiTheme::ColorImportant, "*");
        }

        ImGui::SameLine(0.0f, 8.0f);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0.0f, 8.0f);

        // Резервуємо місце справа: координати, масштаб, повідомлення
        const float tabHintTextW = seg.trailingHint.empty() ? 0.0f : (ImGui::CalcTextSize(seg.trailingHint.c_str()).x + 10.0f);
        const float tabHintBlockW = seg.trailingHint.empty() ? 0.0f : (tabHintTextW + 18.0f);
        const float rightBlockTarget = seg.trailingHint.empty() ? 470.0f : (450.0f + tabHintBlockW);
        const float rightBlockWidth = std::min(rightBlockTarget, screenW * (seg.trailingHint.empty() ? 0.48f : 0.54f));
        const float rightStartX = std::max(ImGui::GetCursorPosX() + 20.0f, screenW - rightBlockWidth);
        const float midAvail = rightStartX - ImGui::GetCursorPosX() - 10.0f;

        if (seg.useCompactPlayerSummary) {
            // UI сховано: коротка зведена інформація з плеєра
            if (midAvail > 40.0f) {
                ImVec2 clipMin = ImGui::GetCursorScreenPos();
                ImVec2 clipMax(clipMin.x + midAvail, clipMin.y + STATUS_BAR_HEIGHT);
                ImGui::PushClipRect(clipMin, clipMax, true);

                // Іконка play / pause векторно (у шрифті ImGui таких символів немає)
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const float iconH = ImGui::GetTextLineHeight();
                const float iconW = 11.0f;
                ImVec2 iconPos = ImGui::GetCursorScreenPos();
                ImVec2 ic(iconPos.x + iconW * 0.5f, iconPos.y + iconH * 0.5f);
                if (seg.isPaused) {
                    ImU32 pCol = IM_COL32(255, 224, 110, 255);
                    dl->AddRectFilled(ImVec2(ic.x - 3.6f, ic.y - 4.4f), ImVec2(ic.x - 1.0f, ic.y + 4.4f), pCol, 0.5f);
                    dl->AddRectFilled(ImVec2(ic.x + 1.0f, ic.y - 4.4f), ImVec2(ic.x + 3.6f, ic.y + 4.4f), pCol, 0.5f);
                } else {
                    ImU32 rCol = IM_COL32(115, 220, 145, 255);
                    dl->AddTriangleFilled(
                        ImVec2(ic.x - 3.2f, ic.y - 4.6f),
                        ImVec2(ic.x - 3.2f, ic.y + 4.6f),
                        ImVec2(ic.x + 4.2f, ic.y),
                        rCol);
                }
                ImGui::Dummy(ImVec2(iconW, iconH));
                ImGui::SameLine(0.0f, 5.0f);

                ImGui::TextColored(seg.isPaused ? UiTheme::ColorImportant : ImVec4(0.92f, 0.94f, 0.98f, 1.0f),
                                   "%s", seg.clockText.c_str());

                if (!seg.timeScaleText.empty()) {
                    ImGui::SameLine(0.0f, 7.0f);
                    ImGui::TextColored(UiTheme::ColorAccent, "%s", seg.timeScaleText.c_str());
                }
                if (!seg.realScaleText.empty()) {
                    ImGui::SameLine(0.0f, 5.0f);
                    ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.16f, 1.0f), "%s", seg.realScaleText.c_str());
                }

                ImGui::SameLine(0.0f, 8.0f);
                ImGui::TextDisabled("|");
                ImGui::SameLine(0.0f, 8.0f);

                ImVec4 ctrlCol = UiTheme::ColorLight;
                if (!sbIn.autonomousMode) {
                    ctrlCol = sbIn.manualMoving ? UiTheme::ColorAccent : UiTheme::ColorLight;
                } else {
                    switch (sbIn.taskKind) {
                        case StatusTaskKind::Driving: ctrlCol = UiTheme::ColorCorrect; break;
                        case StatusTaskKind::Arrived: ctrlCol = ImVec4(0.45f, 0.92f, 0.85f, 1.0f); break;
                        case StatusTaskKind::Blocked: ctrlCol = UiTheme::ColorCritical; break;
                        case StatusTaskKind::Waiting: ctrlCol = UiTheme::ColorImportant; break;
                        case StatusTaskKind::Idle:
                        default:                      ctrlCol = UiTheme::ColorLight; break;
                    }
                }
                ImGui::TextColored(ctrlCol, "%s", seg.controlTaskText.c_str());

                ImGui::PopClipRect();
            }
        } else {
            // Звичайний режим: стан + підказки миші/клавіш
            if (currentState == AppState::Editor) {
                ImGui::TextColored(UiTheme::ColorLight, "Paused");
            } else if (stepper.paused) {
                ImGui::TextColored(UiTheme::ColorImportant, "Paused");
            } else if (scene && scene->autonomousMode && scene->targetPoint->active && scene->targetPoint->isMovingTo) {
                ImGui::TextColored(UiTheme::ColorCorrect, "Autopilot");
            } else {
                ImGui::TextColored(UiTheme::ColorAccent, "Running");
            }

            ImGui::SameLine(0.0f, 8.0f);
            ImGui::TextDisabled("|");
            ImGui::SameLine(0.0f, 8.0f);

            const float hintsAvail = rightStartX - ImGui::GetCursorPosX() - 10.0f;
            if (hintsAvail > 60.0f) {
                ImVec2 clipMin = ImGui::GetCursorScreenPos();
                ImVec2 clipMax(clipMin.x + hintsAvail, clipMin.y + STATUS_BAR_HEIGHT);
                clipMin.y -= 6.0f; // рамки клавіш виступають над рядком тексту
                ImGui::PushClipRect(clipMin, clipMax, true);
                const int shownHints = HelpUi::hintLine(seg.hints, hintsAvail);
                ImGui::PopClipRect();
                // Не все влізло в рядок: наведення показує всі дії таблицею
                if (shownHints < static_cast<int>(seg.allHints.hints.size()) &&
                    ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(clipMin, clipMax)) {
                    HelpText all;
                    all.title = seg.allHints.title.empty() ? "Mouse and keys here" : seg.allHints.title;
                    all.keys = HelpUi::hintRows(seg.allHints);
                    HelpUi::tooltip(all);
                }
            }
        }

        // Права частина статус-бару
        ImGui::SameLine(rightStartX);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0.0f, 8.0f);

        // 5. Світові координати курсора
        // (курсор поза вікном - позиція недійсна, показуємо риски)
        ImVec2 mouseScreen = ImGui::GetMousePos();
        const bool cursorKnown = ImGui::IsMousePosValid(&mouseScreen);
        const glm::vec2 mouseWorld = cursorKnown ? camera.screenToWorld(glm::vec2(mouseScreen.x, mouseScreen.y)) : glm::vec2(0.0f);
        const std::string coordsText = cursorCoordsText(cursorKnown, mouseWorld.x, mouseWorld.y);
        if (cursorKnown) ImGui::TextUnformatted(coordsText.c_str());
        else ImGui::TextDisabled("%s", coordsText.c_str());

        ImGui::SameLine(0.0f, 8.0f);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0.0f, 6.0f);

        // 6. Масштаб % (клік -> Fit Arena)
        char zoomLabel[32];
        std::snprintf(zoomLabel, sizeof(zoomLabel), "%d%%##ZoomFitBtn", static_cast<int>(std::round(camera.zoom * 100.0f)));
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.16f, 0.20f, 1.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 1.0f));
        if (ImGui::SmallButton(zoomLabel)) {
            if (scene && scene->getEnvironmentPointer()) {
                const Environment* env = scene->getEnvironmentPointer();
                camera.fit(Rect2D{ env->entityPos.x, env->entityPos.y, env->width, env->height }, 36.0f);
                camera.followRobot = false;
                session.statusLog.info("Camera fit to arena");
            }
        }
        ImGui::PopStyleVar();
        ImGui::PopStyleColor();
        HelpUi::itemTip(nullptr, nullptr, { Action::CameraFit });

        ImGui::SameLine(0.0f, 6.0f);
        ImGui::TextDisabled("|");
        ImGui::SameLine(0.0f, 6.0f);

        // 7. Останнє повідомлення (згасає за ~4 с, клік показує / ховає Log)
        float bannerAlpha = 0.0f;
        const LogEntry* active = session.statusLog.activeBanner(4.2, &bannerAlpha);
        const float msgRightLimit = screenW - 8.0f - tabHintBlockW;
        const float msgAvail = std::max(36.0f, msgRightLimit - ImGui::GetCursorPosX());

        ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(0.22f, 0.22f, 0.28f, 0.8f));
        if (active) {
            std::string bannerText = std::string(levelPrefix(active->level)) + " " + active->message;
            ImGui::PushStyleColor(ImGuiCol_Text, levelColor(active->level, bannerAlpha));
            if (ImGui::Selectable((bannerText + "##StatusMsgActive").c_str(), false, 0, ImVec2(msgAvail, 0.0f))) {
                toggleLogFromStatusBar(currentState, session);
            }
            ImGui::PopStyleColor();
        } else {
            char idleBuf[64];
            std::snprintf(idleBuf, sizeof(idleBuf), "Log (%zu)##StatusMsgIdle", session.statusLog.entries().size());
            ImGui::PushStyleColor(ImGuiCol_Text, UiTheme::ColorLight);
            if (ImGui::Selectable(idleBuf, false, 0, ImVec2(msgAvail, 0.0f))) {
                toggleLogFromStatusBar(currentState, session);
            }
            ImGui::PopStyleColor();
        }
        ImGui::PopStyleColor();

        {
            std::string lastTip = "Click to open the Log.";
            if (!session.statusLog.entries().empty()) {
                const auto& last = session.statusLog.entries().back();
                lastTip = "[" + last.timeText + "] " + last.message + "\nClick to open the Log.";
            }
            HelpUi::itemTip("Last Message", lastTip.c_str());
        }

        // 8. UI сховано: в кінці підказка, як його повернути
        if (!seg.trailingHint.empty()) {
            const float tabStartX = std::max(ImGui::GetCursorPosX() + 4.0f, screenW - tabHintBlockW - 6.0f);
            ImGui::SameLine(tabStartX);
            ImGui::TextDisabled("|");
            ImGui::SameLine(0.0f, 6.0f);

            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.16f, 0.21f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.26f, 0.34f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_Text, UiTheme::ColorAccent);
            ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(5.0f, 1.0f));
            if (ImGui::SmallButton((seg.trailingHint + "##StatusShowUiBtn").c_str())) {
                showUi = true;
            }
            ImGui::PopStyleVar();
            ImGui::PopStyleColor(3);
            HelpUi::itemTip("Show Interface", "Show the panels and bars again.", { Action::ToggleInterface });
        }
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void GuiManager::openAndFocusLog(AppState currentState, SessionContext& session) {
    showUi = true;
    if (currentState == AppState::Simulation) {
        if (session.sideTabs.isCollapsed(CollapsiblePanelId::SimLog)) {
            // Log у бічній вкладці -> виїжджає поверх карти
            session.sideTabs.openFlyout(CollapsiblePanelId::SimLog);
        } else if (session.sideTabs.isDocked(CollapsiblePanelId::SimLog)) {
            // Звичайна панель -> відкрити й сфокусувати
            session.sideTabs.entry(CollapsiblePanelId::SimLog).open = true;
            pendingFocusPanel[SideTabManager::indexOf(CollapsiblePanelId::SimLog)] = true;
            // Якщо згорнутий до заголовка -> повернути висоту
            pendingRowRestore[SideTabManager::indexOf(CollapsiblePanelId::SimLog)] = true;
        }
        focusSimLogNextFrame = true;
    } else {
        if (session.sideTabs.isCollapsed(CollapsiblePanelId::EditorLog)) {
            session.sideTabs.openFlyout(CollapsiblePanelId::EditorLog);
        } else if (session.sideTabs.isDocked(CollapsiblePanelId::EditorLog)) {
            session.sideTabs.entry(CollapsiblePanelId::EditorLog).open = true;
            pendingFocusPanel[SideTabManager::indexOf(CollapsiblePanelId::EditorLog)] = true;
            pendingRowRestore[SideTabManager::indexOf(CollapsiblePanelId::EditorLog)] = true;
        }
        focusEditorLogNextFrame = true;
    }
}

// Перемикач Log зі статус-бару: видимий ховаємо, інакше показуємо
void GuiManager::toggleLogFromStatusBar(AppState currentState, SessionContext& session) {
    const CollapsiblePanelId id = (currentState == AppState::Simulation) ? CollapsiblePanelId::SimLog : CollapsiblePanelId::EditorLog;
    const size_t idx = SideTabManager::indexOf(id);
    const PanelPlace place = showUi ? panelPlace(id, session) : PanelPlace::Unknown;
    switch (place) {
        case PanelPlace::Flyout:
            session.sideTabs.toggleFlyout(id);
            break;
        case PanelPlace::Floating:
            togglePanelShown(id, session);
            break;
        case PanelPlace::RowDocked:
            pendingRowToggle[idx] = true;
            break;
        case PanelPlace::SideDocked:
            pendingCollapseRequest[idx] = true;
            break;
        default:
            openAndFocusLog(currentState, session);
            break;
    }
}

void GuiManager::renderModeTabsBar(Scene* scene, FixedStepper& stepper, SessionContext& session, AppState& currentState, float menuBarHeight, float screenW) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, menuBarHeight), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(screenW, MODE_BAR_HEIGHT), ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(10.0f, 5.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.082f, 0.082f, 0.092f, 0.98f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;

    if (ImGui::Begin("##ModeTabsBar", nullptr, flags)) {
        bool externalSwitch = (currentState != lastModeTabState);
        ImGuiTabItemFlags simFlags = (externalSwitch && currentState == AppState::Simulation) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        ImGuiTabItemFlags editFlags = (externalSwitch && currentState == AppState::Editor) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        ImGuiTabItemFlags expFlags = (externalSwitch && currentState == AppState::Experiments) ? ImGuiTabItemFlags_SetSelected : ImGuiTabItemFlags_None;
        // Під час запуску експерименту режим не перемикається
        ImGui::BeginDisabled(experimentsPage.running());

        ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f, 4.0f));
        if (ImGui::BeginTabBar("##AppModeTabs", ImGuiTabBarFlags_None)) {
            if (ImGui::BeginTabItem("SIMULATION###TabModeSimulation", nullptr, simFlags)) {
                if (!externalSwitch && currentState != AppState::Simulation) {
                    ModeSwitch::switchMode(currentState, AppState::Simulation, scene, stepper, session.statusLog);
                }
                ImGui::EndTabItem();
            }
            HelpUi::itemTip("Simulation", "Drive the robot: manual control or autopilot.", { Action::ModePie });

            ImGui::BeginDisabled(replay.active); // під час Replay редактор недоступний
            const bool editorTabOpen = ImGui::BeginTabItem("MAP EDITOR###TabModeMapEditor", nullptr, editFlags);
            ImGui::EndDisabled();
            if (editorTabOpen) {
                if (!externalSwitch && currentState != AppState::Editor) {
                    ModeSwitch::switchMode(currentState, AppState::Editor, scene, stepper, session.statusLog);
                }
                ImGui::EndTabItem();
            }
            HelpUi::itemTip("Map Editor", "Edit the arena, the obstacles, the spawn point and the route.", { Action::ModePie });

            const std::string expTabLabel = std::string("EXPERIMENTS") + (experimentsPage.dirty() ? " *" : "") + "###TabModeExperiments";
            if (ImGui::BeginTabItem(expTabLabel.c_str(), nullptr, expFlags)) {
                if (!externalSwitch && currentState != AppState::Experiments) {
                    ModeSwitch::switchMode(currentState, AppState::Experiments, scene, stepper, session.statusLog);
                }
                ImGui::EndTabItem();
            }
            HelpUi::itemTip("Experiments", "Series of runs with swept parameters.", { Action::ModePie });

            ImGui::EndTabBar();
        }
        ImGui::PopStyleVar();
        ImGui::EndDisabled();
        lastModeTabState = currentState;
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

void GuiManager::renderEditorToolStrip(Scene* scene, MapEditor* editor, SessionContext& session, const Rect2D& stripRect, float& flashTimer, Entity*& flashTarget) {
    if (!scene || !editor || stripRect.w <= 1.0f || stripRect.h <= 1.0f) return;

    ImGui::SetNextWindowPos(ImVec2(stripRect.x, stripRect.y), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(stripRect.w, stripRect.h), ImGuiCond_Always);

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6.0f, 8.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.095f, 0.095f, 0.105f, 0.96f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;

    if (ImGui::Begin("##EditorToolStrip", nullptr, flags)) {
        const float btnSize = 32.0f;
        auto drawToolBtn = [&](const char* id, bool active, const HelpText& tooltip, auto drawIconFn) -> bool {
            if (active) {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.48f, 0.34f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.22f, 0.56f, 0.40f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.16f, 0.42f, 0.30f, 1.0f));
            } else {
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.15f, 0.15f, 0.17f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.25f, 0.29f, 1.0f));
                ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.20f, 0.24f, 1.0f));
            }

            bool clicked = ImGui::Button(id, ImVec2(btnSize, btnSize));
            ImVec2 rMin = ImGui::GetItemRectMin();
            ImVec2 rMax = ImGui::GetItemRectMax();
            ImDrawList* dl = ImGui::GetWindowDrawList();
            ImU32 iconCol = active ? IM_COL32(240, 255, 245, 255) : IM_COL32(205, 210, 220, 240);
            drawIconFn(dl, rMin, rMax, iconCol);

            ImGui::PopStyleColor(3);
            HelpUi::delayedTooltip(ImGui::GetItemID(), ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled), tooltip);
            ImGui::Spacing();
            return clicked;
        };

        // 1. Select / Move
        if (drawToolBtn("##ToolSelect", editor->currentTool == EditorTool::Select,
                        HelpUi::actionHelp("Select", "Select and move objects.",
                                            { Action::ToolSelect, Action::EditorPick, Action::EditorMove, Action::EditorDragCopy }),
                        [](ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
                            dl->AddRect(ImVec2(a.x + 7, a.y + 7), ImVec2(b.x - 7, b.y - 7), col, 0.0f, 0, 1.5f);
                            dl->AddRectFilled(ImVec2(b.x - 10, b.y - 10), ImVec2(b.x - 5, b.y - 5), col);
                        })) {
            editor->currentTool = EditorTool::Select;
        }

        // 2. Add Rectangle
        bool isRectTool = (editor->currentTool == EditorTool::Create && editor->spawnObjectType == 1);
        if (drawToolBtn("##ToolRect", isRectTool,
                        HelpUi::actionHelp("Rectangle Obstacle", "Click on the map to place a rectangle.",
                                            { Action::ToolRectangle, Action::EditorPlaceObject }),
                        [](ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
                            dl->AddRectFilled(ImVec2(a.x + 6, a.y + 9), ImVec2(b.x - 6, b.y - 9), IM_COL32(120, 160, 210, 90));
                            dl->AddRect(ImVec2(a.x + 6, a.y + 9), ImVec2(b.x - 6, b.y - 9), col, 0.0f, 0, 1.6f);
                        })) {
            editor->currentTool = EditorTool::Create;
            editor->spawnObjectType = 1;
        }

        // 3. Add Circle
        bool isCircleTool = (editor->currentTool == EditorTool::Create && editor->spawnObjectType == 0);
        if (drawToolBtn("##ToolCircle", isCircleTool,
                        HelpUi::actionHelp("Circle Obstacle", "Click on the map to place a circle.",
                                            { Action::ToolCircle, Action::EditorPlaceObject }),
                        [](ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
                            ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
                            dl->AddCircleFilled(c, 9.0f, IM_COL32(120, 160, 210, 90), 20);
                            dl->AddCircle(c, 9.0f, col, 20, 1.6f);
                        })) {
            editor->currentTool = EditorTool::Create;
            editor->spawnObjectType = 0;
        }

        // 4. Spawn point: клік ставить точку спавну
        if (drawToolBtn("##ToolRobotStart", editor->currentTool == EditorTool::PlaceSpawn,
                        HelpUi::actionHelp("Spawn Point", "The place where the robot returns on Reset Run and when the map is opened. "
                                            "The robot itself stays where it is.", { Action::ToolSpawn, Action::EditorPlaceObject }),
                        [](ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
                            ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
                            dl->AddCircle(c, 8.5f, col, 20, 1.6f);
                            dl->AddCircleFilled(c, 2.5f, col, 12);
                            dl->AddLine(c, ImVec2(c.x + 9.5f, c.y), col, 1.8f);
                        })) {
            editor->currentTool = EditorTool::PlaceSpawn;
            if (scene->getRobot()) {
                editor->selectSpawn();
            }
        }

        // 5. Waypoint: клік додає точку маршруту
        if (drawToolBtn("##ToolWaypoint", editor->currentTool == EditorTool::PlaceWaypoint,
                        HelpUi::actionHelp("Waypoint", "Adds a waypoint to the end of the route. "
                                            "Waypoints are saved in a route file (Map panel -> Route), not in the map.",
                                            { Action::ToolWaypoint, Action::EditorPlaceObject }),
                        [](ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 col) {
                            // три точки, з'єднані лінією
                            const ImVec2 p1(a.x + 8.0f, b.y - 9.0f), p2((a.x + b.x) * 0.5f, a.y + 10.0f), p3(b.x - 8.0f, b.y - 12.0f);
                            dl->AddLine(p1, p2, col, 1.4f);
                            dl->AddLine(p2, p3, col, 1.4f);
                            dl->AddCircleFilled(p1, 3.0f, col, 12);
                            dl->AddCircleFilled(p2, 3.0f, col, 12);
                            dl->AddCircleFilled(p3, 3.0f, col, 12);
                        })) {
            editor->currentTool = EditorTool::PlaceWaypoint;
        }

        ImGui::Separator();
        ImGui::Spacing();

        // 6. Delete Selected Obstacle
        Entity* sel = editor->getSelectedEntity();
        Robot* robot = scene->getRobot();
        Environment* env = scene->getEnvironmentPointer();
        bool canDelete = (sel != nullptr && sel != robot && sel != env);

        ImGui::BeginDisabled(!canDelete);
        if (drawToolBtn("##ToolDelete", false,
                        HelpUi::actionHelp("Delete", "Delete the selected obstacle.", { Action::EditorDelete }),
                        [canDelete](ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 /*col*/) {
                            ImU32 delCol = canDelete ? IM_COL32(255, 110, 110, 240) : IM_COL32(130, 130, 135, 120);
                            dl->AddLine(ImVec2(a.x + 8, a.y + 9), ImVec2(b.x - 8, a.y + 9), delCol, 1.6f);
                            dl->AddRect(ImVec2(a.x + 10, a.y + 9), ImVec2(b.x - 10, b.y - 7), delCol, 0.0f, 0, 1.5f);
                            dl->AddLine(ImVec2(a.x + 14, a.y + 13), ImVec2(a.x + 14, b.y - 10), delCol, 1.2f);
                            dl->AddLine(ImVec2(b.x - 14, a.y + 13), ImVec2(b.x - 14, b.y - 10), delCol, 1.2f);
                        })) {
            if (canDelete && env) {
                Renderer::getInstance()->freeEntityMesh(sel);
                env->removeObstacle(static_cast<Obstacle*>(sel));
                editor->setSelectedEntity(nullptr);
                scene->requestGridClear = true;
                session.mapDirty = true;
                session.statusLog.info("Obstacle deleted");
            } else if (sel == robot || sel == env) {
                flashTimer = 0.4f;
                flashTarget = sel;
                flashSpawn = false;
            }
        }
        ImGui::EndDisabled();
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(3);
}

namespace {
// Спільне оформлення нижньої панелі (Player Bar та Editor Bar)
constexpr float BAR_PAD_X = 10.0f;

constexpr float BAR_PAD_Y = 6.0f;

constexpr float BAR_CTRL_H = 28.0f;

constexpr float BAR_PRIMARY_BTN_W = 116.0f;

const ImVec4 BAR_GO_COL        = ImVec4(0.16f, 0.49f, 0.27f, 1.0f);

const ImVec4 BAR_GO_HOVER      = ImVec4(0.20f, 0.59f, 0.33f, 1.0f);

const ImVec4 BAR_GO_ACTIVE     = ImVec4(0.13f, 0.41f, 0.22f, 1.0f);

const ImVec4 BAR_STOP_COL      = ImVec4(0.62f, 0.18f, 0.18f, 1.0f);

const ImVec4 BAR_STOP_HOVER    = ImVec4(0.75f, 0.22f, 0.22f, 1.0f);

const ImVec4 BAR_STOP_ACTIVE   = ImVec4(0.52f, 0.14f, 0.14f, 1.0f);

void drawBarGroupSeparator(ImDrawList* dl, float ctrlH, float gap = 10.0f) {
    ImGui::SameLine(0.0f, gap);
    ImVec2 p = ImGui::GetCursorScreenPos();
    dl->AddLine(ImVec2(p.x + 0.5f, p.y + 4.0f), ImVec2(p.x + 0.5f, p.y + ctrlH - 4.0f),
                IM_COL32(108, 116, 132, 160), 1.0f);
    ImGui::Dummy(ImVec2(1.0f, ctrlH));
    ImGui::SameLine(0.0f, gap);
}

bool drawPrimaryActionButton(ImDrawList* dl, const char* id, const char* text,
                             float width, float height, bool isStopIcon, bool enabled,
                             const ImVec4& colBase, const ImVec4& colHover, const ImVec4& colActive) {
    ImGui::PushStyleColor(ImGuiCol_Button, colBase);
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, colHover);
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, colActive);
    bool clicked = ImGui::Button(id, ImVec2(width, height));
    ImGui::PopStyleColor(3);

    ImVec2 a = ImGui::GetItemRectMin();
    ImVec2 b = ImGui::GetItemRectMax();
    ImVec2 textSz = ImGui::CalcTextSize(text);
    const float iconBoxW = 9.0f;
    const float iconGap = 6.0f;
    const float contentW = iconBoxW + iconGap + textSz.x;
    const float startX = a.x + std::floor((b.x - a.x - contentW) * 0.5f);
    const float midY = (a.y + b.y) * 0.5f;

    ImU32 fgCol = enabled ? IM_COL32(236, 248, 240, 255) : IM_COL32(155, 162, 165, 135);
    ImVec2 ic(startX + iconBoxW * 0.5f, midY);
    if (isStopIcon) {
        dl->AddRectFilled(ImVec2(ic.x - 4.2f, ic.y - 4.2f), ImVec2(ic.x + 4.2f, ic.y + 4.2f), fgCol, 1.0f);
    } else {
        dl->AddTriangleFilled(
            ImVec2(ic.x - 3.6f, ic.y - 4.8f),
            ImVec2(ic.x - 3.6f, ic.y + 4.8f),
            ImVec2(ic.x + 4.8f, ic.y),
            fgCol);
    }
    dl->AddText(ImVec2(startX + iconBoxW + iconGap, std::floor(midY - textSz.y * 0.5f)), fgCol, text);
    return clicked;
}

bool renderBarCenteredCheckbox(const char* id, bool* v, float ctrlH, float barPadY) {
    ImGui::BeginGroup();
    const float startX = ImGui::GetCursorPosX();
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(3.0f, 3.0f));
    const float boxH = ImGui::GetFrameHeight();
    ImGui::SetCursorPos(ImVec2(startX, barPadY + std::floor((ctrlH - boxH) * 0.5f)));
    bool changed = ImGui::Checkbox(id, v);
    ImGui::PopStyleVar();
    // Межі групи рівно на висоту рядка, інакше SameLine зсуває наступний елемент
    ImGui::SetCursorPos(ImVec2(startX, barPadY));
    ImGui::Dummy(ImVec2(boxH, ctrlH));
    ImGui::EndGroup();
    return changed;
}
} // namespace

void GuiManager::renderPlayerBar(Scene* scene, FixedStepper& stepper, SessionContext& session, float screenW, float barY) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, barY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(screenW, BOTTOM_BAR_HEIGHT), ImGuiCond_Always);

    const float ctrlFramePadY = std::max(2.0f, (BAR_CTRL_H - ImGui::GetFontSize()) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(BAR_PAD_X, BAR_PAD_Y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, ctrlFramePadY));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.095f, 0.098f, 0.110f, 0.98f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;

    if (ImGui::Begin("##PlayerBar", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // === 1. Кнопки часу ===
        // 1.1 Reset run
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.19f, 0.23f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.28f, 0.34f, 1.0f));
        if (ImGui::Button("##PlayerResetBtn", ImVec2(BAR_CTRL_H, BAR_CTRL_H))) {
            if (replay.active) {
                replayRequest = ReplayRequest::Restart; // повтор спочатку
            } else {
                if (scene) {
                    scene->resetRobotState(false);
                }
                stepper.resetClock();
                session.statusLog.info("Run reset to start pose");
            }
        }
        ImGui::PopStyleColor(2);
        {
            ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            dl->PathArcTo(c, 6.2f, 0.55f, 5.35f, 18);
            dl->PathStroke(IM_COL32(222, 228, 238, 255), 0, 1.7f);
            ImVec2 tip(c.x + 6.2f * std::cos(0.55f), c.y + 6.2f * std::sin(0.55f));
            dl->AddTriangleFilled(
                ImVec2(tip.x + 2.4f, tip.y + 1.4f),
                ImVec2(tip.x - 3.6f, tip.y + 1.0f),
                ImVec2(tip.x + 0.4f, tip.y - 3.8f),
                IM_COL32(222, 228, 238, 255));
        }
        HelpUi::itemTip(nullptr, nullptr, { replay.active ? Action::ReplayRestart : Action::ResetRun });

        ImGui::SameLine(0.0f, 4.0f);

        // 1.2 Pause / Resume
        if (stepper.paused) {
            ImGui::PushStyleColor(ImGuiCol_Button, BAR_GO_COL);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, BAR_GO_HOVER);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, BAR_GO_ACTIVE);
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.23f, 0.28f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.30f, 0.32f, 0.38f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.21f, 0.25f, 1.0f));
        }
        if (ImGui::Button("##PlayerPauseResumeBtn", ImVec2(BAR_CTRL_H, BAR_CTRL_H))) {
            stepper.togglePause();
            session.statusLog.info(stepper.paused ? "Simulation time paused" : "Simulation time resumed");
        }
        ImGui::PopStyleColor(3);
        {
            ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            if (stepper.paused) {
                dl->AddTriangleFilled(
                    ImVec2(c.x - 3.8f, c.y - 5.6f),
                    ImVec2(c.x - 3.8f, c.y + 5.6f),
                    ImVec2(c.x + 5.6f, c.y),
                    IM_COL32(232, 255, 238, 255));
            } else {
                dl->AddRectFilled(ImVec2(c.x - 4.8f, c.y - 5.2f), ImVec2(c.x - 1.4f, c.y + 5.2f), IM_COL32(230, 235, 245, 255), 0.8f);
                dl->AddRectFilled(ImVec2(c.x + 1.4f, c.y - 5.2f), ImVec2(c.x + 4.8f, c.y + 5.2f), IM_COL32(230, 235, 245, 255), 0.8f);
            }
        }
        HelpUi::itemTip(stepper.paused ? "Resume" : "Pause", nullptr, { Action::PauseTime });

        ImGui::SameLine(0.0f, 4.0f);

        // 1.3 Один крок на паузі
        ImGui::BeginDisabled(!stepper.paused);
        ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.19f, 0.23f, 1.0f));
        ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.28f, 0.34f, 1.0f));
        if (ImGui::Button("##PlayerStepBtn", ImVec2(BAR_CTRL_H, BAR_CTRL_H))) {
            stepper.requestSingleStep();
        }
        ImGui::PopStyleColor(2);
        {
            ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
            ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
            ImU32 stepCol = stepper.paused ? IM_COL32(226, 232, 242, 255) : IM_COL32(130, 135, 145, 125);
            dl->AddTriangleFilled(
                ImVec2(c.x - 5.2f, c.y - 5.2f),
                ImVec2(c.x - 5.2f, c.y + 5.2f),
                ImVec2(c.x + 2.4f, c.y),
                stepCol);
            dl->AddRectFilled(ImVec2(c.x + 3.4f, c.y - 5.2f), ImVec2(c.x + 5.6f, c.y + 5.2f), stepCol, 0.5f);
        }
        ImGui::EndDisabled();
        HelpUi::itemTip(nullptr, nullptr, { Action::StepTime });

        drawBarGroupSeparator(dl, BAR_CTRL_H);

        // === 2. Швидкість часу (+ помаранчевий real x..., коли впираємось у cap) ===
        {
            static float dragRawScale = 1.0f;
            static bool isDraggingScale = false;
            static bool wasShiftWhileDragging = false;

            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(UiTheme::ColorLight, "Speed");
            ImGui::SameLine(0.0f, 6.0f);

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.17f, 0.21f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.25f, 0.27f, 0.33f, 1.0f));
            if (ImGui::Button("##SpeedStepDown", ImVec2(20.0f, BAR_CTRL_H))) {
                stepper.stepDownTimeScale();
                dragRawScale = stepper.timeScale;
            }
            ImVec2 leftMin = ImGui::GetItemRectMin();
            {
                ImVec2 a = leftMin, b = ImGui::GetItemRectMax();
                ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
                dl->AddTriangleFilled(
                    ImVec2(c.x + 2.6f, c.y - 4.0f),
                    ImVec2(c.x + 2.6f, c.y + 4.0f),
                    ImVec2(c.x - 3.2f, c.y),
                    IM_COL32(205, 212, 226, 240));
            }
            HelpUi::itemTip(nullptr, nullptr, { Action::TimeSlower });

            ImGui::SameLine(0.0f, 0.0f);

            const ImGuiIO& io = ImGui::GetIO();
            const ImGuiID dragId = ImGui::GetID("##PlayerTimeScale");
            const bool isTempInput = ImGui::TempInputIsActive(dragId);
            const bool isActiveDrag = (ImGui::GetActiveID() == dragId) && !isTempInput;

            if (!isActiveDrag) {
                dragRawScale = stepper.timeScale;
                wasShiftWhileDragging = false;
            } else if (wasShiftWhileDragging && !io.KeyShift) {
                dragRawScale = stepper.timeScale;
            }

            const bool shiftSnap = isActiveDrag && io.KeyShift;
            const bool altPrecise = isActiveDrag && io.KeyAlt;
            const float dragSpeed = altPrecise ? 0.0055f : 0.036f;

            ImGuiSliderFlags dragFlags = ImGuiSliderFlags_Logarithmic |
                                         ImGuiSliderFlags_AlwaysClamp |
                                         ImGuiSliderFlags_NoSpeedTweaks;

            char snappedFmt[32];
            const char* activeFmt = "\xC3\x97%.2f";
            if (shiftSnap) {
                float snappedPreview = FixedStepper::snapToLadder(dragRawScale);
                std::snprintf(snappedFmt, sizeof(snappedFmt), "\xC3\x97%.2f", snappedPreview);
                activeFmt = snappedFmt;
                dragFlags |= ImGuiSliderFlags_NoRoundToFormat;
            }

            float editedVal = isActiveDrag ? dragRawScale : stepper.timeScale;
            ImGui::SetNextItemWidth(72.0f);
            bool changed = ImGui::DragFloat("##PlayerTimeScale", &editedVal, dragSpeed,
                                            FixedStepper::MIN_TIME_SCALE, FixedStepper::MAX_TIME_SCALE,
                                            activeFmt, dragFlags);

            if (ImGui::IsItemActivated()) {
                dragRawScale = stepper.timeScale;
                isDraggingScale = !ImGui::TempInputIsActive(dragId);
                wasShiftWhileDragging = io.KeyShift;
            }
            if (changed) {
                if (ImGui::TempInputIsActive(dragId) || !isDraggingScale) {
                    stepper.setTimeScale(editedVal);
                    dragRawScale = stepper.timeScale;
                } else {
                    dragRawScale = std::clamp(editedVal, FixedStepper::MIN_TIME_SCALE, FixedStepper::MAX_TIME_SCALE);
                    if (io.KeyShift) {
                        stepper.setTimeScale(FixedStepper::snapToLadder(dragRawScale));
                    } else {
                        stepper.setTimeScale(dragRawScale);
                    }
                }
            }
            if (isActiveDrag) {
                wasShiftWhileDragging = io.KeyShift;
            }
            if (ImGui::IsItemDeactivated()) {
                isDraggingScale = false;
                wasShiftWhileDragging = false;
                dragRawScale = stepper.timeScale;
            }

            timeScaleFieldHovered = ImGui::IsItemHovered(); // для підказок статус-бару
            if (!ImGui::IsPopupOpen("##TimeScaleContextMenu")) {
                HelpUi::itemTip("Time Scale", "Speed of the simulation time, from x0.1 to x10.",
                                { Action::ScaleDrag, Action::ScalePrecise, Action::ScaleSnap, Action::ScaleType,
                                  Action::ScalePresets, Action::TimeSlower, Action::TimeFaster, Action::TimeNormal });
            }

            if (ImGui::BeginPopupContextItem("##TimeScaleContextMenu")) {
                ImGui::TextDisabled("Time Scale");
                ImGui::Separator();
                for (int i = 0; i < FixedStepper::NUM_SCALES; ++i) {
                    float s = FixedStepper::TIME_SCALES[i];
                    char itemLbl[32];
                    if (std::abs(s - std::round(s)) < 1e-4f) {
                        std::snprintf(itemLbl, sizeof(itemLbl), "\xC3\x97%.0f", s);
                    } else if (std::abs(s * 10.0f - std::round(s * 10.0f)) < 1e-4f) {
                        std::snprintf(itemLbl, sizeof(itemLbl), "\xC3\x97%.1f", s);
                    } else {
                        std::snprintf(itemLbl, sizeof(itemLbl), "\xC3\x97%.2f", s);
                    }
                    bool selected = (std::abs(stepper.timeScale - s) < 1e-3f);
                    if (ImGui::MenuItem(itemLbl, nullptr, selected)) {
                        stepper.setTimeScale(s);
                        dragRawScale = stepper.timeScale;
                    }
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Reset to \xC3\x97" "1", actionKeyText(Action::TimeNormal).c_str())) {
                    stepper.setTimeScale(1.0f);
                    dragRawScale = 1.0f;
                }
                ImGui::EndPopup();
            }

            ImGui::SameLine(0.0f, 0.0f);
            if (ImGui::Button("##SpeedStepUp", ImVec2(20.0f, BAR_CTRL_H))) {
                stepper.stepUpTimeScale();
                dragRawScale = stepper.timeScale;
            }
            ImVec2 rightMax = ImGui::GetItemRectMax();
            {
                ImVec2 a = ImGui::GetItemRectMin(), b = rightMax;
                ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
                dl->AddTriangleFilled(
                    ImVec2(c.x - 2.6f, c.y - 4.0f),
                    ImVec2(c.x - 2.6f, c.y + 4.0f),
                    ImVec2(c.x + 3.2f, c.y),
                    IM_COL32(205, 212, 226, 240));
            }
            HelpUi::itemTip(nullptr, nullptr, { Action::TimeFaster });
            ImGui::PopStyleColor(2);
            ImGui::PopStyleVar();

            // Рамка навколо всього контрола
            dl->AddRect(leftMin, rightMax, IM_COL32(78, 86, 102, 180), 3.0f, 0, 1.0f);

            if (!stepper.paused && stepper.speedCapped) {
                ImGui::SameLine(0.0f, 6.0f);
                ImGui::AlignTextToFramePadding();
                ImGui::TextColored(ImVec4(1.0f, 0.62f, 0.16f, 1.0f), "(real \xC3\x97%.1f)", stepper.effectiveTimeScale);
                {
                    char capTip[200];
                    std::snprintf(capTip, sizeof(capTip), "The limit of %d physics steps per frame is reached: requested \xC3\x97%.2f, achieved \xC3\x97%.2f.",
                                  FixedStepper::MAX_STEPS_PER_FRAME_CAP, stepper.timeScale, stepper.effectiveTimeScale);
                    HelpUi::itemTip("Real Time Scale", capTip);
                }
            }
        }

        drawBarGroupSeparator(dl, BAR_CTRL_H);

        // === 3. Час симуляції ===
        {
            ImGui::BeginGroup();
            ImVec2 cur = ImGui::GetCursorScreenPos();
            ImVec2 cc(cur.x + 8.0f, cur.y + BAR_CTRL_H * 0.5f);
            dl->AddCircle(cc, 6.5f, IM_COL32(170, 185, 205, 230), 16, 1.4f);
            dl->AddLine(cc, ImVec2(cc.x, cc.y - 4.0f), IM_COL32(170, 185, 205, 230), 1.3f);
            dl->AddLine(cc, ImVec2(cc.x + 3.2f, cc.y + 1.0f), IM_COL32(170, 185, 205, 230), 1.3f);
            ImGui::Dummy(ImVec2(17.0f, BAR_CTRL_H));
            ImGui::SameLine(0.0f, 4.0f);

            int totalTenths = static_cast<int>(std::floor(stepper.simTime * 10.0 + 1e-6));
            int mins = totalTenths / 600;
            int remTenths = totalTenths % 600;
            int secs = remTenths / 10;
            int tenths = remTenths % 10;

            ImGui::AlignTextToFramePadding();
            ImGui::Text("%02d:%02d.%d", mins, secs, tenths);
            ImGui::EndGroup();
            HelpUi::itemTip("Simulation Time", "Time since the last reset: Reset Run or the Reset Timer button on the right.", { Action::ResetRun });

            // 3.1 Reset timer: обнуляє лише годинник, робота і метрики не чіпає
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.18f, 0.19f, 0.23f, 1.0f));
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.28f, 0.34f, 1.0f));
            if (ImGui::Button("##PlayerResetTimerBtn", ImVec2(BAR_CTRL_H, BAR_CTRL_H))) {
                stepper.resetSimTime();
                session.statusLog.info("Timer reset");
            }
            ImGui::PopStyleColor(2);
            {
                // значок: кругова стрілка, всередині стрілки годинника
                ImVec2 a = ImGui::GetItemRectMin(), b = ImGui::GetItemRectMax();
                ImVec2 c((a.x + b.x) * 0.5f, (a.y + b.y) * 0.5f);
                const ImU32 col = IM_COL32(222, 228, 238, 255);
                dl->PathArcTo(c, 7.0f, 0.55f, 5.35f, 18);
                dl->PathStroke(col, 0, 1.5f);
                ImVec2 tip(c.x + 7.0f * std::cos(0.55f), c.y + 7.0f * std::sin(0.55f));
                dl->AddTriangleFilled(
                    ImVec2(tip.x + 2.2f, tip.y + 1.3f),
                    ImVec2(tip.x - 3.3f, tip.y + 0.9f),
                    ImVec2(tip.x + 0.4f, tip.y - 3.5f),
                    col);
                dl->AddLine(c, ImVec2(c.x, c.y - 3.8f), col, 1.3f);
                dl->AddLine(c, ImVec2(c.x + 2.8f, c.y + 0.9f), col, 1.3f);
            }
            HelpUi::itemTip("Reset Timer", "Only the clock goes back to 00:00.0: the robot, the task and the run metrics are not touched. Reset Run resets everything.");
        }

        // === 4. Керування завданням (по правому краю) ===
        if (replay.active) {
            // Replay: назва повтору і кнопки замість Manual / Autopilot і GO / STOP
            // Три вигляди від повного до короткого, береться перший, що влазить
            char fullTitle[48], title[48];
            std::snprintf(fullTitle, sizeof(fullTitle), "Replay: run #%d", replay.run.runNumber);
            const char* editLabel = "Edit this run";
            const char* simLabel = "To Simulation";
            const char* exitLabel = "Exit replay";
            float restartW = 70.0f, editW = 104.0f, simW = 108.0f, exitW = 92.0f, groupW = 0.0f;
            const float leftEnd = ImGui::GetItemRectMax().x - ImGui::GetWindowPos().x + 12.0f; // кінець лівої частини панелі
            for (int level = 0; level < 3; ++level) {
                if (level == 0) {
                    std::snprintf(title, sizeof(title), "%s", fullTitle);
                } else {
                    editLabel = "Edit";
                    simLabel = "To Sim";
                    exitLabel = "Exit";
                    editW = 50.0f;
                    simW = 64.0f;
                    exitW = 50.0f;
                    if (level == 1) std::snprintf(title, sizeof(title), "%s", fullTitle);
                    else std::snprintf(title, sizeof(title), "#%d", replay.run.runNumber);
                }
                groupW = ImGui::CalcTextSize(title).x + 12.0f + restartW + 4.0f + editW + 4.0f + simW + 4.0f + exitW + 17.0f + 132.0f + BAR_PAD_X;
                if (screenW - groupW >= leftEnd) break;
            }
            const std::string editId = std::string(editLabel) + "##ReplayEdit";
            const std::string simId = std::string(simLabel) + "##ReplayToSim";
            const std::string exitId = std::string(exitLabel) + "##ReplayExit";
            ImGui::SameLine(std::max(ImGui::GetCursorPosX() + 12.0f, screenW - groupW));
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(UiTheme::ColorImportant, "%s", title);
            {
                char replayTip[768];
                std::snprintf(replayTip, sizeof(replayTip), "Group: %s\nRoute: %s, repeat %d\nFolder: %s\nRecorded: %s\n\n"
                              "The run is computed again from the copies in the run folder. Robot, Route and the Map Editor are locked; "
                              "pause, step, speed, camera and layers work.",
                              replay.run.groupLabel.c_str(), replay.run.route.name.c_str(), replay.run.repeat, replay.run.folder.c_str(),
                              replay.recorded.empty() ? "?" : replay.recorded.c_str());
                HelpUi::itemTip(fullTitle, replayTip);
            }
            ImGui::SameLine(0.0f, 12.0f);
            if (ImGui::Button("Restart##ReplayRestart", ImVec2(restartW, BAR_CTRL_H))) replayRequest = ReplayRequest::Restart;
            HelpUi::itemTip(nullptr, nullptr, { Action::ReplayRestart });
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::Button(editId.c_str(), ImVec2(editW, BAR_CTRL_H))) replayRequest = ReplayRequest::ExitKeepParams;
            HelpUi::itemTip("Edit This Run", "Leave the replay and keep the robot parameters of this run (your map, route and robot pose come back; the profile file is not changed).");
            ImGui::SameLine(0.0f, 4.0f);
            if (ImGui::Button(simId.c_str(), ImVec2(simW, BAR_CTRL_H))) replayRequest = ReplayRequest::Exit;
            HelpUi::itemTip("To Simulation", "Leave the replay and stay in Simulation: your map, route, robot and parameters come back as they were.");
            ImGui::SameLine(0.0f, 4.0f);
            ImGui::PushStyleColor(ImGuiCol_Button, BAR_STOP_COL);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, BAR_STOP_HOVER);
            ImGui::PushStyleColor(ImGuiCol_ButtonActive, BAR_STOP_ACTIVE);
            if (ImGui::Button(exitId.c_str(), ImVec2(exitW, BAR_CTRL_H))) replayRequest = ReplayRequest::ExitToExperiments;
            ImGui::PopStyleColor(3);
            HelpUi::itemTip("Exit Replay", "Leave the replay and go back to Experiments -> Results; your map, route, robot and parameters come back as they were.");
        } else {
        const float segManualW = 66.0f;
        const float segAutoW = 78.0f;
        const float segTotalW = segManualW + segAutoW;
        const float sepW = 17.0f; // 8 + 1 + 8
        const float badgeMinW = 132.0f;
        const float rightGroupW = segTotalW + sepW + BAR_PRIMARY_BTN_W + sepW + badgeMinW + BAR_PAD_X;
        const float rightStartX = std::max(ImGui::GetCursorPosX() + 12.0f, screenW - rightGroupW);
        ImGui::SameLine(rightStartX);

        // 4.1 Перемикач Manual | Autopilot
        {
            const bool isAuto = (scene && scene->autonomousMode);
            const ImVec4 activeBg     = ImVec4(0.20f, 0.45f, 0.70f, 1.0f);
            const ImVec4 activeHover  = ImVec4(0.25f, 0.52f, 0.78f, 1.0f);
            const ImVec4 idleBg       = ImVec4(0.14f, 0.15f, 0.18f, 1.0f);
            const ImVec4 idleHover    = ImVec4(0.22f, 0.24f, 0.29f, 1.0f);

            ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 0.0f);

            ImGui::PushStyleColor(ImGuiCol_Button, !isAuto ? activeBg : idleBg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, !isAuto ? activeHover : idleHover);
            ImGui::PushStyleColor(ImGuiCol_Text, !isAuto ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : UiTheme::ColorLight);
            if (ImGui::Button("Manual##SegManualBtn", ImVec2(segManualW, BAR_CTRL_H))) {
                if (scene && scene->autonomousMode) {
                    scene->autonomousMode = false;
                    scene->stopTask();
                }
            }
            ImGui::PopStyleColor(3);
            ImVec2 segMin = ImGui::GetItemRectMin();
            HelpUi::itemTip("Manual", "Drive the robot yourself.",
                            { Action::DriveForward, Action::TurnLeft, Action::DriveBackward, Action::TurnRight });

            ImGui::SameLine(0.0f, 0.0f);

            ImGui::PushStyleColor(ImGuiCol_Button, isAuto ? activeBg : idleBg);
            ImGui::PushStyleColor(ImGuiCol_ButtonHovered, isAuto ? activeHover : idleHover);
            ImGui::PushStyleColor(ImGuiCol_Text, isAuto ? ImVec4(1.0f, 1.0f, 1.0f, 1.0f) : UiTheme::ColorLight);
            if (ImGui::Button("Autopilot##SegAutoBtn", ImVec2(segAutoW, BAR_CTRL_H))) {
                if (scene && !scene->autonomousMode) {
                    scene->autonomousMode = true;
                    if (scene->targetPoint && scene->targetPoint->active) {
                        scene->requestPathUpdate();
                    }
                }
            }
            ImGui::PopStyleColor(3);
            ImVec2 segMax = ImGui::GetItemRectMax();
            HelpUi::itemTip("Autopilot", "The robot drives to the target along the planned path.",
                            { Action::SetTarget, Action::AddWaypoint, Action::ToggleTask });

            ImGui::PopStyleVar();

            dl->AddRect(segMin, segMax, IM_COL32(82, 92, 110, 210), 3.0f, 0, 1.0f);
            dl->AddLine(ImVec2(segMin.x + segManualW, segMin.y + 1.0f),
                        ImVec2(segMin.x + segManualW, segMax.y - 1.0f),
                        IM_COL32(82, 92, 110, 190), 1.0f);
        }

        drawBarGroupSeparator(dl, BAR_CTRL_H, 8.0f);

        // 4.2 Кнопка GO / STOP фіксованої ширини
        const bool canGoStop = (scene != nullptr && scene->autonomousMode && scene->targetPoint && scene->targetPoint->active);
        const bool isMoving = (canGoStop && scene->targetPoint->isMovingTo);

        ImGui::BeginDisabled(!canGoStop);
        if (isMoving) {
            if (drawPrimaryActionButton(dl, "##PlayerGoStopBtn", "STOP", BAR_PRIMARY_BTN_W, BAR_CTRL_H,
                                        true, canGoStop, BAR_STOP_COL, BAR_STOP_HOVER, BAR_STOP_ACTIVE)) {
                scene->stopTask();
                session.statusLog.info("Autopilot stopped");
            }
        } else {
            if (drawPrimaryActionButton(dl, "##PlayerGoStopBtn", "GO", BAR_PRIMARY_BTN_W, BAR_CTRL_H,
                                        false, canGoStop, BAR_GO_COL, BAR_GO_HOVER, BAR_GO_ACTIVE)) {
                scene->startTask();
                session.statusLog.info("Autopilot started");
            }
        }
        ImGui::EndDisabled();
        {
            const char* goWhat = (!scene || !scene->autonomousMode) ? "Switch to Autopilot and set a target on the map first."
                               : !scene->targetPoint->active ? "Set a target on the map first."
                               : (isMoving ? "Stop the robot task." : "Start the robot task.");
            HelpUi::itemTip("Go / Stop", goWhat, { Action::ToggleTask, Action::SetTarget });
        }
        } // не Replay

        drawBarGroupSeparator(dl, BAR_CTRL_H, 8.0f);

        // 4.3 Значок стану (мінімальна ширина, щоб текст не зсував кнопки)
        ImU32 badgeDotCol = IM_COL32(150, 155, 165, 255);
        ImVec4 badgeTextCol = UiTheme::ColorLight;
        const char* badgeText = "Idle";
        // номер точки, до якої їде робот (для звичайної цілі 1)
        char badgeBuf[32];
        const int waypointNumber = scene ? scene->activeWaypointNumber() : 1;

        if (stepper.paused) {
            badgeDotCol = IM_COL32(255, 215, 95, 255);
            badgeTextCol = UiTheme::ColorImportant;
            if (scene && scene->autonomousMode && scene->targetPoint && scene->targetPoint->isMovingTo) {
                std::snprintf(badgeBuf, sizeof(badgeBuf), "Paused (#%d)", waypointNumber);
                badgeText = badgeBuf;
            } else {
                badgeText = "Paused";
            }
        } else if (scene && !scene->autonomousMode) {
            const Robot* r = scene->getRobot();
            if (r && (std::abs(r->motion.v) > 1.0f || std::abs(r->motion.omega) > 0.03f)) {
                badgeDotCol = IM_COL32(110, 185, 255, 255);
                badgeTextCol = UiTheme::ColorAccent;
                badgeText = "Manual";
            } else {
                badgeText = "Idle";
            }
        } else if (scene) {
            switch (scene->taskStatus) {
                case TaskStatus::Driving:
                    badgeDotCol = IM_COL32(85, 245, 115, 255);
                    badgeTextCol = UiTheme::ColorCorrect;
                    std::snprintf(badgeBuf, sizeof(badgeBuf), "Driving -> #%d", waypointNumber);
                    badgeText = badgeBuf;
                    break;
                case TaskStatus::Arrived:
                    badgeDotCol = IM_COL32(95, 225, 210, 255);
                    badgeTextCol = ImVec4(0.45f, 0.92f, 0.85f, 1.0f);
                    badgeText = "Arrived";
                    break;
                case TaskStatus::Blocked:
                    badgeDotCol = IM_COL32(255, 95, 95, 255);
                    badgeTextCol = UiTheme::ColorCritical;
                    badgeText = "Blocked";
                    break;
                case TaskStatus::Waiting:
                    // скільки ще чекати в точці
                    badgeDotCol = IM_COL32(255, 215, 95, 255);
                    badgeTextCol = UiTheme::ColorImportant;
                    std::snprintf(badgeBuf, sizeof(badgeBuf), "Waiting at #%d (%.1f s)", waypointNumber, scene->waitTimeLeft());
                    badgeText = badgeBuf;
                    break;
                case TaskStatus::Idle:
                default:
                    badgeText = "Idle";
                    break;
            }
        }

        {
            ImVec2 cur = ImGui::GetCursorScreenPos();
            dl->AddCircleFilled(ImVec2(cur.x + 5.0f, cur.y + BAR_CTRL_H * 0.5f), 4.2f, badgeDotCol, 12);
            ImGui::Dummy(ImVec2(12.0f, BAR_CTRL_H));
            ImGui::SameLine(0.0f, 4.0f);
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(badgeTextCol, "%s", badgeText);
        }
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(5);
}

void GuiManager::renderEditorBar(Scene* scene, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState, float screenW, float barY) {
    ImGui::SetNextWindowPos(ImVec2(0.0f, barY), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(screenW, BOTTOM_BAR_HEIGHT), ImGuiCond_Always);

    const float ctrlFramePadY = std::max(2.0f, (BAR_CTRL_H - ImGui::GetFontSize()) * 0.5f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(BAR_PAD_X, BAR_PAD_Y));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(8.0f, ctrlFramePadY));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 3.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.095f, 0.098f, 0.110f, 0.98f));

    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse |
                             ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus |
                             ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoDocking;

    if (ImGui::Begin("##EditorBottomBar", nullptr, flags)) {
        ImDrawList* dl = ImGui::GetWindowDrawList();

        // === 1. Snap ===
        if (editor) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(UiTheme::ColorLight, "Snap");
            ImGui::SameLine(0.0f, 6.0f);
            bool snapChanged = renderBarCenteredCheckbox("##EditorSnapCheck", &editor->snapToGrid, BAR_CTRL_H, BAR_PAD_Y);
            HelpUi::itemTip("Snap", "Snap the positions of obstacles to a grid of the arena.");
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::SetNextItemWidth(66.0f);
            snapChanged |= ImGui::DragFloat("##EditorSnapStep", &editor->snapStep, 1.0f, 2.0f, 100.0f, "%.0f px");
            editor->snapStep = std::clamp(editor->snapStep, 2.0f, 100.0f);
            HelpUi::itemTip("Snap Step", "Step of the snap grid, in world px.");
            if (snapChanged && scene) {
                saveSessionSettings(scene, editor, camera, session);
            }
        }

        drawBarGroupSeparator(dl, BAR_CTRL_H);

        // === 2. Grid ===
        if (scene) {
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(UiTheme::ColorLight, "Grid");
            ImGui::SameLine(0.0f, 6.0f);
            if (renderBarCenteredCheckbox("##EditorShowGridCheck", &scene->showGrid, BAR_CTRL_H, BAR_PAD_Y)) {
                saveSessionSettings(scene, editor, camera, session);
            }
            HelpUi::itemTip("Show Grid", "Show the lines of the navigation grid.");
        }

        drawBarGroupSeparator(dl, BAR_CTRL_H);

        // === 3. Права група: Test drive (колір і ширина як у GO) ===
        const float sepW = 17.0f; // 8 + 1 + 8
        const float rightGroupW = sepW + BAR_PRIMARY_BTN_W + BAR_PAD_X;
        const float leftEndX = ImGui::GetCursorPosX();
        const float rightStartX = std::max(leftEndX + 12.0f, screenW - rightGroupW);

        // Ім'я карти (+ *) по центру між лівою і правою групами
        {
            std::string mapShort = displayFileName(session.currentMapPath);
            float nameW = ImGui::CalcTextSize(mapShort.c_str()).x;
            float starW = session.mapDirty ? (4.0f + ImGui::CalcTextSize("*").x) : 0.0f;
            float totalLabelW = nameW + starW;
            float flexW = rightStartX - leftEndX;
            if (flexW >= totalLabelW + 16.0f) {
                float centerX = leftEndX + std::floor((flexW - totalLabelW) * 0.5f);
                ImGui::SameLine(centerX);
                ImGui::AlignTextToFramePadding();
                ImGui::TextUnformatted(mapShort.c_str());
                HelpUi::itemTip("Map File", (session.currentMapPath + (session.mapDirty ? " (unsaved changes)" : "")).c_str());
                if (session.mapDirty) {
                    ImGui::SameLine(0.0f, 4.0f);
                    ImGui::AlignTextToFramePadding();
                    ImGui::TextColored(UiTheme::ColorImportant, "*");
                }
            }
        }

        ImGui::SameLine(rightStartX);
        {
            ImVec2 p = ImGui::GetCursorScreenPos();
            dl->AddLine(ImVec2(p.x + 8.5f, p.y + 4.0f), ImVec2(p.x + 8.5f, p.y + BAR_CTRL_H - 4.0f),
                        IM_COL32(108, 116, 132, 160), 1.0f);
            ImGui::Dummy(ImVec2(sepW, BAR_CTRL_H));
            ImGui::SameLine(0.0f, 0.0f);
        }

        ImGui::BeginDisabled(scene == nullptr);
        if (drawPrimaryActionButton(dl, "##EditorTestDriveBtn", "Test drive", BAR_PRIMARY_BTN_W, BAR_CTRL_H,
                                    false, scene != nullptr, BAR_GO_COL, BAR_GO_HOVER, BAR_GO_ACTIVE)) {
            ModeSwitch::startTestDrive(currentState, scene, stepper, session.statusLog);
        }
        HelpUi::itemTip("Test Drive", "Switch to Simulation and start the autopilot from where the robot stands.");
        ImGui::EndDisabled();
    }
    ImGui::End();

    ImGui::PopStyleColor();
    ImGui::PopStyleVar(5);
}
