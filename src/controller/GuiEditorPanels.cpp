// панелі Map Editor: Map, Inspector, Move to..., вибір об'єкта під курсором
#include "GuiManager.h"
#include "GuiManagerInternal.h"

using namespace GuiInternal;

// вміст панелі Map, спільний для пристикованої панелі і flyout
void GuiManager::renderEditorMapPanelBody(Scene* scene, MapEditor* editor, SessionContext& session) {
    if (!scene || !editor) return;
    Environment* env = scene->getEnvironmentPointer();
    Robot* robot = scene->getRobot();
    const auto& obstacles = env->getObstacles();
    Entity* currentSelected = editor->getSelectedEntity();

    ImGui::PushTextWrapPos(0.0f); // перенос тексту, інакше у вузькій панелі з'являється горизонтальна прокрутка
    ImGui::Text("Map: %s", displayFileName(session.currentMapPath).c_str());
    ImGui::PopTextWrapPos();
    if (session.mapDirty) {
        ImGui::SameLine(0.0f, 4.0f);
        ImGui::TextColored(UiTheme::ColorImportant, "*");
    }
    {
        // ті самі дії, що Save / Save as... нижньої смуги редактора
        const float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
        if (ImGui::Button("Save##MapPanel", ImVec2(halfW, 24.0f))) saveMapNextFrame = true;
        HelpUi::itemTip(nullptr, nullptr, { Action::SaveMap });
        ImGui::SameLine();
        if (ImGui::Button("Save as...##MapPanel", ImVec2(halfW, 24.0f))) openSaveMapAsNextFrame = true;
        HelpUi::itemTip("Save Map As", "Save the map under a new name in maps/.");
    }
    ImGui::Separator();

    const SectionUiOptions& ui = sectionUi;
    SectionGroup sections("editor.map", session.sectionGroups, ui, 0);
    auto summary = [](const char* key, const std::string& text) {
        SectionSummaryItem item;
        item.key = key;
        item.text = text;
        return std::vector<SectionSummaryItem>{ item };
    };
    char arenaSize[48];
    std::snprintf(arenaSize, sizeof(arenaSize), "%.0f x %.0f px", env ? env->width : 0.0f, env ? env->height : 0.0f);
    if (env) sections.add("arena", "Arena", summary("size", arenaSize), [&]() {
        float tempW = env->width;
        float tempH = env->height;
        bool sizeChanged = false;

        SectionField::label("w", "Width", ui);
        SectionField::value("%.0f px", static_cast<double>(tempW));
        sizeChanged |= ImGui::SliderFloat("##MapPanelArenaW", &tempW, ARENA_SIZE_MIN, ARENA_SIZE_MAX, "%.0f px");

        SectionField::label("h", "Height", ui);
        SectionField::value("%.0f px", static_cast<double>(tempH));
        sizeChanged |= ImGui::SliderFloat("##MapPanelArenaH", &tempH, ARENA_SIZE_MIN, ARENA_SIZE_MAX, "%.0f px");

        if (sizeChanged) {
            env->setDimensions(tempW, tempH);
            scene->requestGridClear = true;
            session.mapDirty = true;
        }
        ImGui::Spacing();
    });

    // --- маршрут: файл, Loop, Shortest route ---
    SectionExtras routeExtras;
    routeExtras.help.title = "Route";
    routeExtras.help.what = "The waypoints of the route. They are saved in the route file, not in the map.";
    routeExtras.help.note = "A red point lies in a blocked cell.";
    routeExtras.help.keys = {
        { { "Tool Waypoint", "Click" }, "on the map: add a point" },
        { { "Tool Select", "drag" }, "a point: move it" },
        { { "Delete" }, "remove the selected point" },
        { { "LMB", "drag" }, "a [Waypoint] row of Objects onto another: change the order" },
    };
    sections.addEx("route", "Route", summary("points", scene->mission.empty() ? "no waypoints" : std::to_string(scene->mission.size()) + " waypoints"), [&]() {
        renderRouteFileControls(scene, session);
        ImGui::Text("Waypoints: %d", scene->mission.size());
        ImGui::Checkbox("Loop Mission##EditorRoute", &scene->mission.loop);
        bool shortestRoute = scene->mission.autoOrder;
        if (ImGui::Checkbox("Shortest route (auto order)##EditorRoute", &shortestRoute)) {
            scene->setShortestRoute(shortestRoute);
        }
        ImGui::Spacing();
    }, routeExtras);

    char objHeader[64];
    std::snprintf(objHeader, sizeof(objHeader), "Objects (%zu)",
                  obstacles.size() + 3 + static_cast<size_t>(scene->mission.size()));
    sections.add("objects", objHeader, {}, [&]() {
        // список займає решту висоти панелі тільки коли розділ останній,
        // інакше не вище 12 рядків, далі прокрутка
        const std::vector<std::string>& sectionOrder = session.sectionGroups.group("editor.map").order;
        const bool objectsLast = !sectionOrder.empty() && sectionOrder.back() == "objects";
        const int objectRows = static_cast<int>(obstacles.size()) + 3 + scene->mission.size();
        const float listHeight = objectsLast ? 0.0f
            : std::min(objectRows, 12) * ImGui::GetTextLineHeightWithSpacing() + 2.0f * ImGui::GetStyle().WindowPadding.y + 8.0f;
        ImGui::BeginChild("##EditorObjectsList", ImVec2(0.0f, listHeight), true);
        if (ImGui::IsWindowHovered()) objectListHoverFrame = ImGui::GetFrameCount(); // для підказок статус-бару

        if (robot) {
            bool flashActive = (flashTimer > 0.0f && flashTarget == robot);
            if (flashActive) ImGui::PushStyleColor(ImGuiCol_Text, UiTheme::ColorCritical);
            if (ImGui::Selectable("[Robot]", currentSelected == robot)) {
                if (movePick.active) movePickFromList(PlaceRef{ PlaceKind::Robot, -1 });
                else {
                    editor->setSelectedEntity(robot);
                    currentSelected = robot;
                }
            }
            if (flashActive) ImGui::PopStyleColor();

            // спавн окремим рядком: робота можна пересунути, не змінюючи спавн
            const bool spawnFlashActive = (flashTimer > 0.0f && flashSpawn);
            if (spawnFlashActive) ImGui::PushStyleColor(ImGuiCol_Text, UiTheme::ColorCritical);
            if (ImGui::Selectable("[Spawn] Point", editor->isSpawnSelected())) {
                if (movePick.active) movePickFromList(PlaceRef{ PlaceKind::Spawn, -1 });
                else {
                    editor->selectSpawn();
                    currentSelected = nullptr;
                }
            }
            if (spawnFlashActive) ImGui::PopStyleColor();
        }

        // під час Move to... арена і перешкоди ціллю бути не можуть
        ImGui::BeginDisabled(movePick.active);
        if (env) {
            bool flashActive = (flashTimer > 0.0f && flashTarget == env);
            if (flashActive) ImGui::PushStyleColor(ImGuiCol_Text, UiTheme::ColorCritical);
            if (ImGui::Selectable("[Arena] Bounds", currentSelected == env)) {
                editor->setSelectedEntity(env);
                currentSelected = env;
            }
            if (flashActive) ImGui::PopStyleColor();
        }

        ImGui::Separator();
        for (size_t i = 0; i < obstacles.size(); ++i) {
            const bool isCircle = (dynamic_cast<const CircleObstacle*>(obstacles[i].get()) != nullptr);
            char itemLabel[96];
            std::snprintf(itemLabel, sizeof(itemLabel), "%s Obstacle #%zu##ObsItem_%zu",
                          isCircle ? "[Circle]" : "[Rect]  ", i + 1, i);
            if (ImGui::Selectable(itemLabel, currentSelected == obstacles[i].get())) {
                editor->setSelectedEntity(obstacles[i].get());
                currentSelected = obstacles[i].get();
            }
        }

        ImGui::EndDisabled();

        // точки маршруту: вибрана = Scene::mission.selectedIndex, у заблокованій клітинці червона
        if (!scene->mission.empty()) ImGui::Separator();
        const bool otherSelected = (currentSelected != nullptr) || editor->isSpawnSelected();
        int wpMoveFrom = -1, wpMoveTo = -1; // рядок точки перетягнули на місце іншого
        for (int i = 0; i < scene->mission.size(); ++i) {
            char itemLabel[96];
            std::snprintf(itemLabel, sizeof(itemLabel), "[Waypoint] #%d%s##WpItem_%d", i + 1,
                          scene->mission.hasOwnSettings(i) ? "*" : "", i);
            const bool blocked = scene->waypointBlocked(i);
            if (blocked) ImGui::PushStyleColor(ImGuiCol_Text, UiTheme::ColorCritical);
            if (ImGui::Selectable(itemLabel, !otherSelected && scene->mission.selectedIndex == i)) {
                if (movePick.active) movePickFromList(PlaceRef{ PlaceKind::Waypoint, i });
                else {
                    editor->clearSelection();
                    currentSelected = nullptr;
                    scene->mission.selectedIndex = i;
                }
            }
            if (blocked) ImGui::PopStyleColor();
            if (!ImGui::IsMouseDragging(ImGuiMouseButton_Left) && !movePick.active) {
                HelpUi::itemTip("Waypoint", "A point of the route.", { Action::ObjListSelect, Action::ObjListReorder });
            }
            if (ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                ImGui::SetDragDropPayload("EDITOR_WAYPOINT_ROW", &i, sizeof(int));
                ImGui::Text("Waypoint %d", i + 1);
                ImGui::EndDragDropSource();
            }
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("EDITOR_WAYPOINT_ROW")) {
                    wpMoveFrom = *static_cast<const int*>(payload->Data);
                    wpMoveTo = i;
                }
                ImGui::EndDragDropTarget();
            }
        }
        // список міняємо після циклу, а не під час малювання
        if (wpMoveFrom >= 0 && wpMoveFrom != wpMoveTo) {
            scene->reorderWaypoint(wpMoveFrom, wpMoveTo);
            session.statusLog.info("Waypoint #" + std::to_string(wpMoveFrom + 1) + " moved to place " + std::to_string(wpMoveTo + 1));
        }

        ImGui::EndChild();
    });
    sections.render();
}

