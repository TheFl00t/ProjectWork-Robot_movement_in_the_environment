#include "GuiManager.h"
#include "GuiManagerInternal.h"
#include "ExperimentFile.h"
#include "HelpUi.h"

using namespace GuiInternal;

// палітра команд: пошук по всьому, що можна зробити зараз
// відбір і порядок рядків - в CommandSearch.h

std::vector<GuiManager::PaletteCommand> GuiManager::buildPaletteCommands(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner,
                                                                         MapEditor* editor, FixedStepper& stepper, Camera2D& camera,
                                                                         SessionContext& session, AppState& currentState) {
    std::vector<PaletteCommand> list;
    Scene* scene = sceneOwner.get();
    const bool inSim = currentState == AppState::Simulation;
    const bool inEditor = currentState == AppState::Editor;
    const bool filesFree = !replay.active; // під час повтору карти, маршрути й профілі не міняються

    // --- 1. Дії реєстру, що працюють у цьому режимі ---
    {
        ActionHintContext ctx = paletteContext;
        if (currentState == AppState::Experiments) ctx = experimentsHintContext(ExperimentsHover::Page, false, ModNone);
        for (const RegistryCommand& found : registryCommands(ctx)) {
            PaletteCommand cmd;
            cmd.entry = found.entry;
            cmd.action = found.action;
            list.push_back(cmd);
        }
    }

    // --- 2. Пункти меню й кнопки без клавіші ---
    auto add = [&list](const char* category, const char* name, const char* detail, bool enabled, std::function<void()> run,
                       const char* state = "") {
        PaletteCommand cmd;
        cmd.entry.id = menuCommandId(category, name);
        cmd.entry.category = category;
        cmd.entry.name = name;
        cmd.entry.detail = detail;
        cmd.entry.stateText = state;
        cmd.entry.enabled = enabled;
        cmd.run = std::move(run);
        list.push_back(cmd);
    };
    auto onOff = [](bool value) { return value ? "on" : "off"; };
    auto goMode = [this, &currentState, scene, &stepper, &session](AppState target) {
        ModeSwitch::switchMode(currentState, target, scene, stepper, session.statusLog);
    };

    // стан "current" позначає поточний режим (палітра і pie-меню Mode)
    const bool inExperiments = currentState == AppState::Experiments;
    add("Mode", "Go To Simulation", "Open the mode Simulation.", !inSim, [=]() { goMode(AppState::Simulation); }, inSim ? "current" : "");
    add("Mode", "Go To Map Editor", "Open the mode Map Editor.", !inEditor && !replay.active, [=]() { goMode(AppState::Editor); },
        inEditor ? "current" : "");
    add("Mode", "Go To Experiments", "Open the page Experiments.", !inExperiments, [=]() { goMode(AppState::Experiments); },
        inExperiments ? "current" : "");

    if (scene && (inSim || inEditor)) {
        if (inSim && !replay.active) {
            add("Simulation", "Manual Control", "Drive the robot yourself.", scene->autonomousMode, [scene]() {
                scene->autonomousMode = false;
                scene->stopTask();
            });
            add("Simulation", "Autopilot", "The robot drives to the target by itself.", !scene->autonomousMode, [scene]() {
                scene->autonomousMode = true;
                if (scene->targetPoint && scene->targetPoint->active) scene->requestPathUpdate();
            });
            add("Simulation", "Compare Algorithms", "Run the five path search algorithms from the robot to the target.",
                scene->targetPoint && scene->targetPoint->active, [scene, &session]() {
                    if (scene->compareAlgorithms()) session.statusLog.info("Algorithms compared: see the tab Compare algorithms");
                });
        }
        if (inSim) {
            add("Simulation", "Clear Trail", "Remove the driven trail from the map.", true, [scene]() { scene->clearTrail(); });
            add("Simulation", "Reset Metrics", "Zero the run metrics and clear the plots.", !replay.active, [scene]() {
                scene->resetRunMetrics();
                scene->plotHistory.clear();
            });
            add("Simulation", "Reset Timer", "Zero the simulation clock only.", true, [&stepper]() { stepper.resetSimTime(); });
        }
        if (inEditor) {
            add("Map Editor", "Test Drive", "Switch to Simulation and start the autopilot from where the robot stands.", true,
                [this, &currentState, scene, &stepper, &session]() {
                    ModeSwitch::startTestDrive(currentState, scene, stepper, session.statusLog);
                });
        }

        // File
        add("File", "Save Map As...", "Save the map under another name.", filesFree, [this]() { openSaveMapAsNextFrame = true; });
        add("File", "Reload Current Map", "Read the map file again.", filesFree,
            [this, &sceneOwner, editor, &stepper, &camera, &session]() { requestReloadMap(sceneOwner, editor, stepper, camera, session); });
        add("File", "New Route", "Start an empty route.", filesFree, [this, scene, &session]() { requestNewRoute(scene, session); });
        add("File", "Save Route", "Save the route file.", filesFree && !scene->mission.empty(),
            [this, scene, &session]() { requestSaveRoute(scene, session); });
        add("File", "Save Route As...", "Save the route under another name.", filesFree && !scene->mission.empty(),
            [this]() { openSaveRouteAsNextFrame = true; });
        add("File", "Save Profile", "Save the robot profile to its file.", filesFree,
            [this, scene, editor, &camera, &session]() { saveCurrentProfile(scene, editor, camera, session); });
        add("File", "Save Profile As...", "Save the robot profile under another name.", filesFree,
            [this]() { openSaveProfileAsNextFrame = true; });

        // View
        add("View", "Center On Robot", "Move the camera to the robot.", scene->getRobot() != nullptr, [scene, &camera, &session]() {
            camera.centerOn(scene->getRobot()->entityPos);
            session.statusLog.info("Camera centered on robot");
        });
        add("View", "Follow Robot", "The camera follows the robot.", scene->getRobot() != nullptr,
            [&camera]() { camera.followRobot = !camera.followRobot; }, onOff(camera.followRobot));
        add("View", "Center On Target", "Move the camera to the target of the autopilot.", scene->targetPoint && scene->targetPoint->active,
            [this, scene, &camera, &session]() { cameraCenterOnTarget(scene, camera, session); });
        add("View", "Fit Route", "Fit all waypoints of the route in the view.", !scene->mission.empty(),
            [this, scene, &camera, &session]() { cameraFitRoute(scene, camera, session); });
        add("View", "Zoom 100 %", "One unit of the map is one pixel of the screen.", true,
            [this, &camera, &session]() { cameraZoomActual(camera, session); });
        add("View", "Lock View On Resize", "Keep the map scale and place when panels or the window change size.", true,
            [this, scene, editor, &camera, &session]() {
                camera.lockViewOnLayoutChange = !camera.lockViewOnLayoutChange;
                saveSessionSettings(scene, editor, camera, session);
            }, onOff(camera.lockViewOnLayoutChange));
        add("View", "Show Grid Lines", "The lines of the navigation grid.", true, [scene]() { scene->showGrid = !scene->showGrid; },
            onOff(scene->showGrid));
        add("View", "Show Blocked Cells", "The filled cells the robot must not enter.", true,
            [scene]() { scene->showBlockedCells = !scene->showBlockedCells; }, onOff(scene->showBlockedCells));
        add("View", "Show HUD", "The numbers over the map.", true, [this, scene, editor, &camera, &session]() {
            session.showHud = !session.showHud;
            saveSessionSettings(scene, editor, camera, session);
        }, onOff(session.showHud));
        add("View", "Configure HUD...", "Choose what the HUD shows and in which order.", true, [this]() {
            showHudConfigWindow = true;
            focusHudConfigNextFrame = true;
        });
        add("View", "Show Debug Overlays", "Master switch of the Debug group of layers.", true,
            [scene]() { scene->debugLayers.enabled = !scene->debugLayers.enabled; }, onOff(scene->debugLayers.enabled));
        add("View", "Configure Debug Layers...", "Colour, line and labels of every debug layer.", true, [this]() {
            showDebugConfigWindow = true;
            focusDebugConfigNextFrame = true;
        });
        add("View", "Show FPS", "Frames per second in the menu bar.", true, [this, scene, editor, &camera, &session]() {
            session.showFpsOverlay = !session.showFpsOverlay;
            saveSessionSettings(scene, editor, camera, session);
        }, onOff(session.showFpsOverlay));

        // Window: панелі поточного режиму
        add("Window", "Reset Layout", "Put all panels back to their default places.", true, [this, &session]() {
            resetGuiPos = true;
            session.statusLog.info("Window layout reset to defaults");
        });
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode != currentState) continue;
            const CollapsiblePanelId id = desc.id;
            PaletteCommand cmd;
            cmd.entry.id = menuCommandId("Panel", desc.displayTitle); // за цим id панель знаходить pie-меню Panels
            cmd.entry.category = "Panel";
            cmd.entry.name = desc.displayTitle;
            cmd.entry.detail = "Show this panel; a slid out one goes back to its edge tab, a row is minimized, a floating window is closed.";
            cmd.entry.stateText = panelPlaceText(panelPlace(id, session));
            cmd.run = [this, id, &session]() { panelCommand(id, session); };
            list.push_back(cmd);
        }
    }

    // Підказки клавіш статус-бару
    {
        struct Choice { KeyHintMode mode; const char* name; const char* detail; };
        const Choice choices[] = {
            { KeyHintMode::Essential, "Key Hints: Essential", "The status bar shows only what cannot be seen on the screen." },
            { KeyHintMode::All, "Key Hints: All", "The status bar shows every action of the place under the cursor." },
            { KeyHintMode::Off, "Key Hints: Off", "No key hints in the status bar." },
        };
        for (const Choice& choice : choices) {
            const KeyHintMode mode = choice.mode;
            add("View", choice.name, choice.detail, session.keyHints != mode, [this, mode, scene, editor, &camera, &session]() {
                session.keyHints = mode;
                saveSessionSettings(scene, editor, camera, session);
            }, session.keyHints == mode ? "current" : "");
        }
    }
    // Місце самої палітри
    {
        struct Choice { PalettePlace place; const char* name; const char* detail; };
        const Choice choices[] = {
            { PalettePlace::Top, "Palette Position: Top", "The command palette opens under the menu bar." },
            { PalettePlace::Center, "Palette Position: Center", "The command palette opens in the middle of the program window." },
        };
        for (const Choice& choice : choices) {
            const PalettePlace place = choice.place;
            add("View", choice.name, choice.detail, session.palettePlace != place, [this, place, scene, editor, &camera, &session]() {
                session.palettePlace = place;
                saveSessionSettings(scene, editor, camera, session);
            }, session.palettePlace == place ? "current" : "");
        }
    }
    add("Help", "Controls Cheat Sheet", "The window with all mouse and key actions.", true, [this]() { showControlsWindow = true; });

    // --- 3. Файли за назвою ---
    auto addFile = [&list](const char* category, const std::string& key, const std::string& name, const std::string& detail,
                           bool enabled, bool current, std::function<void()> run) {
        PaletteCommand cmd;
        cmd.entry.id = key;
        cmd.entry.category = category;
        cmd.entry.name = name;
        cmd.entry.detail = detail;
        cmd.entry.stateText = current ? "open" : "";
        cmd.entry.enabled = enabled;
        cmd.run = std::move(run);
        list.push_back(cmd);
    };
    for (const std::string& map : paletteMaps) {
        addFile("Open Map", "map:" + map, displayFileName(map), "Open the map " + map + ".", filesFree, map == session.currentMapPath,
                [this, map, &sceneOwner, editor, &stepper, &camera, &session]() { requestOpenMap(map, sceneOwner, editor, stepper, camera, session); });
    }
    if (scene) {
        for (const auto& route : paletteRoutes) {
            const std::string stem = route.first;
            addFile("Open Route", "route:" + stem, stem, "Open the route " + stem + (route.second.empty() ? "." : " (made for " + route.second + ")."),
                    filesFree, stem == session.currentRouteName, [this, stem, scene, &session]() { requestOpenRoute(stem, scene, session); });
        }
        for (const std::string& profile : paletteProfiles) {
            addFile("Robot Profile", "profile:" + profile, profile, "Switch the robot to the profile " + profile + ".", filesFree,
                    profile == session.currentProfileName,
                    [this, profile, scene, editor, &camera, &session]() { switchRobotProfile(profile, scene, editor, camera, session); });
        }
    }
    for (const std::string& stem : paletteExperiments) {
        addFile("Open Experiment", "experiment:" + stem, stem, "Open the experiment " + stem + " on the page Experiments.", !replay.active, false,
                [this, stem, &currentState, scene, &stepper, &session]() {
                    if (currentState != AppState::Experiments) {
                        ModeSwitch::switchMode(currentState, AppState::Experiments, scene, stepper, session.statusLog);
                    }
                    experimentsPage.requestOpen(stem, scene, session);
                });
    }
    (void)window;
    return list;
}