// кнопка Move to...: вмикає вибір цілі, саме перенесення в updateMovePick
void GuiManager::renderMoveToButton(Scene* scene, SessionContext& session, const PlaceRef& source) {
    if (!scene || !source.valid()) return;
    const bool picking = movePick.active && movePick.source == source;
    if (picking) {
        if (ImGui::Button("Cancel Move to", ImVec2(-1.0f, 0.0f))) cancelMovePick(session, true);
        HelpUi::itemTip("Cancel Move To", nullptr, { Action::MoveToCancel });
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(UiTheme::ColorImportant, "Pick the target: click the robot, the spawn point or a waypoint "
                           "on the map or in the Objects list.");
        ImGui::PopTextWrapPos();
        return;
    }
    if (ImGui::Button("Move to...", ImVec2(-1.0f, 0.0f))) {
        movePick = MovePick{};
        movePick.active = true;
        movePick.source = source;
        session.statusLog.info("Move " + placeName(source) + ": pick the target on the map or in the Objects list");
    }
    HelpUi::itemTip("Move To", "Move this object onto another one: press the button, then pick the robot, the spawn point or a waypoint on the map or in the Objects list. A small menu at the cursor asks what to copy: the place only, or the place and the heading.", { Action::MoveToConfirm, Action::MoveToCancel });
}

void GuiManager::cancelMovePick(SessionContext& session, bool writeLog) {
    if (movePick.active && writeLog) session.statusLog.info("Move to: cancelled");
    const bool swallow = movePick.swallowClick;
    movePick = MovePick{};
    movePick.swallowClick = swallow;
}

// клацнули по вже вибраному об'єкту: якщо під курсором кілька об'єктів,
// відкриваємо їх список (так дістають об'єкт, що лежить під іншим)
void GuiManager::updateSelectionPile(Scene* scene, MapEditor* editor) {
    const char* menuName = "##SelectPileMenu";
    glm::vec2 pos(0.0f);
    if (editor->takePileRequest(pos) && !movePick.active) {
        pileItems = editorObjectsAt(scene, pos);
        if (pileItems.size() >= 2) ImGui::OpenPopup(menuName); // один об'єкт: вибирати нема з чого
    }
    if (ImGui::BeginPopup(menuName)) {
        ImGui::TextDisabled("Under the cursor");
        ImGui::Separator();
        for (size_t i = 0; i < pileItems.size(); ++i) {
            const PileItem& item = pileItems[i];
            const bool current = samePileItem(item, editorSelectionItem(scene, editor));
            ImGui::PushID(static_cast<int>(i));
            if (pileItemAlive(scene, item) && ImGui::MenuItem(item.label.c_str(), nullptr, current)) {
                selectPileItem(scene, editor, item);
            }
            ImGui::PopID();
        }
        ImGui::EndPopup();
    }
}

// рядок Objects клацнули під час вибору цілі: відкриваємо меню перенесення
void GuiManager::movePickFromList(const PlaceRef& target) {
    if (!movePick.active || target == movePick.source) return;
    movePick.candidates.clear();
    movePick.candidates.push_back(target);
    movePick.openMenu = true;
}