void GuiManager::renderCommandPalette(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper,
                                      Camera2D& camera, SessionContext& session, AppState& currentState, float screenW, float topY) {
    const char* popupName = "##CommandPalette";
    const bool isOpen = ImGui::IsPopupOpen(popupName);

    // клавіша палітри відкриває її, відкриту закриває
    // не відкриваємо під час запуску експерименту і поверх модального вікна
    bool closeNow = false;
    if (ActionInput::uiPressed(Action::CommandPalette)) {
        if (isOpen) closeNow = true;
        else paletteOpenRequest = true;
    }
    if (paletteOpenRequest) {
        paletteOpenRequest = false;
        ImGuiContext& g = *ImGui::GetCurrentContext();
        bool modalOpen = false;
        for (const ImGuiPopupData& popup : g.OpenPopupStack) {
            if (popup.Window && (popup.Window->Flags & ImGuiWindowFlags_Modal)) modalOpen = true;
        }
        if (!experimentsPage.running() && !modalOpen) {
            paletteQuery[0] = '\0';
            paletteSelected = 0;
            paletteScrollToSelected = true;
            paletteMaps = ConfigLoader::listAvailableMaps();
            paletteProfiles = ConfigLoader::listAvailableProfiles();
            paletteRoutes.clear();
            for (const ConfigLoader::RouteFileInfo& route : ConfigLoader::listRoutes()) paletteRoutes.emplace_back(route.stem, route.mapFile);
            paletteExperiments = ExperimentFile::list();
            ImGui::OpenPopup(popupName);
        }
    }

    // місце: під рядком меню або посередині вікна (View -> Palette Position)
    // повна висота = поле пошуку + 10 рядків списку + опис + рядок клавіш
    const float width = std::min(620.0f, std::max(320.0f, screenW - 40.0f));
    const float fullHeight = ImGui::GetFrameHeightWithSpacing() + (ImGui::GetTextLineHeight() + 8.0f) * 10.0f + 4.0f
                           + ImGui::GetTextLineHeightWithSpacing() * 2.0f + 30.0f;
    const float top = palettePopupTop(session.palettePlace, ImGui::GetMainViewport()->Size.y, topY + 34.0f, fullHeight);
    ImGui::SetNextWindowPos(ImVec2((screenW - width) * 0.5f, top), ImGuiCond_Always);
    ImGui::SetNextWindowSize(ImVec2(width, 0.0f), ImGuiCond_Always);
    const PaletteCommand* chosen = nullptr;
    std::vector<PaletteCommand> commands;
    if (ImGui::BeginPopup(popupName, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        commands = buildPaletteCommands(window, sceneOwner, editor, stepper, camera, session, currentState);
        std::vector<CommandEntry> entries;
        entries.reserve(commands.size());
        for (const PaletteCommand& cmd : commands) entries.push_back(cmd.entry);

        // поле пошуку тримає клавіатуру, поки палітра відкрита
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
        if (ImGui::InputTextWithHint("##PaletteQuery", "Type a name; \"section: name\" searches inside one section", paletteQuery, sizeof(paletteQuery))) {
            paletteSelected = 0; // новий запит: вибір знову на першому рядку
            paletteScrollToSelected = true;
        }

        const std::vector<size_t> order = rankCommands(entries, paletteQuery, paletteRecent);
        const int count = static_cast<int>(order.size());
        if (count > 0) {
            if (ActionInput::uiPressed(Action::PaletteNext, true)) { paletteSelected = (paletteSelected + 1) % count; paletteScrollToSelected = true; }
            if (ActionInput::uiPressed(Action::PalettePrev, true)) { paletteSelected = (paletteSelected + count - 1) % count; paletteScrollToSelected = true; }
            paletteSelected = std::max(0, std::min(paletteSelected, count - 1));
        } else {
            paletteSelected = 0;
        }
        if (ActionInput::uiPressed(Action::PaletteClose)) closeNow = true;
        const bool runKey = ActionInput::uiPressed(Action::PaletteRun);

        // Список: не більше десяти рядків, далі прокручування
        const float rowH = ImGui::GetTextLineHeight() + 8.0f;
        const float listH = rowH * static_cast<float>(std::max(1, std::min(count, 10))) + 4.0f;
        const ImVec4 dimCol = ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
        if (ImGui::BeginChild("##PaletteList", ImVec2(0.0f, listH), ImGuiChildFlags_None)) {
            if (count == 0) ImGui::TextDisabled("Nothing found");
            ImDrawList* dl = ImGui::GetWindowDrawList();
            // літери, що збіглися із запитом, отримують світлий фон
            auto drawMatched = [dl](ImVec2 at, const std::string& text, const std::vector<bool>& mask, float alpha) {
                const ImU32 back = ImGui::GetColorU32(ImVec4(1.0f, 0.82f, 0.30f, 0.24f * alpha));
                const float lineH = ImGui::GetTextLineHeight();
                for (size_t i = 0; i < text.size() && i < mask.size();) {
                    if (!mask[i]) { ++i; continue; }
                    size_t end = i;
                    while (end < text.size() && end < mask.size() && mask[end]) ++end;
                    // байти одного символу UTF-8 не розриваємо
                    size_t from = i;
                    while (from > 0 && (static_cast<unsigned char>(text[from]) & 0xC0) == 0x80) --from;
                    size_t to = end;
                    while (to < text.size() && (static_cast<unsigned char>(text[to]) & 0xC0) == 0x80) ++to;
                    const float x0 = at.x + ImGui::CalcTextSize(text.c_str(), text.c_str() + from).x;
                    const float x1 = at.x + ImGui::CalcTextSize(text.c_str(), text.c_str() + to).x;
                    dl->AddRectFilled(ImVec2(x0 - 1.0f, at.y - 1.0f), ImVec2(x1 + 1.0f, at.y + lineH + 1.0f), back, 2.0f);
                    i = end;
                }
            };
            for (int row = 0; row < count; ++row) {
                const PaletteCommand& cmd = commands[order[static_cast<size_t>(row)]];
                const CommandEntry& e = cmd.entry;
                ImGui::PushID(row);
                ImGui::BeginDisabled(!e.enabled);
                const bool clicked = ImGui::Selectable("##row", row == paletteSelected, ImGuiSelectableFlags_None, ImVec2(0.0f, rowH - 4.0f));
                ImGui::EndDisabled();
                // рядок під курсором вибираємо, коли мишу поворухнули, а не коли список прокрутився
                const ImVec2 mouseMove = ImGui::GetIO().MouseDelta;
                if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && (mouseMove.x != 0.0f || mouseMove.y != 0.0f)) paletteSelected = row;
                const ImVec2 rmin = ImGui::GetItemRectMin();
                const ImVec2 rmax = ImGui::GetItemRectMax();
                if (row == paletteSelected && paletteScrollToSelected) {
                    ImGui::SetScrollHereY(0.5f);
                    paletteScrollToSelected = false;
                }
                const float alpha = e.enabled ? 1.0f : 0.45f;
                const float textY = rmin.y + (rmax.y - rmin.y - ImGui::GetTextLineHeight()) * 0.5f;
                const std::string category = e.category + ":";
                const ImU32 dimU32 = ImGui::GetColorU32(ImVec4(dimCol.x, dimCol.y, dimCol.z, dimCol.w * alpha));
                const CommandMatch match = matchCommand(paletteQuery, e);
                drawMatched(ImVec2(rmin.x + 6.0f, textY), e.category, match.categoryMask, alpha);
                dl->AddText(ImVec2(rmin.x + 6.0f, textY), dimU32, category.c_str());
                const float nameX = rmin.x + 6.0f + ImGui::CalcTextSize(category.c_str()).x + 8.0f;
                const std::string right = !e.keyText.empty() ? e.keyText : e.stateText;
                const float rightW = right.empty() ? 0.0f : ImGui::CalcTextSize(right.c_str()).x + 10.0f;
                ImGui::PushClipRect(ImVec2(nameX, rmin.y), ImVec2(rmax.x - rightW - 6.0f, rmax.y), true);
                drawMatched(ImVec2(nameX, textY), e.name, match.nameMask, alpha);
                dl->AddText(ImVec2(nameX, textY), ImGui::GetColorU32(ImGuiCol_Text, alpha), e.name.c_str());
                ImGui::PopClipRect();
                if (!right.empty()) {
                    dl->AddText(ImVec2(rmax.x - rightW, textY), dimU32, right.c_str());
                }
                if ((clicked || (runKey && row == paletteSelected)) && e.enabled) chosen = &cmd;
                ImGui::PopID();
            }
        }
        ImGui::EndChild();

        // Під списком: опис вибраної команди і клавіші палітри
        ImGui::Separator();
        if (count > 0) {
            const CommandEntry& sel = commands[order[static_cast<size_t>(paletteSelected)]].entry;
            const std::string note = sel.enabled ? sel.detail : sel.detail + "  (not available now)";
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", note.c_str());
            ImGui::PopTextWrapPos();
        }
        std::vector<KeyHint> keys;
        for (Action a : { Action::PaletteNext, Action::PalettePrev, Action::PaletteRun, Action::PaletteClose }) {
            keys.push_back(KeyHint{ actionKeyCaps(a), actionInfo(a).name });
        }
        ImGui::Dummy(ImVec2(0.0f, 2.0f));
        HelpUi::keyLine(keys, ImGui::GetContentRegionAvail().x);

        if (chosen || closeNow) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    // виконуємо після закриття палітри: команда може відкрити своє вікно або іншу карту
    if (chosen) {
        rememberCommand(paletteRecent, chosen->entry.id);
        if (chosen->action != Action::Count) {
            ActionInput::trigger(chosen->action);
        } else if (chosen->run) {
            chosen->run();
        }
    }
}