// вибір цілі для Move to...: клацання по карті, меню біля курсора і саме перенесення
void GuiManager::updateMovePick(Scene* scene, const Camera2D& camera, SessionContext& session) {
    ImGuiIO& io = ImGui::GetIO();
    if (movePick.swallowClick && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) movePick.swallowClick = false;
    if (!movePick.active) return;
    Robot* robot = scene ? scene->getRobot() : nullptr;
    // об'єкт, який переносять, зник (точку видалили, відкрили іншу карту)
    if (!scene || !robot || (movePick.source.kind == PlaceKind::Waypoint && !scene->mission.validIndex(movePick.source.index))) {
        cancelMovePick(session, false);
        return;
    }

    const char* menuName = "##MoveToMenu";
    const bool menuShown = ImGui::IsPopupOpen(menuName);
    const ImVec2 mouse = io.MousePos;
    const bool overMap = !io.WantCaptureMouse && mouse.x >= centralViewportRect.x && mouse.x <= centralViewportRect.x + centralViewportRect.w
                      && mouse.y >= centralViewportRect.y && mouse.y <= centralViewportRect.y + centralViewportRect.h;

    if (!menuShown && !movePick.openMenu) {
        // Esc або ПКМ по карті: скасувати
        // кадр, у якому Esc закрив меню цілі, не рахується (popupAtFrameStart)
        if ((!io.WantTextInput && !popupAtFrameStart && ActionInput::uiPressed(Action::MoveToCancel))
            || (overMap && ImGui::IsMouseClicked(ImGuiMouseButton_Right))) {
            cancelMovePick(session, true);
            return;
        }
        if (overMap) {
            // усе під курсором, крім самого об'єкта, який переносять
            const glm::vec2 world = camera.screenToWorld(glm::vec2(mouse.x, mouse.y));
            std::vector<PlaceRef> under;
            for (int i = scene->mission.size() - 1; i >= 0; --i) {
                if (glm::distance(world, scene->mission.pointPos(i)) <= 15.0f) under.push_back(PlaceRef{ PlaceKind::Waypoint, i });
            }
            if (robot->containsPoint(world)) under.push_back(PlaceRef{ PlaceKind::Robot, -1 });
            if (spawnMarkerContains(robot->startPos, robot->getRadius(), world)) under.push_back(PlaceRef{ PlaceKind::Spawn, -1 });
            under.erase(std::remove(under.begin(), under.end(), movePick.source), under.end());

            const std::string hint = under.empty() ? "Move " + placeName(movePick.source) + " to: click the target"
                                   : under.size() == 1 ? "Move to " + placeName(under.front())
                                   : "Move to: " + std::to_string(under.size()) + " objects here";
            ImDrawList* fg = ImGui::GetForegroundDrawList();
            const ImVec2 ts = ImGui::CalcTextSize(hint.c_str());
            const ImVec2 a(mouse.x + 16.0f, mouse.y + 14.0f), b(a.x + ts.x + 10.0f, a.y + ts.y + 6.0f);
            fg->AddRectFilled(a, b, IM_COL32(20, 20, 24, 225), 3.0f);
            fg->AddRect(a, b, under.empty() ? IM_COL32(128, 128, 128, 200) : IM_COL32(128, 192, 255, 230), 3.0f);
            fg->AddText(ImVec2(a.x + 5.0f, a.y + 3.0f), under.empty() ? IM_COL32(190, 190, 190, 255) : IM_COL32(255, 255, 255, 255), hint.c_str());
            if (!under.empty()) ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);

            if (ImGui::IsMouseClicked(ImGuiMouseButton_Left) && !under.empty()) {
                movePick.candidates = under;
                movePick.openMenu = true;
            }
        }
    }

    if (movePick.openMenu) {
        movePick.openMenu = false;
        movePick.swallowClick = true; // це натискання не має ще й вибрати об'єкт у редакторі
        ImGui::OpenPopup(menuName);
    }

    // одна ціль: одразу її дії, кілька об'єктів один на одному: рядок на кожен
    // місце і курс разом можна тільки між роботом і спавном, у точки курсу немає
    PlaceRef chosen;
    bool chosenHeading = false, haveChoice = false;
    if (ImGui::BeginPopup(menuName)) {
        const bool sourceHeading = placeHasHeading(movePick.source);
        if (movePick.candidates.size() == 1) {
            ImGui::TextDisabled("Move %s -> %s", placeName(movePick.source).c_str(), placeName(movePick.candidates.front()).c_str());
        } else {
            ImGui::TextDisabled("Move %s -> ...", placeName(movePick.source).c_str());
        }
        ImGui::Separator();
        auto actions = [&](const PlaceRef& target) {
            const bool both = sourceHeading && placeHasHeading(target);
            if (ImGui::MenuItem(both ? "Place only (keep the heading)" : "Move here")) { chosen = target; chosenHeading = false; haveChoice = true; }
            if (both && ImGui::MenuItem("Place and heading")) { chosen = target; chosenHeading = true; haveChoice = true; }
        };
        if (movePick.candidates.size() == 1) {
            actions(movePick.candidates.front());
        } else {
            for (size_t i = 0; i < movePick.candidates.size(); ++i) {
                const PlaceRef& target = movePick.candidates[i];
                ImGui::PushID(static_cast<int>(i));
                if (sourceHeading && placeHasHeading(target)) {
                    if (ImGui::BeginMenu(placeName(target).c_str())) {
                        actions(target);
                        ImGui::EndMenu();
                    }
                } else if (ImGui::MenuItem(placeName(target).c_str())) {
                    chosen = target;
                    haveChoice = true;
                }
                ImGui::PopID();
            }
        }
        ImGui::Separator();
        if (ImGui::MenuItem("Cancel")) {
            ImGui::EndPopup();
            cancelMovePick(session, true);
            return;
        }
        ImGui::EndPopup();
    }

    if (haveChoice) {
        const PlaceRef source = movePick.source;
        if (scene->movePlaceTo(source, chosen, chosenHeading)) {
            if (source.kind == PlaceKind::Spawn) session.mapDirty = true; // спавн зберігається у файлі карти
            session.statusLog.info(placeName(source) + " moved to " + placeName(chosen) + (chosenHeading ? " (place and heading)" : ""));
        } else {
            session.statusLog.warning("Move to: " + placeName(chosen) + " does not exist any more");
        }
        cancelMovePick(session, false);
    }
}

// вміст панелі Inspector: властивості вибраного об'єкта або параметри нового
void GuiManager::renderEditorInspectorBody(Scene* scene, MapEditor* editor, SessionContext& session) {
    if (!scene || !editor) return;
    const SectionUiOptions& ui = sectionUi;
    // колір одним полем HEX + квадрат з палітрою: чотири поля R/G/B/A у вузькій панелі обрізаються
    const ImGuiColorEditFlags kInspectorColorFlags = ImGuiColorEditFlags_DisplayHex | ImGuiColorEditFlags_AlphaBar;
    Environment* env = scene->getEnvironmentPointer();
    Robot* robot = scene->getRobot();
    const auto& obstacles = env->getObstacles();
    Entity* currentSelected = nullptr;

    currentSelected = editor->getSelectedEntity();
    if (!currentSelected && !editor->isSpawnSelected() && scene->mission.validIndex(scene->mission.selectedIndex)) {
        // --- точка маршруту: місце і власні налаштування ---
        const int wpIndex = scene->mission.selectedIndex;
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(UiTheme::ColorAccent, "Waypoint #%d", wpIndex + 1);
        {
            HelpText help;
            help.title = "Waypoint";
            help.what = "Waypoints belong to the route, not to the map.";
            help.note = "They are saved with Map panel -> Route -> Save (routes/*.json).";
            ImGui::SameLine();
            HelpUi::marker(help);
        }
        const float deselW = 74.0f;
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - deselW);
        if (ImGui::Button("Deselect", ImVec2(deselW, 22.0f))) {
            scene->mission.selectedIndex = -1;
        }
        HelpUi::itemTip(nullptr, nullptr, { Action::EditorDeselect });
        ImGui::Separator();
        if (!scene->mission.validIndex(scene->mission.selectedIndex)) return;

        if (scene->waypointBlocked(wpIndex)) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextColored(UiTheme::ColorCritical, "This point is in a blocked cell (an obstacle or too close to one). "
                               "The robot will stop at the nearest free cell.");
            ImGui::PopTextWrapPos();
        }

        SectionGroup wpSections("editor.inspector/waypoint", session.sectionGroups, ui, 0);
        wpSections.add("transform", "Transform", {}, [&]() {
            ImGui::Spacing();
            SectionField::label("position", "Position", ui);
            ImGui::AlignTextToFramePadding();
            const float posSpacing = ImGui::GetStyle().ItemSpacing.x;
            const float posLabelsW = ImGui::CalcTextSize("X").x + ImGui::CalcTextSize("Y").x;
            const float posFieldW = std::max(40.0f,
                std::floor((ImGui::GetContentRegionAvail().x - posLabelsW - 3.0f * posSpacing) * 0.5f));
            glm::vec2 wpPos = scene->mission.pointPos(wpIndex);
            bool wpMoved = false;
            ImGui::Text("X"); ImGui::SameLine();
            ImGui::SetNextItemWidth(posFieldW);
            wpMoved |= ImGui::DragFloat("##WaypointPosX", &wpPos.x, 1.0f, env->entityPos.x, env->entityPos.x + env->width, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            ImGui::SameLine();
            ImGui::Text("Y"); ImGui::SameLine();
            ImGui::SetNextItemWidth(posFieldW);
            wpMoved |= ImGui::DragFloat("##WaypointPosY", &wpPos.y, 1.0f, env->entityPos.y, env->entityPos.y + env->height, "%.1f", ImGuiSliderFlags_AlwaysClamp);
            if (wpMoved) scene->moveWaypoint(wpIndex, wpPos);
            ImGui::Spacing();
        });

        wpSections.add("own", "Own settings", {}, [&]() {
            renderWaypointSettings(scene, wpIndex, session, 0.0f);
            ImGui::Spacing();
        });
        wpSections.render();

        renderMoveToButton(scene, session, PlaceRef{ PlaceKind::Waypoint, wpIndex });
        ImGui::Spacing();
        if (ImGui::Button("Delete waypoint", ImVec2(-1.0f, 26.0f))) {
            scene->removeWaypoint(wpIndex);
            session.statusLog.info("Waypoint #" + std::to_string(wpIndex + 1) + " deleted");
            return;
        }
        return;
    }
    if (editor->isSpawnSelected() && robot) {
        // --- точка спавну: місце і курс, куди робот стає після Reset Run ---
        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(UiTheme::ColorAccent, "Spawn Point");
        {
            HelpText help;
            help.title = "Spawn point";
            help.what = "The robot returns here on Reset Run, when the map is opened and when the program starts.";
            help.note = "Saved in the map file. Marker look: Simulation -> Layers -> Spawn point.";
            ImGui::SameLine();
            HelpUi::marker(help);
        }
        const float deselW = 74.0f;
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - deselW);
        if (ImGui::Button("Deselect", ImVec2(deselW, 22.0f))) {
            editor->clearSelection();
        }
        HelpUi::itemTip(nullptr, nullptr, { Action::EditorDeselect });
        ImGui::Separator();

        SectionGroup spawnSections("editor.inspector/spawn", session.sectionGroups, ui, 0);
        spawnSections.add("transform", "Transform", {}, [&]() {
            ImGui::Spacing();
            SectionField::label("position", "Position", ui);
            ImGui::AlignTextToFramePadding();
            const float posSpacing = ImGui::GetStyle().ItemSpacing.x;
            const float posLabelsW = ImGui::CalcTextSize("X").x + ImGui::CalcTextSize("Y").x;
            const float posFieldW = std::max(40.0f,
                std::floor((ImGui::GetContentRegionAvail().x - posLabelsW - 3.0f * posSpacing) * 0.5f));
            bool spawnChanged = false;
            ImGui::Text("X"); ImGui::SameLine();
            ImGui::SetNextItemWidth(posFieldW);
            spawnChanged |= ImGui::DragFloat("##SpawnPosX", &robot->startPos.x, 1.0f, -2000.0f, 4000.0f, "%.1f");
            ImGui::SameLine();
            ImGui::Text("Y"); ImGui::SameLine();
            ImGui::SetNextItemWidth(posFieldW);
            spawnChanged |= ImGui::DragFloat("##SpawnPosY", &robot->startPos.y, 1.0f, -2000.0f, 4000.0f, "%.1f");

            SectionField::label("heading", "Heading", ui);
            float spawnDeg = glm::degrees(robot->startAngle);
            SectionField::value("%.1f deg", static_cast<double>(spawnDeg));
            if (ImGui::SliderFloat("##SpawnAngle", &spawnDeg, -180.0f, 180.0f, "%.1f deg")) {
                robot->startAngle = glm::radians(spawnDeg);
                spawnChanged = true;
            }
            if (spawnChanged) {
                session.mapDirty = true; // спавн зберігається у файлі карти (robot_start)
            }
            ImGui::Spacing();
        });
        spawnSections.render();

        renderMoveToButton(scene, session, PlaceRef{ PlaceKind::Spawn, -1 });
    }
    else if (currentSelected != nullptr) {
        std::string selTitle = "Selected Object";
        if (currentSelected == robot) {
            selTitle = "Robot";
        } else if (currentSelected == env) {
            selTitle = "Arena Bounds";
        } else {
            for (size_t i = 0; i < obstacles.size(); ++i) {
                if (obstacles[i].get() == currentSelected) {
                    selTitle = "Obstacle #" + std::to_string(i + 1) + " (" + obstacles[i]->getTypeName() + ")";
                    break;
                }
            }
        }

        ImGui::AlignTextToFramePadding();
        ImGui::TextColored(UiTheme::ColorAccent, "%s", selTitle.c_str());
        // кнопка в тому ж рядку, тільки якщо вміщається разом з назвою, інакше з нового рядка
        float deselW = 74.0f;
        float rightBtnX = ImGui::GetWindowContentRegionMax().x - deselW;
        const float titleEndX = ImGui::GetCursorPosX() + ImGui::CalcTextSize(selTitle.c_str()).x;
        if (rightBtnX > titleEndX + 8.0f) {
            ImGui::SameLine(rightBtnX);
        }
        if (ImGui::Button("Deselect", ImVec2(deselW, 22.0f))) {
            editor->setSelectedEntity(nullptr);
            currentSelected = nullptr;
        }
        HelpUi::itemTip(nullptr, nullptr, { Action::EditorDeselect });
        ImGui::Separator();

        if (currentSelected != nullptr) {
            // стан розділів свій для робота, арени і перешкод (набір розділів різний)
            const char* objGroupId = (currentSelected == robot) ? "editor.inspector/robot"
                                   : (currentSelected == env) ? "editor.inspector/arena" : "editor.inspector/obstacle";
            SectionGroup objSections(objGroupId, session.sectionGroups, ui, 0);
            objSections.add("transform", "Transform", {}, [&]() {
                ImGui::Spacing();

                SectionField::label("position", "Position", ui);
            ImGui::AlignTextToFramePadding();
                // X і Y ділять порівну ширину, що лишилась у рядку:
                // поле = (вільна ширина - дві літери - три проміжки) / 2
                const float posSpacing = ImGui::GetStyle().ItemSpacing.x;
                const float posLabelsW = ImGui::CalcTextSize("X").x + ImGui::CalcTextSize("Y").x;
                const float posFieldW = std::max(40.0f,
                    std::floor((ImGui::GetContentRegionAvail().x - posLabelsW - 3.0f * posSpacing) * 0.5f));
                ImGui::Text("X"); ImGui::SameLine();
                ImGui::SetNextItemWidth(posFieldW);

                bool posChanged = false;
                posChanged |= ImGui::DragFloat("##PosX", &currentSelected->entityPos.x, 1.0f, -2000.0f, 4000.0f, "%.1f");

                ImGui::SameLine();
                ImGui::Text("Y"); ImGui::SameLine();
                ImGui::SetNextItemWidth(posFieldW);
                posChanged |= ImGui::DragFloat("##PosY", &currentSelected->entityPos.y, 1.0f, -2000.0f, 4000.0f, "%.1f");

                if (posChanged) {
                    scene->requestGridClear = true;
                    if (currentSelected == robot) {
                        // робота тільки пересунули: спавн і файл карти не змінюються
                        LidarProcessor::updateLidar(*robot, *env);
                    } else {
                        session.mapDirty = true;
                    }
                }

                if (currentSelected == robot) {
                    SectionField::label("heading", "Heading", ui);
                    float angleDeg = glm::degrees(robot->getAngle());
                    SectionField::value("%.1f deg", static_cast<double>(angleDeg));
                    if (ImGui::SliderFloat("##RobotAngle", &angleDeg, -180.0f, 180.0f, "%.1f deg")) {
                        robot->setAngle(glm::radians(angleDeg));
                        LidarProcessor::updateLidar(*robot, *env);
                    }
                    ImGui::Spacing();
                    renderMoveToButton(scene, session, PlaceRef{ PlaceKind::Robot, -1 });
                    ImGui::Spacing();
                    ImGui::PushTextWrapPos(0.0f);
                    ImGui::TextDisabled("Moving the robot here does not change its spawn point and is not saved in the map: "
                                        "Reset Run puts the robot back on the spawn point. Test drive starts from this place.");
                    ImGui::PopTextWrapPos();
                    ImGui::Spacing();
                    ImGui::TextWrapped("Note: Robot speed, physics & body style belong to the Robot Profile (Simulation mode).");
                }
                else if (currentSelected == env) {
                    float tempW = env->width;
                    float tempH = env->height;
                    bool sizeChanged = false;

                    SectionField::label("arena_width", "Arena Width", ui);
                    SectionField::value("%.1f", static_cast<double>(tempW));
                    sizeChanged |= ImGui::SliderFloat("##Width", &tempW, ARENA_SIZE_MIN, ARENA_SIZE_MAX, "%.1f");

                    SectionField::label("arena_height", "Arena Height", ui);
                    SectionField::value("%.1f", static_cast<double>(tempH));
                    sizeChanged |= ImGui::SliderFloat("##Height", &tempH, ARENA_SIZE_MIN, ARENA_SIZE_MAX, "%.1f");

                    if (sizeChanged) {
                        env->setDimensions(tempW, tempH);
                        scene->requestGridClear = true;
                        session.mapDirty = true;
                    }
                }
                else if (auto* circle = dynamic_cast<CircleObstacle*>(currentSelected)) {
                    SectionField::label("radius", "Radius", ui);
                    float r = circle->getRadius();
                    SectionField::value("%.1f", static_cast<double>(r));
                    if (ImGui::SliderFloat("##CircleRad", &r, CIRCLE_RADIUS_MIN, CIRCLE_RADIUS_MAX, "%.1f")) {
                        circle->setRadius(r);
                        scene->requestGridClear = true;
                        session.mapDirty = true;
                    }
                }
                else if (auto* rect = dynamic_cast<RectObstacle*>(currentSelected)) {
                    bool changed = false;
                    float w = rect->getWidth();
                    float h = rect->getHeight();

                    SectionField::label("width", "Width", ui);
                    SectionField::value("%.1f", static_cast<double>(w));
                    changed |= ImGui::SliderFloat("##RectW", &w, RECT_SIZE_MIN, RECT_SIZE_MAX, "%.1f");

                    SectionField::label("height", "Height", ui);
                    SectionField::value("%.1f", static_cast<double>(h));
                    changed |= ImGui::SliderFloat("##RectH", &h, RECT_SIZE_MIN, RECT_SIZE_MAX, "%.1f");

                    if (changed) {
                        rect->setDimensions(w, h);
                        scene->requestGridClear = true;
                        session.mapDirty = true;
                    }
                }
                ImGui::Spacing();
            });

            if (currentSelected != robot) objSections.add("appearance", "Appearance", {}, [&]() {
                ImGui::Spacing();
                bool styleChanged = false;

                if (currentSelected == env) {
                    SectionField::label("outline_color", "Outline Color", ui);
                    SectionField::valueColor(&env->style.outlineColor.r);
                    styleChanged |= ImGui::ColorEdit4("##OutlineTint", &env->style.outlineColor.r, kInspectorColorFlags);

                    SectionField::label("outline_width", "Outline Width", ui);
                    SectionField::value("%.1f", static_cast<double>(env->style.lineWidth));
                    styleChanged |= ImGui::SliderFloat("##LineWidth", &env->style.lineWidth, 1.0f, 5.0f, "%.1f");
                }
                else {
                    RenderStyle* activeStyle = &static_cast<Obstacle*>(currentSelected)->style;
                    SectionField::label("render_mode", "Render Mode", ui);
                    int geomMode = static_cast<int>(activeStyle->mode);
                    SectionField::valueOf(geomMode, "Outline\0Fill\0FillAndOutline\0");
                    if (ImGui::Combo("##DrawMode", &geomMode, "Outline\0Fill\0FillAndOutline\0")) {
                        activeStyle->mode = static_cast<DrawMode>(geomMode);
                        styleChanged = true;
                    }

                    SectionField::label("fill_color", "Fill Color", ui);
                    SectionField::valueColor(&activeStyle->fillColor.r);
                    styleChanged |= ImGui::ColorEdit4("##FillTint", &activeStyle->fillColor.r, kInspectorColorFlags);

                    SectionField::label("outline_color", "Outline Color", ui);
                    SectionField::valueColor(&activeStyle->outlineColor.r);
                    styleChanged |= ImGui::ColorEdit4("##OutlineTint", &activeStyle->outlineColor.r, kInspectorColorFlags);

                    SectionField::label("outline_width", "Outline Width", ui);
                    SectionField::value("%.1f", static_cast<double>(activeStyle->lineWidth));
                    styleChanged |= ImGui::SliderFloat("##LineWidth", &activeStyle->lineWidth, 1.0f, 5.0f, "%.1f");
                }
                if (styleChanged) {
                    session.mapDirty = true;
                }
                ImGui::Spacing();
            });
            objSections.render();

            if (currentSelected != robot && currentSelected != env) {
                ImGui::Spacing();
                ImGui::Separator();
                float halfW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
                if (ImGui::Button("Duplicate", ImVec2(halfW, 26.0f))) {
                    if (Obstacle* copy = editor->duplicateObstacle(scene, static_cast<Obstacle*>(currentSelected))) {
                        currentSelected = copy;
                        session.mapDirty = true;
                        session.statusLog.info("Obstacle duplicated");
                    }
                }
                HelpUi::itemTip("Duplicate", "Make a copy of the selected obstacle.", { Action::EditorDuplicate });
                ImGui::SameLine();
                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.45f, 0.16f, 0.16f, 0.85f));
                if (ImGui::Button("Delete", ImVec2(halfW, 26.0f))) {
                    Renderer::getInstance()->freeEntityMesh(currentSelected);
                    env->removeObstacle(static_cast<Obstacle*>(currentSelected));
                    editor->setSelectedEntity(nullptr);
                    currentSelected = nullptr;
                    scene->requestGridClear = true;
                    session.mapDirty = true;
                    session.statusLog.info("Obstacle deleted");
                }
                ImGui::PopStyleColor();
                HelpUi::itemTip(nullptr, nullptr, { Action::EditorDelete });
            }
        }
    }
    else if (editor->currentTool == EditorTool::Create) {
        ImGui::TextColored(UiTheme::ColorNormal, "New Obstacle Defaults");
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Shape:"); ImGui::SameLine(); // без вирівнювання по колонці: інакше два перемикачі не вміщаються в 280 px
        ImGui::RadioButton("Circle", &editor->spawnObjectType, 0); ImGui::SameLine();
        ImGui::RadioButton("Rectangle", &editor->spawnObjectType, 1);
        ImGui::Separator();

        SectionGroup newSections("editor.inspector/new", session.sectionGroups, ui, 0);
        newSections.add("transform", "Transform", {}, [&]() {
            ImGui::Spacing();
            if (editor->spawnObjectType == 0) {
                SectionField::label("radius", "Radius", ui);
                SectionField::value("%.1f", static_cast<double>(editor->newCircleRadius));
                ImGui::SliderFloat("##RadiusTool", &editor->newCircleRadius, CIRCLE_RADIUS_MIN, CIRCLE_RADIUS_MAX, "%.1f");
            } else {
                SectionField::label("width", "Width", ui);
                SectionField::value("%.1f", static_cast<double>(editor->newRectWidth));
                ImGui::SliderFloat("##WidthTool", &editor->newRectWidth, RECT_SIZE_MIN, RECT_SIZE_MAX, "%.1f");

                SectionField::label("height", "Height", ui);
                SectionField::value("%.1f", static_cast<double>(editor->newRectHeight));
                ImGui::SliderFloat("##HeightTool", &editor->newRectHeight, RECT_SIZE_MIN, RECT_SIZE_MAX, "%.1f");
            }
            ImGui::Spacing();
        });

        newSections.add("appearance", "Appearance", {}, [&]() {
            ImGui::Spacing();
            SectionField::label("render_mode", "Render Mode", ui);
            SectionField::valueOf(editor->newDrawMode, "Outline\0Fill\0FillAndOutline\0");
            ImGui::Combo("##DrawModeTool", &editor->newDrawMode, "Outline\0Fill\0FillAndOutline\0");

            SectionField::label("fill_color", "Fill Color", ui);
            SectionField::valueColor(editor->newFillColor);
            ImGui::ColorEdit4("##FillColorTool", editor->newFillColor, kInspectorColorFlags);

            SectionField::label("outline_color", "Outline Color", ui);
            SectionField::valueColor(editor->newOutlineColor);
            ImGui::ColorEdit4("##OutlineColorTool", editor->newOutlineColor, kInspectorColorFlags);

            SectionField::label("outline_width", "Outline Width", ui);
            SectionField::value("%.1f", static_cast<double>(editor->newLineWidth));
            ImGui::SliderFloat("##LineWidthTool", &editor->newLineWidth, 1.0f, 5.0f, "%.1f");
            ImGui::Spacing();
        });
        newSections.render();

        ImGui::Spacing();
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextColored(UiTheme::ColorImportant, "* Left-click on the map to place obstacle.");
        ImGui::PopTextWrapPos();
    }
    else {
        ImGui::TextDisabled("No object selected.");
        ImGui::Spacing();
        ImGui::TextWrapped("Click an object on the map or choose one from the Objects list on the left.");
    }
}
