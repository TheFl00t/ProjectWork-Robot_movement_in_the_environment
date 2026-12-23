// GuiManager: render, карта / маршрут / повтор заїзду, вікна-запитання
#include "GuiManager.h"
#include "GuiManagerInternal.h"

#ifdef _WIN32
    #ifndef NOMINMAX
        #define NOMINMAX
    #endif
    #define GLFW_EXPOSE_NATIVE_WIN32
    #include <windows.h>
    #include <commdlg.h>
    #include <shellapi.h>
    #include <GLFW/glfw3native.h>
#endif

using namespace GuiInternal;

namespace {
#ifdef _WIN32
std::string openMapFileDialogWin32(GLFWwindow* window) {
    wchar_t fileBuf[MAX_PATH * 4] = {};
    std::error_code ec;
    fs::path initDir = ConfigLoader::getBaseDir() / "maps";
    if (!fs::exists(initDir, ec)) {
        initDir = ConfigLoader::getBaseDir();
    }
    std::wstring initDirW = initDir.wstring();

    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = window ? glfwGetWin32Window(window) : NULL;
    ofn.lpstrFilter = L"JSON Map Files (*.json)\0*.json\0All Files (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = static_cast<DWORD>(sizeof(fileBuf) / sizeof(wchar_t));
    ofn.lpstrInitialDir = initDirW.c_str();
    ofn.lpstrTitle = L"Open Map File";
    // OFN_NOCHANGEDIR: діалог не міняє робочу теку процесу
    ofn.Flags = OFN_PATHMUSTEXIST | OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR;

    if (GetOpenFileNameW(&ofn)) {
        fs::path chosen(fileBuf);
        fs::path base = ConfigLoader::getBaseDir();
        fs::path rel = chosen.lexically_relative(base);
        if (!rel.empty() && rel.native().rfind(L"..", 0) != 0) {
            return rel.generic_u8string();
        }
        return chosen.generic_u8string();
    }
    return {};
}
#endif

void bulletWrapped(const char* text) {
    ImGui::Bullet();
    ImGui::SameLine();
    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextUnformatted(text);
    ImGui::PopTextWrapPos();
}

bool hasWindowKnownToImGui(const char* windowIdName) {
    ImGuiID winId = ImHashStr(windowIdName);
    return (ImGui::FindWindowByID(winId) != nullptr) || (ImGui::FindWindowSettingsByID(winId) != nullptr);
}

struct SavedLayerState {
    bool showGrid = false;
    bool showBlockedCells = false;
    bool showVelocityVector = false;
    bool showCollisionPoint = true;
    bool showLookAheadPoint = true;
    AutopilotDebugLayers debugLayers;
    bool showWaypoints = true;
    bool showWaypointNumbers = true;
    glm::vec4 waypointColor{ 1.0f, 0.75f, 0.15f, 0.95f };
    glm::vec4 waypointOrderColor{ 0.35f, 0.9f, 0.75f, 0.95f };
    bool autonomousMode = false;
    bool lidarVisible = true;
    glm::vec4 lidarColor{ 1.0f, 0.0f, 0.0f, 0.3f };
    RenderStyle pathStyle;
    int pathRenderType = 0;
    RenderStyle targetStyle;
};

SavedLayerState captureLayers(Scene* scene) {
    SavedLayerState st;
    if (!scene) return st;
    st.showGrid = scene->showGrid;
    st.showBlockedCells = scene->showBlockedCells;
    st.showVelocityVector = scene->showVelocityVector;
    st.showCollisionPoint = scene->showCollisionPoint;
    st.showLookAheadPoint = scene->showLookAheadPoint;
    st.debugLayers = scene->debugLayers;
    st.showWaypoints = scene->showWaypoints;
    st.showWaypointNumbers = scene->showWaypointNumbers;
    st.waypointColor = scene->waypointColor;
    st.waypointOrderColor = scene->waypointOrderColor;
    st.autonomousMode = scene->autonomousMode;
    if (scene->getRobot()) {
        st.lidarVisible = scene->getRobot()->getLidar().visible;
        st.lidarColor = scene->getRobot()->getLidar().rayColor;
    }
    if (scene->pathEntity) {
        st.pathStyle = scene->pathEntity->style;
        st.pathRenderType = scene->pathEntity->renderType;
    }
    if (scene->targetPoint) {
        st.targetStyle = scene->targetPoint->style;
    }
    return st;
}

void restoreLayers(Scene* scene, const SavedLayerState& st) {
    if (!scene) return;
    scene->showGrid = st.showGrid;
    scene->showBlockedCells = st.showBlockedCells;
    scene->showVelocityVector = st.showVelocityVector;
    scene->showCollisionPoint = st.showCollisionPoint;
    scene->showLookAheadPoint = st.showLookAheadPoint;
    scene->debugLayers = st.debugLayers;
    scene->showWaypoints = st.showWaypoints;
    scene->showWaypointNumbers = st.showWaypointNumbers;
    scene->waypointColor = st.waypointColor;
    scene->waypointOrderColor = st.waypointOrderColor;
    scene->autonomousMode = st.autonomousMode;
    if (scene->getRobot()) {
        scene->getRobot()->getLidar().visible = st.lidarVisible;
        scene->getRobot()->getLidar().rayColor = st.lidarColor;
    }
    if (scene->pathEntity) {
        scene->pathEntity->style = st.pathStyle;
        scene->pathEntity->renderType = st.pathRenderType;
    }
    if (scene->targetPoint) {
        scene->targetPoint->style = st.targetStyle;
    }
}

// Шари, кольори, Debug переходять з однієї сцени в іншу (Manual / Autopilot не чіпаємо)
void copyViewSettings(Scene* from, Scene* to) {
    if (!from || !to) return;
    const bool autonomous = to->autonomousMode;
    restoreLayers(to, captureLayers(from));
    to->autonomousMode = autonomous;
    to->showObstacles = from->showObstacles;
    to->showPlannedPath = from->showPlannedPath;
    to->showTargetMarker = from->showTargetMarker;
    to->showSpawn = from->showSpawn;
    to->spawnColor = from->spawnColor;
    to->spawnStyle = from->spawnStyle;
    to->showComparedPaths = from->showComparedPaths;
    to->comparedPathWidth = from->comparedPathWidth;
    to->showTrail = from->showTrail;
    to->trailClearOnNewRun = from->trailClearOnNewRun;
    if (from->trailEntity && to->trailEntity) to->trailEntity->style = from->trailEntity->style;
}
} // namespace

void GuiManager::requestQuitWithUnsavedCheck(Scene* scene, SessionContext& session) {
    // спершу повертаємо сцену користувача: питати треба про його карту і маршрут
    if (replay.active) {
        replayRequest = ReplayRequest::ExitAndQuit;
        return;
    }
    // спершу експеримент, потім маршрут, потім карта
    if (experimentsPage.needsQuitQuestion()) {
        experimentsPage.askBeforeQuit();
        return;
    }
    if (routeDirty(scene, session)) {
        pendingRouteAction = PendingRouteAction::QuitApp;
        openUnsavedRoutePopupNextFrame = true;
        return;
    }
    if (session.mapDirty) {
        pendingDirtyAction = PendingDirtyAction::QuitApp;
        openUnsavedPopupNextFrame = true;
        return;
    }
    quitWithoutQuestions = true; // закриття виконає renderPopups
}

void GuiManager::saveSessionSettings(Scene* scene, const MapEditor* editor, const Camera2D& camera, const SessionContext& session) {
    if (!scene) return;
    AppWindowSettings ws;
    ws.width = session.savedWinWidth;
    ws.height = session.savedWinHeight;
    ws.maximized = session.winMaximized;
    ws.followRobot = camera.followRobot;
    ws.lockViewOnLayoutChange = camera.lockViewOnLayoutChange;
    ws.showFpsOverlay = session.showFpsOverlay;
    ws.showHud = session.showHud;
    ws.hideHudWithUi = session.hideHudWithUi;
    ws.keyHints = session.keyHints;
    ws.palettePlace = session.palettePlace;
    ws.sectionGroups = session.sectionGroups;
    ws.hudItems = session.hudItems;
    ws.hudStyle = session.hudStyle;
    ws.telemetryLayout = session.telemetryLayout;
    ws.experimentsSideWidth = session.experimentsSideWidth;
    if (editor) {
        ws.snapToGrid = editor->snapToGrid;
        ws.snapStep = editor->snapStep;
    }
    ws.lastMap = session.currentMapPath;
    ws.lastProfile = session.currentProfileName;
    ws.recentMaps = session.recentMaps;
    ws.dockLayoutIni = session.dockLayoutIni;
    ws.sideTabs = session.sideTabs;
    ConfigLoader::saveAppSettings("settings.json", scene, false, &ws);
}

bool GuiManager::saveCurrentMap(Scene* scene, SessionContext& session) {
    std::string err;
    if (ConfigLoader::saveScene(session.currentMapPath, scene, &err)) {
        session.mapDirty = false;
        session.statusLog.success("Saved map: " + session.currentMapPath);
        return true;
    }
    session.statusLog.error("Failed to save map '" + session.currentMapPath + "': " + err);
    return false;
}

bool GuiManager::openMapNow(const std::string& mapPath, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session) {
    Scene* oldScene = sceneOwner.get();
    RobotProfile currentProfile = oldScene
        ? ConfigLoader::extractRobotProfile(*oldScene, session.currentProfileName)
        : RobotProfile{};
    SavedLayerState currentLayers = captureLayers(oldScene);

    std::string err;
    std::unique_ptr<Scene> newScene = ConfigLoader::tryLoadMap(mapPath, err);
    if (!newScene) {
        session.statusLog.error("Failed to load map '" + mapPath + "': " + err);
        return false;
    }

    Renderer::getInstance()->clearCache();
    sceneOwner = std::move(newScene);
    editorHistoryResetRequest = true; // інша карта: історія Undo спочатку
    Scene* scene = sceneOwner.get();

    // Профіль робота та шари лишаються (змінюється лише світ і стартова поза)
    ConfigLoader::applyRobotProfile(*scene, currentProfile);
    restoreLayers(scene, currentLayers);
    if (editor) editor->setSelectedEntity(nullptr);
    stepper.resetClock();

    session.currentMapPath = fs::u8path(mapPath).generic_u8string();
    session.mapDirty = false;
    // нова карта = порожній маршрут
    session.currentRouteName.clear();
    session.savedRoute = RouteData{};
    ConfigLoader::pushRecentMap(session.recentMaps, session.currentMapPath);

    if (const Environment* env = scene->getEnvironmentPointer()) {
        bool prevFollow = camera.followRobot;
        camera.fit(Rect2D{ env->entityPos.x, env->entityPos.y, env->width, env->height }, 36.0f);
        camera.followRobot = prevFollow;
    }

    saveSessionSettings(scene, editor, camera, session);
    session.statusLog.success("Opened map: " + mapPath);
    return true;
}

// --- Replay: повтор заїзду експерименту ---

// Запити виконуються на початку кадру: тут є власник сцени, вікна ще не малюються
void GuiManager::processReplayRequest(std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera,
                                      SessionContext& session, AppState& currentState) {
    const ReplayRequest request = replayRequest;
    replayRequest = ReplayRequest::None;
    switch (request) {
        case ReplayRequest::Start:
            startReplay(replayRequestFolder, replayRequestRun, sceneOwner, editor, stepper, camera, session, currentState);
            break;
        case ReplayRequest::Restart:
            if (replay.active) startReplay(replay.run.folder, replay.run.runNumber, sceneOwner, editor, stepper, camera, session, currentState);
            break;
        case ReplayRequest::Exit:
            exitReplay(false, sceneOwner, editor, stepper, camera, session);
            break;
        case ReplayRequest::ExitToExperiments:
            // назад на сторінку Experiments, вкладка Results
            exitReplay(false, sceneOwner, editor, stepper, camera, session);
            ModeSwitch::switchMode(currentState, AppState::Experiments, sceneOwner.get(), stepper, session.statusLog);
            experimentsPage.showResultsTab();
            break;
        case ReplayRequest::ExitKeepParams:
            exitReplay(true, sceneOwner, editor, stepper, camera, session);
            break;
        case ReplayRequest::ExitAndQuit:
            exitReplay(false, sceneOwner, editor, stepper, camera, session);
            requestQuitWithUnsavedCheck(sceneOwner.get(), session); // звичайні запитання про незбережене
            break;
        case ReplayRequest::None:
        default: break;
    }
}

bool GuiManager::startReplay(const std::string& folder, int runNumber, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor,
                             FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState) {
    ReplayRun run;
    std::string err;
    if (!ExperimentReplay::load(folder, runNumber, run, err)) {
        session.statusLog.error("Replay: " + err);
        return false;
    }
    // кольори робота лишаються користувачеві (у файлі експерименту їх немає)
    if (Scene* mine = replay.active ? replay.userScene.get() : sceneOwner.get()) {
        const RobotProfile current = ConfigLoader::extractRobotProfile(*mine, session.currentProfileName);
        run.profile.bodyStyle = current.bodyStyle;
        run.profile.headingColor = current.headingColor;
    }
    std::unique_ptr<Scene> fresh = ExperimentReplay::buildScene(run);
    if (!fresh) {
        session.statusLog.error("Replay: cannot load the map copy " + run.mapFile);
        return false;
    }
    copyViewSettings(sceneOwner.get(), fresh.get());

    const bool restart = replay.active && replay.run.folder == folder && replay.run.runNumber == runNumber;
    if (currentState != AppState::Simulation) {
        ModeSwitch::switchMode(currentState, AppState::Simulation, nullptr, stepper, session.statusLog);
    }
    if (!replay.active) {
        // сцена користувача відкладається цілою
        replay.userScene = std::move(sceneOwner);
        replay.userCamera = camera;
        replay.userSimTime = stepper.simTime;
        replay.userPaused = stepper.paused;
    }
    Renderer::getInstance()->clearCache();
    sceneOwner = std::move(fresh);
    if (editor) editor->setSelectedEntity(nullptr);
    waypointWindowOpen = false;
    stepper.resetClock();
    stepper.setPaused(false);

    replay.active = true;
    replay.run = run;
    replay.finishedNoted = false;
    replay.recorded.clear();
    // числа цього заїзду з runs.csv для порівняння
    ResultSet set;
    std::string loadErr;
    if (ExperimentResultsFile::load(folder, set, loadErr)) {
        for (const ResultRun& r : set.runs) {
            if (r.run != runNumber) continue;
            auto metric = [&](const char* key, int decimals) {
                const int index = set.metricIndex(key);
                return index >= 0 ? formatResultNumber(r.metrics[static_cast<size_t>(index)], decimals) : std::string("?");
            };
            replay.recorded = r.outcome + ", " + metric("time_s", 2) + " s, " + metric("driven_px", 1) + " px, contacts " + metric("contacts", 0);
        }
    }

    if (!restart) {
        if (const Environment* env = sceneOwner->getEnvironmentPointer()) {
            const bool prevFollow = camera.followRobot;
            camera.fit(Rect2D{ env->entityPos.x, env->entityPos.y, env->width, env->height }, 36.0f);
            camera.followRobot = prevFollow;
        }
    }
    session.statusLog.info(std::string(restart ? "Replay restarted: run #" : "Replay: run #") + std::to_string(runNumber) + " ("
                           + run.groupLabel + "; route " + run.route.name + "; repeat " + std::to_string(run.repeat) + ") from " + folder);
    return true;
}

// Вихід із повтору. keepParams (Edit this run): параметри робота заїзду лишаються
void GuiManager::exitReplay(bool keepParams, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera,
                            SessionContext& session) {
    if (!replay.active) return;
    copyViewSettings(sceneOwner.get(), replay.userScene.get()); // шари, змінені під час повтору, лишаються
    Renderer::getInstance()->clearCache();
    sceneOwner = std::move(replay.userScene);
    if (editor) editor->setSelectedEntity(nullptr);
    waypointWindowOpen = false;
    camera.center = replay.userCamera.center;
    camera.zoom = replay.userCamera.zoom;
    stepper.resetClock();
    stepper.simTime = replay.userSimTime;
    stepper.setPaused(replay.userPaused);

    const int runNumber = replay.run.runNumber;
    if (keepParams && sceneOwner) {
        ConfigLoader::applyRobotProfile(*sceneOwner, replay.run.profile);
        sceneOwner->requestGridClear = true;
        sceneOwner->requestPathUpdate();
        session.statusLog.info("Replay closed: the robot parameters of run #" + std::to_string(runNumber)
                               + " are kept (" + replay.run.groupLabel + "); the profile file is not changed");
    } else {
        session.statusLog.info("Replay closed: your map, route and robot are back");
    }
    replay = ReplaySession{};
}

// Кінець заїзду (прибуття, Blocked, ліміт часу): пишемо в Log
void GuiManager::watchReplayEnd(Scene* scene, FixedStepper& stepper, SessionContext& session) {
    (void)stepper;
    if (!replay.active || replay.finishedNoted || !scene || !scene->getRobot()) return;
    const bool stopped = std::abs(scene->getRobot()->motion.v) < 0.5f;
    const bool arrived = scene->taskStatus == TaskStatus::Arrived || (scene->targetPoint && !scene->targetPoint->active);
    const bool blocked = scene->taskStatus == TaskStatus::Blocked && stopped;
    const bool timeout = !arrived && !blocked && scene->runMetrics.taskTime >= static_cast<double>(replay.run.timeLimit);
    if (!arrived && !blocked && !timeout) return;
    replay.finishedNoted = true;
    if (timeout) scene->stopTask(); // у записаному заїзді тут вийшов час
    char now[160];
    std::snprintf(now, sizeof(now), "%s, %.2f s, %.1f px, contacts %d", arrived ? "arrived" : (blocked ? "blocked" : "timeout"),
                  scene->runMetrics.taskTime, scene->runMetrics.drivenDistance, scene->runMetrics.collisions);
    session.statusLog.success("Replay of run #" + std::to_string(replay.run.runNumber) + " finished: " + now
                              + (replay.recorded.empty() ? std::string() : " | recorded: " + replay.recorded));
}

void GuiManager::requestOpenMap(const std::string& mapPath, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session) {
    if (routeDirty(sceneOwner.get(), session)) {
        pendingRouteAction = PendingRouteAction::OpenMap;
        pendingMapPath = mapPath;
        openUnsavedRoutePopupNextFrame = true;
    } else if (session.mapDirty) {
        pendingDirtyAction = PendingDirtyAction::OpenMap;
        pendingMapPath = mapPath;
        openUnsavedPopupNextFrame = true;
    } else {
        openMapNow(mapPath, sceneOwner, editor, stepper, camera, session);
    }
}

void GuiManager::requestReloadMap(std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session) {
    if (routeDirty(sceneOwner.get(), session)) {
        pendingRouteAction = PendingRouteAction::ReloadMap;
        pendingMapPath = session.currentMapPath;
        openUnsavedRoutePopupNextFrame = true;
    } else if (session.mapDirty) {
        pendingDirtyAction = PendingDirtyAction::ReloadMap;
        pendingMapPath = session.currentMapPath;
        openUnsavedPopupNextFrame = true;
    } else {
        openMapNow(session.currentMapPath, sceneOwner, editor, stepper, camera, session);
    }
}

// Показати / сховати панель (меню Window)
void GuiManager::togglePanelShown(CollapsiblePanelId id, SessionContext& session) {
    const size_t idx = SideTabManager::indexOf(id);
    if (session.sideTabs.isCollapsedOrFlyout(id)) {
        pendingRestoreRequest[idx] = true;
        return;
    }
    bool& openFlag = panelVisibleFlag(id, session);
    openFlag = !openFlag;
    if (openFlag) {
        pendingFocusPanel[idx] = true;
        if (id == CollapsiblePanelId::SimLog) {
            focusSimLogNextFrame = true;
        } else if (id == CollapsiblePanelId::EditorLog) {
            focusEditorLogNextFrame = true;
        }
    }
}

// Де панель зараз (розкладка читається з минулого кадру)
GuiManager::PanelPlace GuiManager::panelPlace(CollapsiblePanelId id, SessionContext& session) {
    if (session.sideTabs.isFlyout(id)) return PanelPlace::Flyout;
    if (session.sideTabs.isCollapsed(id)) return PanelPlace::SideTab;
    if (!panelVisibleFlag(id, session)) return PanelPlace::Hidden;
    ImGuiWindow* panel = ImGui::FindWindowByName(SideTabManager::descriptor(id).windowName);
    if (!panel || !(panel->Active || panel->WasActive)) return PanelPlace::Unknown;
    ImGuiDockNode* node = panel->DockNode;
    // без вузла стиковки або поза розкладкою програми = плаваюча
    if (!node || !ImGui::DockNodeGetRootNode(node)->IsDockSpace()) return PanelPlace::Floating;
    PanelEdgeSide side = PanelEdgeSide::Left;
    const bool sideDocked = collapseAvailabilityForNode(node, centralViewportRect, side) == CollapseAvailability::Allowed;
    const bool rowDocked = !sideDocked && verticalDockOfNode(node, centralViewportRect) != VerticalDock::None;
    if (rowDocked) {
        const ImGuiDockNode* row = dockRowOfNode(node);
        if (row && SideTabManager::isRowMinimized(row->Size.y)) return PanelPlace::MinimizedRow;
    }
    if (!panel->DockTabIsVisible) return PanelPlace::BehindTab;
    if (sideDocked) return PanelPlace::SideDocked;
    if (rowDocked) return PanelPlace::RowDocked;
    return PanelPlace::OtherDocked;
}

// Текст стану для палітри, "shown" запалює лампочку в pie-меню
const char* GuiManager::panelPlaceText(PanelPlace place) {
    switch (place) {
        case PanelPlace::Unknown: return "";
        case PanelPlace::Hidden: return "hidden";
        case PanelPlace::SideTab: return "side tab";
        case PanelPlace::BehindTab: return "behind a tab";
        case PanelPlace::MinimizedRow: return "minimized";
        default: return "shown";
    }
}

// Команда Panel палітри та pie-меню: показати панель, не міняючи її місця в розкладці.
// Закривається лише плаваюче вікно
void GuiManager::panelCommand(CollapsiblePanelId id, SessionContext& session) {
    const size_t idx = SideTabManager::indexOf(id);
    switch (panelPlace(id, session)) {
        case PanelPlace::Unknown:
            break;
        case PanelPlace::SideTab:
        case PanelPlace::Flyout:
            session.sideTabs.toggleFlyout(id); // як клацання по вкладці крайової смуги
            break;
        case PanelPlace::Hidden:
        case PanelPlace::Floating:
            togglePanelShown(id, session);
            break;
        case PanelPlace::BehindTab:
        case PanelPlace::SideDocked:
        case PanelPlace::OtherDocked:
            pendingFocusPanel[idx] = true;
            break;
        case PanelPlace::MinimizedRow:
            pendingFocusPanel[idx] = true;
            pendingRowRestore[idx] = true;
            break;
        case PanelPlace::RowDocked:
            pendingRowToggle[idx] = true;
            break;
    }
}

void GuiManager::saveCurrentProfile(Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session) {
    if (!scene) return;
    RobotProfile prof = ConfigLoader::extractRobotProfile(*scene, session.currentProfileName);
    std::string relPath = "robots/" + session.currentProfileName + ".json";
    std::string err;
    if (ConfigLoader::saveRobotProfile(relPath, prof, &err)) {
        saveSessionSettings(scene, editor, camera, session);
        session.statusLog.success("Saved profile: " + relPath);
    } else {
        session.statusLog.error("Failed to save profile: " + err);
    }
}

bool GuiManager::switchRobotProfile(const std::string& profileName, Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session) {
    if (!scene) return false;
    std::string filePath = "robots/" + profileName + ".json";
    RobotProfile loaded;
    std::string err;
    if (!ConfigLoader::loadRobotProfile(filePath, loaded, err)) {
        session.statusLog.error("Failed to load profile '" + profileName + "': " + err);
        return false;
    }

    ConfigLoader::applyRobotProfile(*scene, loaded);
    session.currentProfileName = profileName;
    saveSessionSettings(scene, editor, camera, session);
    session.statusLog.info("Switched robot profile to '" + profileName + "'");
    return true;
}

void GuiManager::renderPopups(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session) {
    Scene* scene = sceneOwner.get();

    // Запити сторінки Experiments, далі закриття йде до маршруту і карти
    experimentsPage.renderPopups(scene, session, *this);
    if (experimentsPage.takeQuitContinue()) {
        requestQuitWithUnsavedCheck(scene, session);
    }
    if (quitWithoutQuestions) {
        quitWithoutQuestions = false;
        if (window) {
            allowWindowClose = true;
            glfwSetWindowShouldClose(window, GLFW_TRUE);
        }
    }

    if (openUnsavedPopupNextFrame) {
        ImGui::OpenPopup("Unsaved Map Changes");
        openUnsavedPopupNextFrame = false;
    }

    if (ImGui::BeginPopupModal("Unsaved Map Changes", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::Text("Map '%s' has unsaved changes.", displayFileName(session.currentMapPath).c_str());
        ImGui::TextUnformatted("Do you want to save your changes before continuing?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        auto executePending = [&]() {
            if (pendingDirtyAction == PendingDirtyAction::OpenMap || pendingDirtyAction == PendingDirtyAction::ReloadMap) {
                openMapNow(pendingMapPath, sceneOwner, editor, stepper, camera, session);
            } else if (pendingDirtyAction == PendingDirtyAction::QuitApp && window) {
                allowWindowClose = true;
                glfwSetWindowShouldClose(window, GLFW_TRUE);
            }
            pendingDirtyAction = PendingDirtyAction::None;
        };

        if (ImGui::Button("Save", ImVec2(100, 28))) {
            if (saveCurrentMap(scene, session)) {
                saveSessionSettings(sceneOwner.get(), editor, camera, session);
                executePending();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard", ImVec2(100, 28))) {
            session.mapDirty = false;
            executePending();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 28))) {
            pendingDirtyAction = PendingDirtyAction::None;
            ImGui::CloseCurrentPopup();
        }

        ImGui::EndPopup();
    }

    // === SAVE MAP AS POPUP ===
    if (openSaveMapAsNextFrame) {
        std::string curStem = fs::path(session.currentMapPath).stem().string();
        if (curStem.empty() || curStem == "config") curStem = "custom_map";
        std::snprintf(saveMapNameBuf, sizeof(saveMapNameBuf), "%s", curStem.c_str());
        confirmOverwriteMap = false;
        ImGui::OpenPopup("Save Map As");
        openSaveMapAsNextFrame = false;
    }

    if (ImGui::BeginPopupModal("Save Map As", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Enter new map name (saved into maps/):");
        ImGui::SetNextItemWidth(280.0f);
        if (ImGui::InputText("##SaveMapName", saveMapNameBuf, sizeof(saveMapNameBuf))) {
            confirmOverwriteMap = false;
        }

        std::string stem = ConfigLoader::sanitizeStemName(saveMapNameBuf);
        std::string relTarget = stem.empty() ? "" : ("maps/" + stem + ".json");
        bool exists = !relTarget.empty() && fs::exists(ConfigLoader::resolveDataPath(relTarget));

        if (!relTarget.empty()) {
            ImGui::TextColored(UiTheme::ColorLight, "Target: %s", relTarget.c_str());
        } else {
            ImGui::TextColored(UiTheme::ColorCritical, "Please enter a valid file name.");
        }

        if (exists && confirmOverwriteMap) {
            ImGui::TextColored(UiTheme::ColorImportant, "File '%s' already exists! Click Overwrite to confirm.", relTarget.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::BeginDisabled(relTarget.empty());
        const char* saveBtnLabel = (exists && confirmOverwriteMap) ? "Overwrite" : "Save";
        if (ImGui::Button(saveBtnLabel, ImVec2(120, 28))) {
            if (exists && !confirmOverwriteMap) {
                confirmOverwriteMap = true;
            } else {
                std::string err;
                if (ConfigLoader::saveScene(relTarget, scene, &err)) {
                    session.currentMapPath = relTarget;
                    session.mapDirty = false;
                    ConfigLoader::pushRecentMap(session.recentMaps, session.currentMapPath);
                    saveSessionSettings(scene, editor, camera, session);
                    session.statusLog.success("Saved map as " + relTarget);
                    ImGui::CloseCurrentPopup();
                } else {
                    session.statusLog.error("Failed to save map '" + relTarget + "': " + err);
                }
            }
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 28))) {
            confirmOverwriteMap = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // === UNSAVED ROUTE CHANGES ===
    if (openUnsavedRoutePopupNextFrame) {
        ImGui::OpenPopup("Unsaved Route Changes");
        openUnsavedRoutePopupNextFrame = false;
    }
    if (ImGui::BeginPopupModal("Unsaved Route Changes", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        const bool unnamed = session.currentRouteName.empty();
        ImGui::Text("Route '%s' has unsaved changes.", unnamed ? "(new route)" : session.currentRouteName.c_str());
        ImGui::TextUnformatted("Do you want to save the route before continuing?");
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        // те, що користувач хотів зробити до запитання про маршрут
        auto continuePending = [&]() {
            const PendingRouteAction action = pendingRouteAction;
            pendingRouteAction = PendingRouteAction::None;
            if (action == PendingRouteAction::NewRoute) {
                newRouteNow(scene, session);
            } else if (action == PendingRouteAction::OpenRoute) {
                openRouteNow(pendingRouteStem, scene, session);
            } else if (action == PendingRouteAction::OpenMap || action == PendingRouteAction::ReloadMap) {
                // далі звичайна перевірка змін карти
                if (session.mapDirty) {
                    pendingDirtyAction = (action == PendingRouteAction::OpenMap) ? PendingDirtyAction::OpenMap : PendingDirtyAction::ReloadMap;
                    openUnsavedPopupNextFrame = true;
                } else {
                    openMapNow(pendingMapPath, sceneOwner, editor, stepper, camera, session);
                }
            } else if (action == PendingRouteAction::QuitApp) {
                if (session.mapDirty) {
                    pendingDirtyAction = PendingDirtyAction::QuitApp;
                    openUnsavedPopupNextFrame = true;
                } else if (window) {
                    allowWindowClose = true;
                    glfwSetWindowShouldClose(window, GLFW_TRUE);
                }
            }
        };

        if (ImGui::Button(unnamed ? "Save as..." : "Save", ImVec2(100, 28))) {
            if (unnamed) {
                // маршрут без назви: спершу питаємо назву, дію користувач повторить сам
                pendingRouteAction = PendingRouteAction::None;
                openSaveRouteAsNextFrame = true;
                ImGui::CloseCurrentPopup();
            } else if (saveRouteNow(session.currentRouteName, scene, session)) {
                continuePending();
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::SameLine();
        if (ImGui::Button("Discard", ImVec2(100, 28))) {
            continuePending();
            ImGui::CloseCurrentPopup();
        }
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(100, 28))) {
            pendingRouteAction = PendingRouteAction::None;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // === SAVE ROUTE AS POPUP ===
    if (openSaveRouteAsNextFrame) {
        std::snprintf(saveRouteNameBuf, sizeof(saveRouteNameBuf), "%s",
                      session.currentRouteName.empty() ? "route" : session.currentRouteName.c_str());
        confirmOverwriteRoute = false;
        ImGui::OpenPopup("Save Route As");
        openSaveRouteAsNextFrame = false;
    }
    if (ImGui::BeginPopupModal("Save Route As", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Enter route name (saved into routes/):");
        ImGui::SetNextItemWidth(280.0f);
        if (ImGui::InputText("##SaveRouteName", saveRouteNameBuf, sizeof(saveRouteNameBuf))) {
            confirmOverwriteRoute = false;
        }
        std::string stem = ConfigLoader::sanitizeStemName(saveRouteNameBuf);
        std::string relTarget = stem.empty() ? "" : ("routes/" + stem + ".json");
        bool exists = !relTarget.empty() && fs::exists(fs::u8path(ConfigLoader::resolveDataPath(relTarget)));

        if (!relTarget.empty()) {
            ImGui::TextColored(UiTheme::ColorLight, "Target: %s", relTarget.c_str());
            ImGui::TextDisabled("For map: %s", displayFileName(session.currentMapPath).c_str());
        } else {
            ImGui::TextColored(UiTheme::ColorCritical, "Please enter a valid route name.");
        }
        if (exists && confirmOverwriteRoute) {
            ImGui::TextColored(UiTheme::ColorImportant, "Route '%s' already exists! Click Overwrite to confirm.", stem.c_str());
        }
        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::BeginDisabled(relTarget.empty() || !scene);
        if (ImGui::Button((exists && confirmOverwriteRoute) ? "Overwrite" : "Save", ImVec2(120, 28))) {
            if (exists && !confirmOverwriteRoute) {
                confirmOverwriteRoute = true;
            } else if (saveRouteNow(stem, scene, session)) {
                ImGui::CloseCurrentPopup();
            }
        }
        ImGui::EndDisabled();
        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 28))) {
            confirmOverwriteRoute = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }

    // === SAVE ROBOT PROFILE AS POPUP ===
    if (openSaveProfileAsNextFrame) {
        std::snprintf(saveProfileNameBuf, sizeof(saveProfileNameBuf), "%s", session.currentProfileName.c_str());
        confirmOverwriteProfile = false;
        ImGui::OpenPopup("Save Robot Profile As");
        openSaveProfileAsNextFrame = false;
    }

    if (ImGui::BeginPopupModal("Save Robot Profile As", NULL, ImGuiWindowFlags_AlwaysAutoResize)) {
        ImGui::TextUnformatted("Enter robot profile name (saved into robots/):");
        ImGui::SetNextItemWidth(280.0f);
        if (ImGui::InputText("##SaveProfileName", saveProfileNameBuf, sizeof(saveProfileNameBuf))) {
            confirmOverwriteProfile = false;
        }

        std::string stem = ConfigLoader::sanitizeStemName(saveProfileNameBuf);
        std::string relTarget = stem.empty() ? "" : ("robots/" + stem + ".json");
        bool exists = !relTarget.empty() && fs::exists(ConfigLoader::resolveDataPath(relTarget));

        if (!relTarget.empty()) {
            ImGui::TextColored(UiTheme::ColorLight, "Target: %s", relTarget.c_str());
        } else {
            ImGui::TextColored(UiTheme::ColorCritical, "Please enter a valid profile name.");
        }

        if (exists && confirmOverwriteProfile) {
            ImGui::TextColored(UiTheme::ColorImportant, "Profile '%s' already exists! Click Overwrite to confirm.", stem.c_str());
        }

        ImGui::Spacing();
        ImGui::Separator();
        ImGui::Spacing();

        ImGui::BeginDisabled(relTarget.empty() || !scene);
        const char* btnLabel = (exists && confirmOverwriteProfile) ? "Overwrite" : "Save";
        if (ImGui::Button(btnLabel, ImVec2(120, 28))) {
            if (exists && !confirmOverwriteProfile) {
                confirmOverwriteProfile = true;
            } else {
                RobotProfile prof = ConfigLoader::extractRobotProfile(*scene, stem);
                std::string err;
                if (ConfigLoader::saveRobotProfile(relTarget, prof, &err)) {
                    session.currentProfileName = stem;
                    saveSessionSettings(scene, editor, camera, session);
                    session.statusLog.success("Saved robot profile as " + relTarget);
                    ImGui::CloseCurrentPopup();
                } else {
                    session.statusLog.error("Failed to save profile '" + relTarget + "': " + err);
                }
            }
        }
        ImGui::EndDisabled();

        ImGui::SameLine();
        if (ImGui::Button("Cancel", ImVec2(120, 28))) {
            confirmOverwriteProfile = false;
            ImGui::CloseCurrentPopup();
        }
        ImGui::EndPopup();
    }
}

void GuiManager::render(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper, Camera2D& camera, SessionContext& session, AppState& currentState, int& winWidth, int& winHeight) {
    // запити Replay до малювання: вони міняють саму сцену
    processReplayRequest(sceneOwner, editor, stepper, camera, session, currentState);
    Scene* scene = sceneOwner.get();
    // підказки не заходять на меню і статус-бар
    HelpUi::setSafeArea(ImGui::GetFrameHeight(), STATUS_BAR_HEIGHT);
    // скидається щокадру, таблиця Compare algorithms виставляє знову
    if (scene) scene->comparedHover = -1;
    // Move to... живе лише в редакторі карти
    if (currentState != AppState::Editor && movePick.active) movePick = MovePick{};
    watchReplayEnd(scene, stepper, session);
    const float controlAlignX = 115.0f;

    if (requestExperimentsMode) {
        requestExperimentsMode = false;
        ModeSwitch::switchMode(currentState, AppState::Experiments, scene, stepper, session.statusLog);
    }
    const bool experimentsMode = (currentState == AppState::Experiments);
    if (experimentsMode) {
        // Ctrl+S на сторінці Experiments зберігає експеримент, Ctrl+O не діє
        if (ActionInput::uiPressed(Action::SaveExperiment)) experimentsPage.saveShortcut(session);
    } else if (!replay.active && (saveMapNextFrame || (!ImGui::GetIO().WantTextInput && ActionInput::uiPressed(Action::SaveMap)))) {
        // під час Replay на екрані копія карти заїзду, її не зберігаємо
        if (saveCurrentMap(scene, session)) {
            saveSessionSettings(scene, editor, camera, session);
        }
    }
    saveMapNextFrame = false;
#ifdef _WIN32
    // Ctrl+O -> відкрити файл карти через діалог Windows
    if (!experimentsMode && !replay.active && !ImGui::GetIO().WantTextInput && ActionInput::uiPressed(Action::OpenMap)) {
        std::string chosen = openMapFileDialogWin32(window);
        if (!chosen.empty()) {
            requestOpenMap(chosen, sceneOwner, editor, stepper, camera, session);
            scene = sceneOwner.get();
        }
    }
#endif

    float screenW = static_cast<float>(winWidth);
    float screenH = static_cast<float>(winHeight);

    if (flashTimer > 0.0f) {
        flashTimer -= ImGui::GetIO().DeltaTime;
    }

    const bool anyPopupOpenBefore = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId);
    popupAtFrameStart = anyPopupOpenBefore;
    // ImGui: без клавіатурної навігації Esc не закриває popup, закриваємо верхній самі
    if (anyPopupOpenBefore && !ImGui::GetIO().WantTextInput && ActionInput::uiPressed(Action::MenuClose)) {
        ImGuiContext& g = *ImGui::GetCurrentContext();
        ImGuiWindow* top = g.OpenPopupStack.empty() ? nullptr : g.OpenPopupStack.back().Window;
        if (top && !(top->Flags & ImGuiWindowFlags_Modal)) {
            ImGui::ClosePopupToLevel(g.OpenPopupStack.Size - 1, true);
        }
    }

    // UI приховано: ховаємо flyout
    if (!showUi) {
        session.sideTabs.closeFlyout();
        activeResizingFlyoutIdx = -1;
    } else if (session.sideTabs.closeFlyout(currentState == AppState::Simulation ? AppState::Editor : AppState::Simulation)) {
        // flyout попереднього режиму теж
        activeResizingFlyoutIdx = -1;
    }

    float menuBarHeight = 0.0f;

    // === MENU BAR ===
    if (ImGui::BeginMainMenuBar()) {
        menuBarHeight = ImGui::GetWindowSize().y;
        ImGui::BeginDisabled(experimentsPage.running()); // під час запуску експерименту меню заблоковане
        // під час Replay меню File недоступне
        if (ImGui::BeginMenu("File", !replay.active)) {
            if (ImGui::BeginMenu("Open Map")) {
                fs::path mapsDir = ConfigLoader::getBaseDir() / "maps";
                ImGui::TextDisabled("Maps folder: %s", mapsDir.u8string().c_str());
#ifdef _WIN32
                if (ImGui::MenuItem("Open maps folder")) {
                    std::error_code ec;
                    fs::create_directories(mapsDir, ec);
                    std::wstring mapsDirW = mapsDir.wstring();
                    ShellExecuteW(NULL, L"open", mapsDirW.c_str(), NULL, NULL, SW_SHOWNORMAL);
                }
#endif
                ImGui::Separator();

                auto maps = ConfigLoader::listAvailableMaps();
                if (maps.empty()) {
                    ImGui::TextDisabled("No map files found");
                } else {
                    for (const auto& m : maps) {
                        bool selected = (m == session.currentMapPath);
                        if (ImGui::MenuItem(m.c_str(), nullptr, selected)) {
                            requestOpenMap(m, sceneOwner, editor, stepper, camera, session);
                            scene = sceneOwner.get();
                        }
                    }
                }
                ImGui::EndMenu();
            }

#ifdef _WIN32
            if (ImGui::MenuItem("Open Map from File...", actionKeyText(Action::OpenMap).c_str())) {
                std::string chosen = openMapFileDialogWin32(window);
                if (!chosen.empty()) {
                    requestOpenMap(chosen, sceneOwner, editor, stepper, camera, session);
                    scene = sceneOwner.get();
                }
            }
#endif

            if (ImGui::BeginMenu("Open Recent")) {
                if (session.recentMaps.empty()) {
                    ImGui::TextDisabled("No recent maps");
                } else {
                    for (size_t idx = 0; idx < session.recentMaps.size(); ++idx) {
                        const std::string& recentPath = session.recentMaps[idx];
                        bool isCurrent = (recentPath == session.currentMapPath);
                        std::string itemLabel = recentPath + "##RecentMap" + std::to_string(idx);
                        if (ImGui::MenuItem(itemLabel.c_str(), nullptr, isCurrent)) {
                            requestOpenMap(recentPath, sceneOwner, editor, stepper, camera, session);
                            scene = sceneOwner.get();
                        }
                    }
                    ImGui::Separator();
                    if (ImGui::MenuItem("Clear Recent")) {
                        session.recentMaps.clear();
                        saveSessionSettings(scene, editor, camera, session);
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::MenuItem("Save Map", actionKeyText(Action::SaveMap).c_str(), false, scene != nullptr)) {
                if (saveCurrentMap(scene, session)) {
                    saveSessionSettings(scene, editor, camera, session);
                }
            }

            if (ImGui::MenuItem("Save Map As...", nullptr, false, scene != nullptr)) {
                openSaveMapAsNextFrame = true;
            }

            if (ImGui::MenuItem("Reload Current Map", nullptr, false, scene != nullptr)) {
                requestReloadMap(sceneOwner, editor, stepper, camera, session);
                scene = sceneOwner.get();
            }

#ifdef _WIN32
            if (ImGui::MenuItem("Edit Map File in Notepad")) {
                std::string absMap = ConfigLoader::getConfigPath(session.currentMapPath, false);
                std::wstring absMapW = fs::u8path(absMap).wstring();
                ShellExecuteW(NULL, L"open", L"notepad.exe", absMapW.c_str(), NULL, SW_SHOW);
            }
#endif

            ImGui::Separator();

            if (ImGui::BeginMenu("Route", scene != nullptr)) {
                if (ImGui::MenuItem("New Route")) requestNewRoute(scene, session);
                if (ImGui::BeginMenu("Open Route")) {
                    renderRouteOpenItems(scene, session, true);
                    ImGui::EndMenu();
                }
                if (ImGui::MenuItem("Save Route", nullptr, false, !scene->mission.empty())) requestSaveRoute(scene, session);
                if (ImGui::MenuItem("Save Route As...", nullptr, false, !scene->mission.empty())) openSaveRouteAsNextFrame = true;
                ImGui::EndMenu();
            }

            ImGui::Separator();

            if (ImGui::BeginMenu("Robot Profile")) {
                auto profiles = ConfigLoader::listAvailableProfiles();
                for (const auto& p : profiles) {
                    bool isCur = (p == session.currentProfileName);
                    if (ImGui::MenuItem(p.c_str(), nullptr, isCur)) {
                        switchRobotProfile(p, scene, editor, camera, session);
                    }
                }
                ImGui::EndMenu();
            }

            if (ImGui::MenuItem("Save Profile", nullptr, false, scene != nullptr)) {
                saveCurrentProfile(scene, editor, camera, session);
            }

            if (ImGui::MenuItem("Save Profile As...", nullptr, false, scene != nullptr)) {
                openSaveProfileAsNextFrame = true;
            }

            ImGui::Separator();

            if (ImGui::MenuItem("Save App View as Default", nullptr, false, scene != nullptr)) {
                ConfigLoader::saveAppSettings("settings_default.json", scene, false);
                session.statusLog.success("Saved current layer settings as app defaults");
            }

            if (ImGui::MenuItem("Reset to Defaults", nullptr, false, scene != nullptr)) {
                ConfigLoader::resetToDefaults(scene, "settings_default.json", false);
                session.currentProfileName = "default";
                saveSessionSettings(scene, editor, camera, session);
                session.statusLog.info("Reset robot ('default') and app settings to defaults");
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Edit")) {
            bool inEditor = (currentState == AppState::Editor && editor != nullptr && scene != nullptr);
            Entity* sel = (inEditor && editor) ? editor->getSelectedEntity() : nullptr;
            bool isObs = (inEditor && sel != nullptr && sel != scene->getRobot() && sel != scene->getEnvironmentPointer());

            // саму роботу робить updateEditorHistory (GuiEditorHistory.cpp)
            if (ImGui::MenuItem("Undo", actionKeyText(Action::EditorUndo).c_str(), false, inEditor && editorHistory.canUndo())) {
                editorUndoRequest = -1;
            }
            if (ImGui::MenuItem("Redo", actionKeyText(Action::EditorRedo).c_str(), false, inEditor && editorHistory.canRedo())) {
                editorUndoRequest = 1;
            }
            ImGui::Separator();
            if (ImGui::MenuItem("Select Tool", actionKeyText(Action::ToolSelect).c_str(), inEditor && editor->currentTool == EditorTool::Select, inEditor)) {
                editor->currentTool = EditorTool::Select;
            }
            if (ImGui::MenuItem("Create Rectangle Tool", actionKeyText(Action::ToolRectangle).c_str(), inEditor && editor->currentTool == EditorTool::Create && editor->spawnObjectType == 1, inEditor)) {
                editor->currentTool = EditorTool::Create;
                editor->spawnObjectType = 1;
            }
            if (ImGui::MenuItem("Create Circle Tool", actionKeyText(Action::ToolCircle).c_str(), inEditor && editor->currentTool == EditorTool::Create && editor->spawnObjectType == 0, inEditor)) {
                editor->currentTool = EditorTool::Create;
                editor->spawnObjectType = 0;
            }
            if (ImGui::MenuItem("Place Spawn Point Tool", actionKeyText(Action::ToolSpawn).c_str(), inEditor && editor->currentTool == EditorTool::PlaceSpawn, inEditor)) {
                editor->currentTool = EditorTool::PlaceSpawn;
            }
            if (ImGui::MenuItem("Waypoint Tool", actionKeyText(Action::ToolWaypoint).c_str(), inEditor && editor->currentTool == EditorTool::PlaceWaypoint, inEditor)) {
                editor->currentTool = EditorTool::PlaceWaypoint;
            }
            // меню відкриває renderPieMenu (GuiPie.cpp)
            if (ImGui::MenuItem("Tools Pie Menu", actionKeyText(Action::ToolsPie).c_str(), false, inEditor)) {
                pieOpenRequest = &toolsPieDef();
            }
            HelpUi::itemTip("Tools Pie Menu", "The editor tools around the cursor. Hold the key, move the mouse towards a tool and release the key.",
                            { Action::ToolsPie });
            ImGui::Separator();
            // меню відкриває updateEditorAddMenu (GuiEditorMenus.cpp)
            if (ImGui::MenuItem("Add...", actionKeyText(Action::EditorAddMenu).c_str(), false, inEditor)) {
                editorAdd.openRequest = true;
            }
            HelpUi::itemTip("Add Menu", "A list of what can be added to the map: obstacles and waypoints. Called by the key, it opens at the cursor and the object appears there; typing narrows the list.",
                            { Action::EditorAddMenu });
            if (ImGui::MenuItem("Duplicate Selected", actionKeyText(Action::EditorDuplicate).c_str(), false, isObs)) {
                if (editor->duplicateObstacle(scene, static_cast<Obstacle*>(sel))) {
                    session.mapDirty = true;
                    session.statusLog.info("Obstacle duplicated");
                }
            }
            if (ImGui::MenuItem("Delete Selected", actionKeyText(Action::EditorDelete).c_str(), false, isObs)) {
                Renderer::getInstance()->freeEntityMesh(sel);
                scene->getEnvironmentPointer()->removeObstacle(static_cast<Obstacle*>(sel));
                editor->setSelectedEntity(nullptr);
                scene->requestGridClear = true;
                session.mapDirty = true;
                session.statusLog.info("Obstacle deleted");
            }
            if (ImGui::MenuItem("Deselect", actionKeyText(Action::EditorDeselect).c_str(), false, inEditor && sel != nullptr)) {
                editor->setSelectedEntity(nullptr);
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("View")) {
            bool hasEnv = (scene && scene->getEnvironmentPointer());
            bool hasRobot = (scene && scene->getRobot());

            if (ImGui::MenuItem("Fit Arena", actionKeyText(Action::CameraFit).c_str(), false, hasEnv)) {
                const Environment* env = scene->getEnvironmentPointer();
                camera.fit(Rect2D{ env->entityPos.x, env->entityPos.y, env->width, env->height }, 36.0f);
                camera.followRobot = false;
                session.statusLog.info("Camera fit to arena");
            }
            if (ImGui::MenuItem("Center on Robot", nullptr, false, hasRobot)) {
                camera.centerOn(scene->getRobot()->entityPos);
                session.statusLog.info("Camera centered on robot");
            }
            ImGui::MenuItem("Follow Robot", nullptr, &camera.followRobot, hasRobot);
            if (ImGui::MenuItem("Center on Target", nullptr, false, scene && scene->targetPoint && scene->targetPoint->active)) {
                cameraCenterOnTarget(scene, camera, session);
            }
            if (ImGui::MenuItem("Fit Route", nullptr, false, scene && !scene->mission.empty())) {
                cameraFitRoute(scene, camera, session);
            }
            HelpUi::itemTip("Fit Route", "Fit all waypoints of the route in the view.");
            if (ImGui::MenuItem("Zoom 100 %", nullptr, false, true)) {
                cameraZoomActual(camera, session);
            }
            HelpUi::itemTip("Zoom 100 %", "One unit of the map is one pixel of the screen.");
            if (ImGui::MenuItem("View Pie Menu", actionKeyText(Action::ViewPie).c_str(), false, hasEnv)) {
                pieOpenRequest = &viewPieDef();
            }
            HelpUi::itemTip("View Pie Menu",
                            "These camera commands around the cursor. Hold the key, move the mouse towards a command and release the key. "
                            "A short press leaves the menu open: then click a command.",
                            { Action::ViewPie });
            ImGui::Separator();
            if (ImGui::MenuItem("Lock View on Layout Change", nullptr, &camera.lockViewOnLayoutChange)) {
                saveSessionSettings(scene, editor, camera, session);
                session.statusLog.info(camera.lockViewOnLayoutChange
                    ? "Camera view locked on layout change"
                    : "Camera view unlocked on layout change");
            }
            HelpUi::itemTip("Lock View on Layout Change", "Keep the map scale and its place on the screen when panels or the window change size.");
            if (ImGui::MenuItem("Show FPS", nullptr, &session.showFpsOverlay)) {
                saveSessionSettings(scene, editor, camera, session);
            }
            // перехід робить App на початку наступного кадру (він володіє вікном)
            if (ImGui::MenuItem("Fullscreen", actionKeyText(Action::ToggleFullscreen).c_str(), session.fullscreen)) {
                session.fullscreenRequest = true;
            }
            // Підказки клавіш у рядку стану
            if (ImGui::BeginMenu("Key Hints")) {
                struct HintChoice { KeyHintMode mode; const char* label; const char* what; };
                const HintChoice choices[] = {
                    { KeyHintMode::Essential, "Essential",
                      "Only what cannot be seen on the screen: the mouse gestures of the place under the cursor and the way out of a temporary state. Hold a modifier to see its actions." },
                    { KeyHintMode::All, "All", "Every mouse and key action that works at the place under the cursor." },
                    { KeyHintMode::Off, "Off", "No key hints in the status bar." },
                };
                for (const HintChoice& choice : choices) {
                    if (ImGui::MenuItem(choice.label, nullptr, session.keyHints == choice.mode) && session.keyHints != choice.mode) {
                        session.keyHints = choice.mode;
                        saveSessionSettings(scene, editor, camera, session);
                    }
                    HelpUi::itemTip(choice.label, choice.what);
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("Palette Position")) {
                struct PlaceChoice { PalettePlace place; const char* label; const char* what; };
                const PlaceChoice places[] = {
                    { PalettePlace::Top, "Top", "The command palette opens under the menu bar." },
                    { PalettePlace::Center, "Center", "The command palette opens in the middle of the program window." },
                };
                for (const PlaceChoice& choice : places) {
                    if (ImGui::MenuItem(choice.label, nullptr, session.palettePlace == choice.place) && session.palettePlace != choice.place) {
                        session.palettePlace = choice.place;
                        saveSessionSettings(scene, editor, camera, session);
                    }
                    HelpUi::itemTip(choice.label, choice.what, { Action::CommandPalette });
                }
                ImGui::EndMenu();
            }
            if (ImGui::BeginMenu("HUD")) {
                if (ImGui::MenuItem("Show HUD", nullptr, &session.showHud)) {
                    saveSessionSettings(scene, editor, camera, session);
                }
                if (ImGui::MenuItem("Hide HUD with UI", actionKeyText(Action::ToggleInterface).c_str(), &session.hideHudWithUi)) {
                    saveSessionSettings(scene, editor, camera, session);
                }
                HelpUi::itemTip("Hide HUD with UI", "The HUD disappears together with the panels.", { Action::ToggleInterface });
                ImGui::Separator();
                if (ImGui::MenuItem("Configure HUD...")) {
                    showHudConfigWindow = true;
                    focusHudConfigNextFrame = true;
                }
                HelpUi::itemTip("Configure HUD", "Choose what the HUD shows and in which order.");
                ImGui::EndMenu();
            }
            // Ті самі галочки, що у Layers -> Debug
            if (ImGui::BeginMenu("Debug", scene != nullptr)) {
                ImGui::MenuItem("Show debug overlays", nullptr, &scene->debugLayers.enabled);
                HelpUi::itemTip("Show Debug Overlays", "Master switch of the Debug group (Layers -> Debug).");
                if (ImGui::BeginMenu("Autopilot calculations", scene->debugLayers.enabled)) {
                    // меню не закривається після кліку: можна ввімкнути кілька шарів
                    ImGui::PushItemFlag(ImGuiItemFlags_AutoClosePopups, false);
                    for (const DebugLayerRow& row : autopilotDebugRows(scene)) {
                        ImGui::MenuItem(row.label, nullptr, row.flag);
                        HelpUi::itemTip(row.label, row.tooltip);
                    }
                    ImGui::PopItemFlag();
                    ImGui::EndMenu();
                }
                ImGui::Separator();
                if (ImGui::MenuItem("Configure Debug Layers...")) {
                    showDebugConfigWindow = true;
                    focusDebugConfigNextFrame = true;
                }
                HelpUi::itemTip("Configure Debug Layers", "Colour, line width and style, point size and labels of every debug layer.");
                ImGui::EndMenu();
            }

            ImGui::Separator();

            if (ImGui::BeginMenu("Grid")) {
                if (scene) {
                    ImGui::MenuItem("Show Grid Lines", nullptr, &scene->showGrid);
                    ImGui::MenuItem("Show Blocked Cell Fills", nullptr, &scene->showBlockedCells);
                } else {
                    ImGui::TextDisabled("No active scene");
                }
                ImGui::EndMenu();
            }

            ImGui::Separator();
            ImGui::MenuItem("ImGui Debugger", nullptr, &showImGuiDebugger);
            HelpUi::itemTip("ImGui Debugger", "Dear ImGui Metrics / Debugger: docking tree, node flags, hovered window.");

            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Window")) {
            if (ImGui::MenuItem("Reset Layout")) {
                resetGuiPos = true;
                session.statusLog.info("Window layout reset to defaults");
            }
            ImGui::MenuItem("Show Interface", actionKeyText(Action::ToggleInterface).c_str(), &showUi);
            ImGui::Separator();
            {
                // Панелі поточного режиму
                ImGuiWindow* dockHostLookup = ImGui::FindWindowByName("##MainDockHost");
                const ImGuiID lookupSimDockId = dockHostLookup
                    ? dockHostLookup->GetID(currentState == AppState::Editor ? "EditorDockSpace" : "SimulationDockSpace")
                    : 0;

                // Показати / сховати панель
                for (const auto& desc : COLLAPSIBLE_PANELS) {
                    if (desc.mode != currentState) continue;
                    const bool isCollapsed = session.sideTabs.isCollapsedOrFlyout(desc.id);
                    const bool shownInUi = panelVisibleFlag(desc.id, session) && !isCollapsed;
                    if (ImGui::MenuItem(desc.displayTitle, isCollapsed ? "side tab" : nullptr, shownInUi)) {
                        togglePanelShown(desc.id, session);
                    }
                }
                if (ImGui::MenuItem("Panels Pie Menu", actionKeyText(Action::PanelsPie).c_str(), false, currentState != AppState::Experiments)) {
                    pieOpenRequest = pieDefFor(Action::PanelsPie, pieModeOf(currentState));
                }
                HelpUi::itemTip("Panels Pie Menu",
                                "The panels of this mode around the cursor: a hidden panel opens, an open one hides. "
                                "Hold the key, move the mouse towards a panel and release the key.",
                                { Action::PanelsPie });
                if (ImGui::BeginMenu("Collapse to side")) {
                    for (const auto& desc : COLLAPSIBLE_PANELS) {
                        if (desc.mode != currentState) continue;
                        const size_t idx = SideTabManager::indexOf(desc.id);
                        const bool isCollapsed = session.sideTabs.isCollapsedOrFlyout(desc.id);

                        // Згорнути можна лише панель, пристиковану збоку від карти
                        CollapseAvailability avail = CollapseAvailability::NotSideDocked;
                        if (!isCollapsed && panelVisibleFlag(desc.id, session) && lookupSimDockId != 0) {
                            PanelEdgeSide side = PanelEdgeSide::Left;
                            avail = collapseAvailabilityForNode(
                                findDockedPanelNodeInRoot(desc.windowName, lookupSimDockId), centralViewportRect, side);
                        }
                        const bool canToggle = isCollapsed || (avail == CollapseAvailability::Allowed);
                        const char* hint = nullptr;
                        if (!isCollapsed && avail == CollapseAvailability::NotSideDocked) {
                            hint = "only side-docked panels";
                        }
                        if (ImGui::MenuItem(desc.displayTitle, hint, isCollapsed, canToggle)) {
                            if (isCollapsed) {
                                pendingRestoreRequest[idx] = true;
                            } else {
                                pendingCollapseRequest[idx] = true;
                            }
                        }
                    }
                    ImGui::EndMenu();
                }
            }
            ImGui::EndMenu();
        }

        if (ImGui::BeginMenu("Help")) {
            ImGui::MenuItem("Controls Cheat Sheet", nullptr, &showControlsWindow);
            if (ImGui::MenuItem("Command Palette...", actionKeyText(Action::CommandPalette).c_str())) {
                paletteOpenRequest = true;
            }
            HelpUi::itemTip(nullptr, nullptr, { Action::CommandPalette });
            ImGui::EndMenu();
        }

        // Правий кут рядка меню: FPS та час кадру, мс
        if (session.showFpsOverlay) {
            float fps = ImGui::GetIO().Framerate;
            float frameMs = (fps > 0.01f) ? (1000.0f / fps) : (ImGui::GetIO().DeltaTime * 1000.0f);
            char fpsText[64];
            std::snprintf(fpsText, sizeof(fpsText), "%.0f FPS \xC2\xB7 %.1f ms", fps, frameMs);
            float textW = ImGui::CalcTextSize(fpsText).x;
            float rightX = ImGui::GetWindowWidth() - textW - 14.0f;
            if (rightX > ImGui::GetCursorPosX() + 12.0f) {
                ImGui::SameLine(rightX);
                ImGui::TextColored(UiTheme::ColorLight, "%s", fpsText);
            }
        }

        ImGui::EndDisabled();
        ImGui::EndMainMenuBar();
    }

    // === Палітра команд: може відкрити іншу карту, тому сцену беремо знову ===
    renderCommandPalette(window, sceneOwner, editor, stepper, camera, session, currentState, screenW, menuBarHeight);
    // === Pie-меню ===
    renderPieMenu(window, sceneOwner, editor, stepper, camera, session, currentState, menuBarHeight, screenH - STATUS_BAR_HEIGHT);
    scene = sceneOwner.get();

    // === MODE TABS BAR ===
    const AppState prevStateBeforeTabs = currentState;
    if (showUi || currentState == AppState::Experiments) {
        renderModeTabsBar(scene, stepper, session, currentState, menuBarHeight, screenW);
    }

    // === Сторінка Experiments: карта й панелі не малюються ===
    if (currentState == AppState::Experiments) {
        session.sideTabs.closeFlyout();
        activeResizingFlyoutIdx = -1;
        const float pageTop = menuBarHeight + MODE_BAR_HEIGHT;
        const float pageH = std::max(48.0f, screenH - STATUS_BAR_HEIGHT - pageTop);
        // ImGui: вузли стикування обох режимів лишаються живими, розкладка не міняється
        ImGui::SetNextWindowPos(ImVec2(0.0f, pageTop), ImGuiCond_Always);
        ImGui::SetNextWindowSize(ImVec2(screenW, pageH), ImGuiCond_Always);
        ImGui::Begin("##MainDockHost", nullptr,
                     ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoNavFocus |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMouseInputs);
        ImGui::DockSpace(ImGui::GetID("SimulationDockSpace"), ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);
        ImGui::DockSpace(ImGui::GetID("EditorDockSpace"), ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);
        ImGui::End();

        // розділи сторінки зберігаються так само, як розділи панелей
        const SectionStore pageGroupsBefore = session.sectionGroups;
        const float sideWidthBefore = session.experimentsSideWidth;
        experimentsPage.render(Rect2D{ 0.0f, pageTop, screenW, pageH }, window, scene, session, *this);
        if (!(pageGroupsBefore == session.sectionGroups) || sideWidthBefore != session.experimentsSideWidth) {
            saveSessionSettings(scene, editor, camera, session);
        }
        renderPopups(window, sceneOwner, editor, stepper, camera, session);
        renderControlsHelpWindow();
        if (showImGuiDebugger) {
            ImGui::ShowMetricsWindow(&showImGuiDebugger);
        }
        experimentsPage.renderStatusLine(screenW, screenH, STATUS_BAR_HEIGHT, session, *this);
        return;
    }
    if (currentState != prevStateBeforeTabs) {
        autoCollapseGraceFrames = 8;
        wasDraggingDockSplitter = false;
    }

    // === EDGE BARS + DOCKSPACE HOST (смуги лежать поза DockHost) ===
    const float bottomBarHeight = showUi ? BOTTOM_BAR_HEIGHT : 0.0f;
    // Рядок меню видно і коли UI сховано, ховаються лише вкладки режимів
    const float dockTopY = menuBarHeight + (showUi ? MODE_BAR_HEIGHT : 0.0f);
    const float dockBottomY = std::max(dockTopY + 48.0f, screenH - STATUS_BAR_HEIGHT - bottomBarHeight);

    const bool draggingUiNow = isUserDraggingUiOrSplitter();

    // Відкладене згортання до розрахунку смуг: геометрія оновиться в цей же кадр
    if (!draggingUiNow) {
        if (ImGuiWindow* prevHostWin = ImGui::FindWindowByName("##MainDockHost")) {
            const ImGuiID prevSimDockId = prevHostWin->GetID(currentState == AppState::Editor ? "EditorDockSpace" : "SimulationDockSpace");
            const ImVec2 prevHostSz = prevHostWin->Size;
            for (const auto& desc : COLLAPSIBLE_PANELS) {
                if (desc.mode != currentState) continue;
                const size_t idx = SideTabManager::indexOf(desc.id);
                if (pendingCollapseRequest[idx]) {
                    pendingCollapseRequest[idx] = false;
                    executeCollapsePanel(desc.id, prevSimDockId, prevHostSz, scene, editor, camera, session);
                }
            }
        }
    }

    // Ширина крайової смуги: 26 px, якщо на цьому боці є згорнута панель
    float simLeftBarW = 0.0f;
    float simRightBarW = 0.0f;
    if (showUi && !(resetGuiPos && !draggingUiNow)) {
        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode != currentState || !session.sideTabs.isCollapsedOrFlyout(desc.id)) continue;
            const size_t idx = SideTabManager::indexOf(desc.id);
            if (!draggingUiNow && pendingRestoreRequest[idx]) continue;
            if (session.sideTabs.entry(desc.id).side == PanelEdgeSide::Right) {
                simRightBarW = SideTabManager::EDGE_BAR_THICKNESS;
            } else {
                simLeftBarW = SideTabManager::EDGE_BAR_THICKNESS;
            }
        }
    }

    // Смуги мають висоту області стиковки [dockTopY .. dockBottomY]
    const float reqLeftEdgeW = edgeBarWidthForMode(currentState, showUi, TOOL_STRIP_WIDTH, simLeftBarW);
    const WorkspaceEdgeLayout wsLayout = computeWorkspaceEdgeLayout(
        screenW, dockTopY, dockBottomY, reqLeftEdgeW, simRightBarW);

    const ImVec2 dockHostPos(wsLayout.dockHostRect.x, wsLayout.dockHostRect.y);
    const ImVec2 dockHostSize(wsLayout.dockHostRect.w, wsLayout.dockHostRect.h);

    const WorkspaceHorizontalSplit simDefaultSplit = computeEdgeBarAndDockHost(
        screenW, dockTopY, dockBottomY, edgeBarWidthForMode(AppState::Simulation, true, TOOL_STRIP_WIDTH, 0.0f));
    const WorkspaceHorizontalSplit editDefaultSplit = computeEdgeBarAndDockHost(
        screenW, dockTopY, dockBottomY, edgeBarWidthForMode(AppState::Editor, true, TOOL_STRIP_WIDTH, 0.0f));

    ImGuiID activeModeDockId = 0;
    bool splitterJustReleased = false;

    {
        ImGui::SetNextWindowPos(dockHostPos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(dockHostSize, ImGuiCond_Always);

        ImGuiWindowFlags hostFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoCollapse |
                                     ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                                     ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoBringToFrontOnFocus |
                                     ImGuiWindowFlags_NoNavFocus | ImGuiWindowFlags_NoBackground |
                                     ImGuiWindowFlags_NoSavedSettings;
        if (!showUi) {
            hostFlags |= ImGuiWindowFlags_NoMouseInputs;
        }

        ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::Begin("##MainDockHost", nullptr, hostFlags);
        ImGui::PopStyleVar(3);

        ImGuiID simDockId = ImGui::GetID("SimulationDockSpace");
        ImGuiID editDockId = ImGui::GetID("EditorDockSpace");
        activeModeDockId = (currentState == AppState::Editor) ? editDockId : simDockId;

        const ImVec2 simDockPos(simDefaultSplit.dockHostRect.x, simDefaultSplit.dockHostRect.y);
        const ImVec2 simDockSize(simDefaultSplit.dockHostRect.w, simDefaultSplit.dockHostRect.h);
        const ImVec2 editDockPos(editDefaultSplit.dockHostRect.x, editDefaultSplit.dockHostRect.y);
        const ImVec2 editDockSize(editDefaultSplit.dockHostRect.w, editDefaultSplit.dockHostRect.h);

        // ImGui: DockBuilder* лише за явною подією і не під час перетягування вікна / сплітера
        if (!draggingUiNow) {
            if (resetGuiPos) {
                showUi = true;
                session.sideTabs.resetAllDocked();
                pendingCollapseRequest.fill(false);
                pendingRestoreRequest.fill(false);
                pendingFocusPanel.fill(false);
                activeResizingFlyoutIdx = -1;
                dockBackCheckPanel = -1;
                autoCollapseGraceFrames = 8;
                wasDraggingDockSplitter = false;
                buildDefaultSimulationLayout(simDockId, simDockPos, simDockSize);
                buildDefaultEditorLayout(editDockId, editDockPos, editDockSize);
                resetGuiPos = false;
                saveIniAfterReset = true;
            } else {
                // У старій розкладці немає панелей Telemetry / Compare algorithms:
                // один раз додаємо їх вкладками у вузол Log
                if (ImGui::DockBuilderGetNode(simDockId) != nullptr) {
                    const char* logName = SideTabManager::descriptor(CollapsiblePanelId::SimLog).windowName;
                    bool addedBottomTabs = false;
                    for (const CollapsiblePanelId newId : { CollapsiblePanelId::SimTelemetry, CollapsiblePanelId::SimCompare }) {
                        const char* newName = SideTabManager::descriptor(newId).windowName;
                        if (hasWindowKnownToImGui(newName) || !hasWindowKnownToImGui(logName)) continue;
                        ImGuiID targetId = 0;
                        if (ImGuiDockNode* logNode = findDockedPanelNodeInRoot(logName, simDockId)) {
                            targetId = logNode->ID;
                        } else {
                            // Log плаває або згорнутий убік -> відрізаємо смугу знизу
                            const float ratio = std::clamp(DEFAULT_LOG_PANEL_HEIGHT / std::max(300.0f, dockHostSize.y), 0.12f, 0.34f);
                            targetId = ImGui::DockBuilderSplitNode(simDockId, ImGuiDir_Down, ratio, nullptr, nullptr);
                        }
                        ImGui::DockBuilderDockWindow(newName, targetId);
                        // друга панель має потрапити в той самий вузол
                        logName = newName;
                        addedBottomTabs = true;
                    }
                    if (addedBottomTabs) {
                        ImGui::DockBuilderFinish(simDockId);
                        autoCollapseGraceFrames = 8;
                        saveIniAfterReset = true;
                        session.statusLog.info("Bottom panel: Telemetry and Compare algorithms tabs added next to Log");
                    }
                }

                // У старій розкладці вікно називалось Nav: один раз ставимо Route в його вузол
                // (або поруч із Robot), інакше скинулась би вся розкладка
                if (ImGui::DockBuilderGetNode(simDockId) != nullptr) {
                    const char* routeName = SideTabManager::descriptor(CollapsiblePanelId::SimNav).windowName;
                    if (!hasWindowKnownToImGui(routeName)) {
                        ImGuiID targetId = 0;
                        if (ImGuiWindowSettings* oldNav = ImGui::FindWindowSettingsByID(ImHashStr("Nav"))) {
                            if (oldNav->DockId != 0 && ImGui::DockBuilderGetNode(oldNav->DockId) != nullptr) targetId = oldNav->DockId;
                        }
                        if (targetId == 0) {
                            const char* robotName = SideTabManager::descriptor(CollapsiblePanelId::SimRobot).windowName;
                            if (ImGuiDockNode* robotNode = findDockedPanelNodeInRoot(robotName, simDockId)) targetId = robotNode->ID;
                        }
                        if (targetId != 0) {
                            ImGui::DockBuilderDockWindow(routeName, targetId);
                            ImGui::DockBuilderFinish(simDockId);
                            autoCollapseGraceFrames = 8;
                            saveIniAfterReset = true;
                            session.statusLog.info("Panel Nav is now Route; Planner and Autopilot moved to the Robot panel");
                        }
                    }
                }

                bool simTabsKnown = true;
                for (const auto& desc : COLLAPSIBLE_PANELS) {
                    if (desc.mode != AppState::Simulation) continue;
                    if (!hasWindowKnownToImGui(desc.windowName) && !session.sideTabs.isCollapsedOrFlyout(desc.id)) {
                        simTabsKnown = false;
                        break;
                    }
                }
                SidePanelEntry& simLogEntry = session.sideTabs.entry(CollapsiblePanelId::SimLog);
                if (ImGui::DockBuilderGetNode(simDockId) == nullptr || !simTabsKnown) {
                    buildDefaultSimulationLayout(simDockId, dockHostPos, dockHostSize);
                    autoCollapseGraceFrames = 8;
                    saveIniAfterReset = true;
                } else if (simLogEntry.needsBottomRedock) {
                    // Міграція settings.json: Log зі старої нижньої смуги стає панеллю знизу (~150 px)
                    const char* logWindowName = SideTabManager::descriptor(CollapsiblePanelId::SimLog).windowName;
                    if (ImGuiDockNode* oldLogNode = findDockedPanelNodeInRoot(logWindowName, simDockId)) {
                        // Старий вузол Log ще є: лише лікуємо стиснуту висоту
                        if (oldLogNode->SizeRef.y < 80.0f) {
                            ImGui::DockBuilderSetNodeSize(oldLogNode->ID,
                                ImVec2(std::max(200.0f, oldLogNode->SizeRef.x), DEFAULT_LOG_PANEL_HEIGHT));
                        }
                    } else {
                        // Вузла немає: відрізаємо смугу знизу і стикуємо Log туди
                        const float ratio = std::clamp(DEFAULT_LOG_PANEL_HEIGHT / std::max(300.0f, dockHostSize.y), 0.12f, 0.34f);
                        const ImGuiID bottomId = ImGui::DockBuilderSplitNode(simDockId, ImGuiDir_Down, ratio, nullptr, nullptr);
                        ImGui::DockBuilderDockWindow(logWindowName, bottomId);
                        ImGui::DockBuilderFinish(simDockId);
                    }
                    autoCollapseGraceFrames = 8;
                    saveIniAfterReset = true;
                    session.statusLog.info("Log is a normal bottom panel now (bottom edge bar removed)");
                }
                simLogEntry.needsBottomRedock = false;
                // У редакторі Log і так звичайна панель
                session.sideTabs.entry(CollapsiblePanelId::EditorLog).needsBottomRedock = false;
                if (ImGui::DockBuilderGetNode(editDockId) == nullptr ||
                    (!hasWindowKnownToImGui("Log###EditorLogPanel") &&
                     !session.sideTabs.isCollapsedOrFlyout(CollapsiblePanelId::EditorLog))) {
                    buildDefaultEditorLayout(editDockId, editDockPos, editDockSize);
                    autoCollapseGraceFrames = 8;
                    saveIniAfterReset = true;
                }

                // Відкладене повернення панелей із крайових вкладок (Dock back)
                for (const auto& desc : COLLAPSIBLE_PANELS) {
                    if (desc.mode != currentState) continue;
                    const size_t idx = SideTabManager::indexOf(desc.id);
                    if (pendingRestoreRequest[idx]) {
                        pendingRestoreRequest[idx] = false;
                        executeRestorePanelDocked(desc.id, activeModeDockId, dockHostSize, scene, editor, camera, session);
                    }
                }
            }
        }

        ImGuiDockNodeFlags activeDockFlags = ImGuiDockNodeFlags_PassthruCentralNode | ImGuiDockNodeFlags_NoDockingOverCentralNode;
        if (!showUi) {
            ImGui::DockSpace(simDockId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);
            ImGui::DockSpace(editDockId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);
            centralViewportRect = Rect2D{ dockHostPos.x, dockHostPos.y, dockHostSize.x, dockHostSize.y };
        } else if (currentState == AppState::Simulation) {
            ImGui::DockSpace(simDockId, ImVec2(0.0f, 0.0f), activeDockFlags);
            ImGui::DockSpace(editDockId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);

            ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(simDockId);
            if (central && central->Size.x > 1.0f && central->Size.y > 1.0f) {
                centralViewportRect = Rect2D{ central->Pos.x, central->Pos.y, central->Size.x, central->Size.y };
            } else {
                centralViewportRect = Rect2D{ dockHostPos.x, dockHostPos.y, dockHostSize.x, dockHostSize.y };
            }
        } else {
            ImGui::DockSpace(editDockId, ImVec2(0.0f, 0.0f), activeDockFlags);
            ImGui::DockSpace(simDockId, ImVec2(0.0f, 0.0f), ImGuiDockNodeFlags_KeepAliveOnly);

            ImGuiDockNode* central = ImGui::DockBuilderGetCentralNode(editDockId);
            if (central && central->Size.x > 1.0f && central->Size.y > 1.0f) {
                centralViewportRect = Rect2D{ central->Pos.x, central->Pos.y, central->Size.x, central->Size.y };
            } else {
                centralViewportRect = Rect2D{ dockHostPos.x, dockHostPos.y, dockHostSize.x, dockHostSize.y };
            }
        }

        if (showUi) {
            // Чи тягнеться сплітер активного режиму, і момент відпускання миші
            ImGuiContext* ctx = ImGui::GetCurrentContext();
            ImGuiDockNode* simRoot = ImGui::DockBuilderGetNode(activeModeDockId);
            const bool splitterDraggingNow =
                (ctx != nullptr && simRoot != nullptr && simRoot->HostWindow != nullptr &&
                 ctx->ActiveId != 0 && ctx->ActiveIdWindow == simRoot->HostWindow &&
                 ctx->MovingWindow == nullptr && !ctx->DragDropActive &&
                 (ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeEW ||
                  ImGui::GetMouseCursor() == ImGuiMouseCursor_ResizeNS) &&
                 ImGui::IsMouseDragging(ImGuiMouseButton_Left, 1.0f));

            if (splitterDraggingNow) {
                wasDraggingDockSplitter = true;
            } else if (!ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
                if (wasDraggingDockSplitter) {
                    splitterJustReleased = true;
                    wasDraggingDockSplitter = false;
                }
            }
        }

        ImGui::End();
    }

    if (autoCollapseGraceFrames > 0 && !ImGui::IsMouseDown(ImGuiMouseButton_Left)) {
        --autoCollapseGraceFrames;
    }

    // Одразу оновлюємо viewport камери: координати гізмо й статус-бару в цьому ж кадрі
    camera.setViewport(centralViewportRect);

    // === ПАНЕЛІ АКТИВНОГО РЕЖИМУ: крайові смуги, пристиковані / плаваючі панелі, flyout ===
    const bool editorPanelsMode = (currentState == AppState::Editor);
    if (showUi && scene && (!editorPanelsMode || editor)) {
        // Ліва смуга вкладок: у редакторі вона праворуч від смуги інструментів
        const Rect2D leftTabBarRect = editorPanelsMode
            ? splitEditorLeftBars(wsLayout.leftBarRect, simLeftBarW).tabBarRect
            : wsLayout.leftBarRect;
        renderEdgeBar(currentState, leftTabBarRect, PanelEdgeSide::Left, session);
        renderEdgeBar(currentState, wsLayout.rightBarRect, PanelEdgeSide::Right, session);

        // Підзаголовки панелей у порядку реєстру COLLAPSIBLE_PANELS
        static constexpr const char* kSimPanelSubtitles[SideTabManager::PANEL_COUNT] = {
            "Robot Profile: Motion, Planner, Autopilot",
            "Route & Waypoints",
            "Visual Layers",
            "Message History",
            "Plots & Run Metrics",
            "Algorithm Comparison Table",
            "Arena & Objects",
            "Object Properties",
            "Message History"
        };
        const CollapsiblePanelId modeLogId = editorPanelsMode ? CollapsiblePanelId::EditorLog : CollapsiblePanelId::SimLog;
        bool& focusLogFlag = editorPanelsMode ? focusEditorLogNextFrame : focusSimLogNextFrame;

        const bool canTrackIdleGeometry = !ImGui::IsMouseDown(ImGuiMouseButton_Left) &&
                                          !draggingUiNow &&
                                          !wasDraggingDockSplitter &&
                                          (autoCollapseGraceFrames == 0);
        // Вузли вужчі 80 px -> згорнути. Їх може бути кілька (панелі одна під одною)
        std::vector<ImGuiID> squeezedDockNodeIds;
        ImGuiDockNode* snapToMinNode = nullptr; // вузол 80..280 px -> повернути до 280 px
        // У спокої панель вужча за мінімум (зменшили вікно, згорнули сусідню панель)
        bool narrowSideNodeAtIdle = false;

        // Панелі над/під картою: одна дія з рядком на кадр
        ImGuiDockNode* rowActionNode = nullptr;
        float rowActionHeight = 0.0f;
        const char* rowActionMessage = nullptr;
        // Висота рядка вкладок: до неї стискається згорнута панель
        const float rowHeaderHeight = ImGui::GetFrameHeight() + 1.0f;

        for (const auto& desc : COLLAPSIBLE_PANELS) {
            if (desc.mode != currentState) continue;
            const size_t idx = SideTabManager::indexOf(desc.id);
            // Запити живуть один кадр
            bool rowToggleRequested = pendingRowToggle[idx];
            const bool rowRestoreRequested = pendingRowRestore[idx];
            pendingRowToggle[idx] = false;
            pendingRowRestore[idx] = false;
            bool& openFlag = panelVisibleFlag(desc.id, session);
            if (session.sideTabs.isCollapsedOrFlyout(desc.id) || !openFlag) {
                if (desc.id == modeLogId && !openFlag) {
                    focusLogFlag = false;
                }
                continue;
            }

            ImGui::SetNextWindowSize(
                (desc.id == modeLogId) ? ImVec2(520.0f, 220.0f) : ImVec2(340.0f, 480.0f),
                ImGuiCond_FirstUseEver);

            if (pendingFocusPanel[idx]) {
                ImGui::SetNextWindowCollapsed(false, ImGuiCond_Always);
                ImGui::SetNextWindowFocus();
                pendingFocusPanel[idx] = false;
            }

            char dynamicLogTitle[96];
            const char* beginTitle = desc.windowName;
            if (desc.id == modeLogId) {
                // ImGui: частина після ### - незмінний ідентифікатор вікна
                std::snprintf(dynamicLogTitle, sizeof(dynamicLogTitle), "Log (%zu)%s",
                              session.statusLog.entries().size(),
                              editorPanelsMode ? "###EditorLogPanel" : "###SimLogPanel");
                beginTitle = dynamicLogTitle;
            }

            const bool panelContentVisible = ImGui::Begin(beginTitle, &openFlag, ImGuiWindowFlags_None);
            // ImGui: одразу після Begin останній елемент - це вкладка пристикованого вікна
            const ImVec2 dockTabMin = ImGui::GetItemRectMin();
            const ImVec2 dockTabMax = ImGui::GetItemRectMax();
            if (panelContentVisible) {
                renderDockedPanelHeader(desc.id, kSimPanelSubtitles[idx], activeModeDockId);
                const bool scrollLogTop = (desc.id == modeLogId) && focusLogFlag;
                renderPanelBodyById(desc.id, scrollLogTop, scene, editor, stepper, camera, session);
                if (desc.id == modeLogId) {
                    focusLogFlag = false;
                }
            }
            ImGui::End();

            // Панелі збоку від карти: запам'ятовуємо ширину (лише в спокої)
            // і перевіряємо стискання в кадр відпускання миші
            if (ImGuiDockNode* node = findDockedPanelNodeInRoot(desc.windowName, activeModeDockId)) {
                PanelEdgeSide side = PanelEdgeSide::Left;
                if (node->IsVisible &&
                    collapseAvailabilityForNode(node, centralViewportRect, side) == CollapseAvailability::Allowed) {
                    const float liveWidth = node->Size.x;

                    // Подвійний клік по вкладці бічної панелі = Collapse to side.
                    // Миша має бути саме над вкладкою, а не над вікном поверх неї
                    ImGuiContext* hoverCtx = ImGui::GetCurrentContext();
                    if (!draggingUiNow && autoCollapseGraceFrames == 0 &&
                        ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
                        ImGui::IsMouseHoveringRect(dockTabMin, dockTabMax, false) &&
                        hoverCtx->HoveredWindow != nullptr && hoverCtx->HoveredWindow == node->HostWindow) {
                        pendingCollapseRequest[idx] = true;
                    }

                    if (canTrackIdleGeometry) {
                        StoredDockPlacement liveDock;
                        liveDock.dockNodeId = node->ID;
                        liveDock.splitDir = detectNodeSplitDir(node);
                        liveDock.splitRatio = std::clamp(liveWidth / std::max(360.0f, dockHostSize.x), 0.14f, 0.55f);
                        session.sideTabs.trackDockedGeometry(desc.id, true, false, side, liveWidth, liveDock);
                        if (liveWidth > 1.0f && liveWidth < SideTabManager::MIN_SIDE_SIZE - 1.0f) {
                            narrowSideNodeAtIdle = true;
                        }
                    }

                    if (splitterJustReleased && autoCollapseGraceFrames == 0) {
                        ImGuiWindow* win = ImGui::FindWindowByID(ImHashStr(desc.windowName));
                        const bool isAppearing = (win != nullptr && win->Appearing);
                        if (!isAppearing && dockHostSize.x >= 420.0f) {
                            const SideTabManager::SqueezeAction action = SideTabManager::squeezeActionOnRelease(liveWidth);
                            if (action == SideTabManager::SqueezeAction::Collapse) {
                                squeezedDockNodeIds.push_back(node->ID);
                            } else if (action == SideTabManager::SqueezeAction::SnapToMin) {
                                snapToMinNode = node;
                            }
                        }
                    }
                } else if (node->IsVisible &&
                           verticalDockOfNode(node, centralViewportRect) != VerticalDock::None) {
                    // Панель над або під картою: згортається на місці до рядка вкладок
                    ImGuiDockNode* row = dockRowOfNode(node);
                    if (row != nullptr) {
                        const float liveHeight = row->Size.y;
                        const bool minimized = SideTabManager::isRowMinimized(liveHeight);

                        // Подвійний клік по вкладці = згорнути / розгорнути
                        ImGuiContext* hoverCtx = ImGui::GetCurrentContext();
                        if (autoCollapseGraceFrames == 0 &&
                            ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left) &&
                            ImGui::IsMouseHoveringRect(dockTabMin, dockTabMax, false) &&
                            hoverCtx->HoveredWindow != nullptr && hoverCtx->HoveredWindow == node->HostWindow) {
                            rowToggleRequested = true;
                        }

                        if (!draggingUiNow && (rowToggleRequested || (rowRestoreRequested && minimized))) {
                            rowActionNode = node;
                            if (minimized) {
                                rowActionHeight = session.sideTabs.restoreRowHeight(desc.id, dockHostSize.y);
                                rowActionMessage = "Panel restored from header";
                            } else {
                                session.sideTabs.trackRowHeight(desc.id, liveHeight);
                                rowActionHeight = rowHeaderHeight;
                                rowActionMessage = "Panel minimized to header (double-click the tab to restore)";
                            }
                        } else if (canTrackIdleGeometry) {
                            // Висоту запам'ятовуємо лише в спокої і лише розгорнутої панелі
                            session.sideTabs.trackRowHeight(desc.id, liveHeight);
                        }

                        // Сплітер відпустили, а панель нижча за 80 px -> згорнути до заголовка
                        if (rowActionNode == nullptr && splitterJustReleased && autoCollapseGraceFrames == 0 &&
                            dockHostSize.y >= 300.0f &&
                            SideTabManager::shouldMinimizeRowOnRelease(liveHeight, rowHeaderHeight)) {
                            rowActionNode = node;
                            rowActionHeight = rowHeaderHeight;
                            rowActionMessage = "Panel minimized to header (double-click the tab to restore)";
                        }
                    }
                }
            }
        }

        // Згортання / розгортання рядка: явна подія, не щокадрова зміна
        if (rowActionNode != nullptr) {
            applyDockRowHeight(rowActionNode, rowActionHeight);
            autoCollapseGraceFrames = 8;
            saveIniAfterReset = true;
            session.statusLog.info(rowActionMessage);
        }

        // Автозгортання лише в кадр відпускання миші після сплітера
        if (!squeezedDockNodeIds.empty()) {
            // Спершу список панелей, потім згортання: воно перебудовує дерево стиковки
            // і вузли отримують інші номери
            std::vector<CollapsiblePanelId> panelsToCollapse;
            for (const auto& desc : COLLAPSIBLE_PANELS) {
                if (desc.mode != currentState || session.sideTabs.isCollapsedOrFlyout(desc.id)) continue;
                if (ImGuiDockNode* node = findDockedPanelNodeInRoot(desc.windowName, activeModeDockId)) {
                    if (std::find(squeezedDockNodeIds.begin(), squeezedDockNodeIds.end(), node->ID) != squeezedDockNodeIds.end()) {
                        panelsToCollapse.push_back(desc.id);
                    }
                }
            }
            int collapsedCount = 0;
            for (CollapsiblePanelId id : panelsToCollapse) {
                executeCollapsePanel(id, activeModeDockId, dockHostSize, scene, editor, camera, session);
                ++collapsedCount;
            }
            if (collapsedCount > 0) {
                session.statusLog.info(collapsedCount == 1
                    ? "Panel auto-collapsed to side"
                    : "Panels auto-collapsed to side");
            }
        }

        // Панель відпустили вужчою за 280 px -> повертаємо мінімум (ширину віддає карта).
        // У спокої те саме, але одна спроба на кожну ширину області стиковки
        const bool snapOnRelease = (snapToMinNode != nullptr);
        const bool snapAtIdle = narrowSideNodeAtIdle && rowActionNode == nullptr && dockHostSize.x >= 420.0f &&
                                std::abs(dockHostSize.x - idleWidthFixTriedFor) > 0.5f;
        if (!narrowSideNodeAtIdle) idleWidthFixTriedFor = -1.0f;
        if ((snapOnRelease || snapAtIdle) && squeezedDockNodeIds.empty()) {
            if (snapAtIdle) idleWidthFixTriedFor = dockHostSize.x;
            ImGuiDockNode* rootNode = ImGui::DockBuilderGetNode(activeModeDockId);
            if (rootNode != nullptr && enforceDockMinWidths(rootNode, rootNode->Size.x)) {
                autoCollapseGraceFrames = 8;
                saveIniAfterReset = true;
                session.statusLog.info("Side panel width restored to the 280 px minimum");
            }
        }

        // Після Dock back: перевірка ширини та рядок у Log
        verifyDockBackWidth(activeModeDockId, draggingUiNow, session);

        // Flyout поверх карти: не міняє centralViewportRect і не рухає камеру
        renderFlyoutOverlay(currentState, wsLayout, anyPopupOpenBefore, scene, editor, stepper, camera, session);
    }

    // === MAP EDITOR ===
    if (currentState == AppState::Editor && editor && scene) {
        // Інструмент змінили: інструменти створення знімають вибір.
        // Rectangle і Circle - один Create з різним spawnObjectType, тому він у ключі
        {
            const int toolKey = static_cast<int>(editor->currentTool) * 10 + editor->spawnObjectType;
            if (lastEditorToolKey >= 0 && toolKey != lastEditorToolKey) {
                if (editor->currentTool == EditorTool::Create || editor->currentTool == EditorTool::PlaceWaypoint) {
                    editor->clearSelection();
                    scene->mission.selectedIndex = -1;
                } else if (editor->currentTool == EditorTool::PlaceSpawn && scene->getRobot()) {
                    editor->selectSpawn(); // Inspector показує точку спавну
                    scene->mission.selectedIndex = -1;
                }
            }
            lastEditorToolKey = toolKey;
        }
        Environment* env = scene->getEnvironmentPointer();
        Robot* robot = scene->getRobot();
        const auto& obstacles = env->getObstacles();
        Entity* currentSelected = editor->getSelectedEntity();
        scene->spawnHighlighted = editor->isSpawnSelected(); // вибраний спавн товщою лінією
        // Esc знімає вибір лише після Move to, меню і flyout (стан до їхньої обробки)
        const bool escapeFree = !movePick.active && !anyPopupOpenBefore
                             && session.sideTabs.activeFlyoutIndex(AppState::Editor) < 0;
        updateEditorHistory(scene, editor, session);         // Undo / Redo
        currentSelected = editor->getSelectedEntity();       // після Undo перешкоди - нові об'єкти
        const bool movePickWasActive = movePick.active;      // у режимі Move to... права кнопка = скасувати
        updateMovePick(scene, camera, session);
        updateSelectionPile(scene, editor);                  // клацання по вибраному: об'єкти під курсором
        updateEditorContextMenu(scene, editor, camera, session, !movePickWasActive);
        updateEditorAddMenu(scene, editor, camera, session);
        currentSelected = editor->getSelectedEntity();       // меню вище могли змінити вибір
        // вибрано щось одне: об'єкт, спавн або точку маршруту
        if (currentSelected || editor->isSpawnSelected()) scene->mission.selectedIndex = -1;
        const bool waypointSelected = scene->mission.validIndex(scene->mission.selectedIndex);
        statusEditorHasSelection = waypointSelected || currentSelected || editor->isSpawnSelected();
        if (!ImGui::GetIO().WantTextInput && waypointSelected) {
            if (ActionInput::uiPressed(Action::EditorDelete, true)) {
                session.statusLog.info("Waypoint #" + std::to_string(scene->mission.selectedIndex + 1) + " deleted");
                scene->removeWaypoint(scene->mission.selectedIndex);
            } else if (escapeFree && ActionInput::uiPressed(Action::EditorDeselect)) {
                scene->mission.selectedIndex = -1;
            }
        }

        // ОБРОБКА КЛАВІШІ ESC (DESELECT)
        if (!ImGui::GetIO().WantTextInput && escapeFree && ActionInput::uiPressed(Action::EditorDeselect)
            && (currentSelected || editor->isSpawnSelected())) {
            editor->clearSelection();
            currentSelected = nullptr;
        }
        // CTRL+D: копія вибраної перешкоди поруч, копія стає вибраною
        if (!ImGui::GetIO().WantTextInput && ActionInput::uiPressed(Action::EditorDuplicate)
            && currentSelected && currentSelected != robot && currentSelected != env) {
            if (Obstacle* copy = editor->duplicateObstacle(scene, static_cast<Obstacle*>(currentSelected))) {
                editor->setSelectedEntity(copy);
                currentSelected = copy;
                session.mapDirty = true;
                session.statusLog.info("Obstacle duplicated");
            }
        }
        // Delete на точці спавну: її не можна видалити
        if (!ImGui::GetIO().WantTextInput && ActionInput::uiPressed(Action::EditorDelete, true) && editor->isSpawnSelected()) {
            // рядок спавну у списку Objects блимає червоним
            flashTimer = 0.4f;
            flashTarget = nullptr;
            flashSpawn = true;
            session.statusLog.warning("Cannot delete the spawn point");
        }

        // ОБРОБКА ГАРЯЧОЇ КЛАВІШІ DELETE
        if (!ImGui::GetIO().WantTextInput && ActionInput::uiPressed(Action::EditorDelete, true) && currentSelected) {
            if (currentSelected == robot || currentSelected == env) {
                flashTimer = 0.4f;
                flashTarget = currentSelected;
                flashSpawn = false;
                session.statusLog.warning("Cannot delete Arena or Robot");
            } else {
                Renderer::getInstance()->freeEntityMesh(currentSelected);
                env->removeObstacle(static_cast<Obstacle*>(currentSelected));
                editor->setSelectedEntity(nullptr);
                currentSelected = nullptr;
                scene->requestGridClear = true;
                session.mapDirty = true;
                session.statusLog.info("Obstacle deleted");
            }
        }

        // КЛАВІШІ ІНСТРУМЕНТІВ: V Select, R Rectangle, O Circle, S Spawn, W Waypoint
        // (Ctrl перевіряє сам uiPressed)
        if (!ImGui::GetIO().WantTextInput) {
            if (ActionInput::uiPressed(Action::ToolSelect)) {
                editor->currentTool = EditorTool::Select;
            } else if (ActionInput::uiPressed(Action::ToolRectangle)) {
                editor->currentTool = EditorTool::Create;
                editor->spawnObjectType = 1;
            } else if (ActionInput::uiPressed(Action::ToolCircle)) {
                editor->currentTool = EditorTool::Create;
                editor->spawnObjectType = 0;
            } else if (ActionInput::uiPressed(Action::ToolSpawn)) {
                editor->currentTool = EditorTool::PlaceSpawn;
            } else if (ActionInput::uiPressed(Action::ToolWaypoint)) {
                editor->currentTool = EditorTool::PlaceWaypoint;
            }
        }

        if (showUi) {
            // Смуга інструментів зліва (поза ##MainDockHost)
            renderEditorToolStrip(scene, editor, session,
                                  splitEditorLeftBars(wsLayout.leftBarRect, simLeftBarW).toolStripRect,
                                  flashTimer, flashTarget);
            currentSelected = editor->getSelectedEntity();

        }

        // === Gizmo (в межах центрального viewport карти) ===
        currentSelected = editor->getSelectedEntity();

        if (currentSelected != nullptr && centralViewportRect.w > 2.0f && centralViewportRect.h > 2.0f) {
            glm::vec2 minBounds(0.0f), maxBounds(0.0f);

            if (currentSelected->getBounds(minBounds, maxBounds)) {
                glm::vec2 screenMin = camera.worldToScreen(minBounds);
                glm::vec2 screenMax = camera.worldToScreen(maxBounds);
                ImVec2 handlePos(screenMax.x, screenMax.y);

                const bool handleInViewport =
                    handlePos.x >= centralViewportRect.x && handlePos.x <= (centralViewportRect.x + centralViewportRect.w) &&
                    handlePos.y >= centralViewportRect.y && handlePos.y <= (centralViewportRect.y + centralViewportRect.h);

                static bool wasGizmoActive = false;
                bool canResizeGizmo = (currentSelected != robot) && (handleInViewport || wasGizmoActive);
                bool isOverHandle = false;
                bool isDraggingGizmo = false;

                if (canResizeGizmo) {
                    ImGui::SetNextWindowPos(ImVec2(handlePos.x - 6.0f, handlePos.y - 6.0f));
                    ImGui::SetNextWindowSize(ImVec2(12.0f, 12.0f));
                    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
                    ImGui::Begin("##GizmoHandleWin", NULL,
                        ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                        ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoBackground |
                        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                        ImGuiWindowFlags_NoBringToFrontOnFocus | ImGuiWindowFlags_NoDocking);

                    ImGui::InvisibleButton("##GizmoHandleBtn", ImVec2(12.0f, 12.0f));
                    isOverHandle = ImGui::IsItemHovered();
                    isDraggingGizmo = ImGui::IsItemActive();

                    ImGui::End();
                    ImGui::PopStyleVar();

                    if (isDraggingGizmo) {
                        ImVec2 mousePos = ImGui::GetMousePos();
                        glm::vec2 mouseWorld = camera.screenToWorld(glm::vec2(mousePos.x, mousePos.y));
                        currentSelected->resizeByGizmo(mouseWorld);
                        scene->requestGridClear = true;
                        session.mapDirty = true;

                        if (currentSelected->getBounds(minBounds, maxBounds)) {
                            screenMin = camera.worldToScreen(minBounds);
                            screenMax = camera.worldToScreen(maxBounds);
                            handlePos = ImVec2(screenMax.x, screenMax.y);
                        }
                    }
                }
                wasGizmoActive = isDraggingGizmo;

                ImDrawList* drawList = ImGui::GetBackgroundDrawList();
                ImVec2 vpMin(centralViewportRect.x, centralViewportRect.y);
                ImVec2 vpMax(centralViewportRect.x + centralViewportRect.w, centralViewportRect.y + centralViewportRect.h);
                drawList->PushClipRect(vpMin, vpMax, true);

                ImU32 blueAccent = IM_COL32(0, 120, 215, 255);
                ImU32 handleColor = IM_COL32(255, 255, 255, 255);

                if (isDraggingGizmo)   handleColor = IM_COL32(0, 100, 180, 255);
                else if (isOverHandle) handleColor = IM_COL32(0, 140, 240, 255);

                drawList->AddRect(ImVec2(screenMin.x, screenMin.y), ImVec2(screenMax.x, screenMax.y), blueAccent, 0.0f, 0, 1.5f);
                if (currentSelected != robot) {
                    drawList->AddRectFilled(ImVec2(handlePos.x - 4.0f, handlePos.y - 4.0f), ImVec2(handlePos.x + 4.0f, handlePos.y + 4.0f), handleColor);
                    drawList->AddRect(ImVec2(handlePos.x - 4.0f, handlePos.y - 4.0f), ImVec2(handlePos.x + 4.0f, handlePos.y + 4.0f), blueAccent, 0.0f, 0, 1.0f);
                }

                drawList->PopClipRect();
            }
        }
    }

    // Плеєр (Simulation) або смуга редактора (Map Editor)
    const float bottomBarY = screenH - STATUS_BAR_HEIGHT - BOTTOM_BAR_HEIGHT;
    if (showUi) {
        if (currentState == AppState::Simulation) {
            renderPlayerBar(sceneOwner.get(), stepper, session, screenW, bottomBarY);
        } else {
            renderEditorBar(sceneOwner.get(), editor, stepper, camera, session, currentState, screenW, bottomBarY);
        }
    }

    renderMapLabels(sceneOwner.get(), camera, currentState);
    renderSimulationHud(sceneOwner.get(), editor, stepper, camera, session, currentState);
    renderWaypointWindow(sceneOwner.get(), camera, session, currentState);
    renderPopups(window, sceneOwner, editor, stepper, camera, session);
    renderControlsHelpWindow();
    renderHudConfigWindow(sceneOwner.get(), editor, stepper, camera, session);
    renderDebugConfigWindow(sceneOwner.get());
    if (showImGuiDebugger) {
        ImGui::ShowMetricsWindow(&showImGuiDebugger);
    }
    renderStatusBar(sceneOwner.get(), stepper, camera, session, currentState, screenW, screenH);

    // панель закрили або відкрили знову -> одразу зберігаємо
    for (const auto& desc : COLLAPSIBLE_PANELS) {
        const size_t idx = SideTabManager::indexOf(desc.id);
        const bool openNow = session.sideTabs.entry(desc.id).open;
        if (openFlagsSnapshotValid && lastSavedOpenFlags[idx] != openNow) {
            saveIniAfterReset = true;
        }
        lastSavedOpenFlags[idx] = openNow;
    }
    openFlagsSnapshotValid = true;

    // Розкладку змінили або скинули: зберігаємо ini у settings.json
    if (ImGui::GetIO().WantSaveIniSettings || saveIniAfterReset) {
        size_t iniLen = 0;
        const char* iniData = ImGui::SaveIniSettingsToMemory(&iniLen);
        if (iniData && iniLen > 0) {
            session.dockLayoutIni.assign(iniData, iniLen);
        }
        ImGui::GetIO().WantSaveIniSettings = false;
        saveIniAfterReset = false;
        saveSessionSettings(sceneOwner.get(), editor, camera, session);
    }
}

// ---------- Маршрути як файли (routes/*.json) ----------

bool GuiManager::routeDirty(const Scene* scene, const SessionContext& session) const {
    // під час Replay маршрут користувача лежить у відкладеній сцені
    if (replay.active) scene = replay.userScene.get();
    if (!scene) return false;
    return !sameRouteContent(scene->currentRoute("", ""), session.savedRoute);
}

void GuiManager::newRouteNow(Scene* scene, SessionContext& session) {
    if (!scene) return;
    scene->clearMission();
    scene->mission.loop = false;
    scene->mission.autoOrder = false;
    session.currentRouteName.clear();
    session.savedRoute = RouteData{};
    editorHistoryResetRequest = true; // інший маршрут: історія Undo спочатку
    session.statusLog.info("New empty route");
}

bool GuiManager::openRouteNow(const std::string& stem, Scene* scene, SessionContext& session) {
    if (!scene) return false;
    const std::string relPath = "routes/" + stem + ".json";
    RouteData route;
    std::string err;
    if (!ConfigLoader::loadRoute(relPath, route, err)) {
        session.statusLog.error("Failed to open route '" + relPath + "': " + err);
        return false;
    }
    if (!scene->applyRoute(route, &err)) {
        // точка поза ареною: маршрут не відкривається
        session.statusLog.error("Route '" + stem + "' does not fit this map: " + err);
        return false;
    }
    session.currentRouteName = stem;
    session.savedRoute = scene->currentRoute("", "");
    editorHistoryResetRequest = true;
    const std::string mapName = displayFileName(session.currentMapPath);
    if (!route.mapFile.empty() && route.mapFile != mapName) {
        session.statusLog.warning("Route '" + stem + "' was made for map " + route.mapFile + ", the open map is " + mapName);
    } else {
        session.statusLog.success("Opened route: " + relPath + " (" + std::to_string(route.points.size()) + " waypoints)");
    }
    return true;
}

bool GuiManager::saveRouteNow(const std::string& stem, Scene* scene, SessionContext& session) {
    if (!scene || stem.empty()) return false;
    const std::string relPath = "routes/" + stem + ".json";
    const RouteData route = scene->currentRoute(stem, displayFileName(session.currentMapPath));
    std::string err;
    if (!ConfigLoader::saveRoute(relPath, route, &err)) {
        session.statusLog.error("Failed to save route '" + relPath + "': " + err);
        return false;
    }
    session.currentRouteName = stem;
    session.savedRoute = route;
    session.statusLog.success("Saved route: " + relPath);
    return true;
}

void GuiManager::requestNewRoute(Scene* scene, SessionContext& session) {
    if (routeDirty(scene, session)) {
        pendingRouteAction = PendingRouteAction::NewRoute;
        openUnsavedRoutePopupNextFrame = true;
    } else {
        newRouteNow(scene, session);
    }
}

void GuiManager::requestOpenRoute(const std::string& stem, Scene* scene, SessionContext& session) {
    if (routeDirty(scene, session)) {
        pendingRouteAction = PendingRouteAction::OpenRoute;
        pendingRouteStem = stem;
        openUnsavedRoutePopupNextFrame = true;
    } else {
        openRouteNow(stem, scene, session);
    }
}

void GuiManager::requestSaveRoute(Scene* scene, SessionContext& session) {
    if (session.currentRouteName.empty()) {
        openSaveRouteAsNextFrame = true;
    } else {
        saveRouteNow(session.currentRouteName, scene, session);
    }
}

// Список маршрутів: спершу для цієї карти, потім решта.
// Файли читаються лише коли список відкрито
void GuiManager::renderRouteOpenItems(Scene* scene, SessionContext& session, bool asMenuItems) {
    const std::string mapName = displayFileName(session.currentMapPath);
    std::vector<ConfigLoader::RouteFileInfo> routes = ConfigLoader::listRoutes();
    std::stable_sort(routes.begin(), routes.end(), [&](const ConfigLoader::RouteFileInfo& a, const ConfigLoader::RouteFileInfo& b) {
        return (a.mapFile == mapName) && (b.mapFile != mapName);
    });
    if (routes.empty()) {
        ImGui::TextDisabled("No route files in routes/ yet");
        return;
    }
    for (const auto& r : routes) {
        const bool otherMap = (r.mapFile != mapName);
        const bool isCur = (r.stem == session.currentRouteName);
        std::string label = r.stem;
        if (otherMap) label += "   (map: " + (r.mapFile.empty() ? std::string("?") : r.mapFile) + ")";
        if (otherMap) ImGui::PushStyleColor(ImGuiCol_Text, ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
        const bool clicked = asMenuItems ? ImGui::MenuItem(label.c_str(), nullptr, isCur)
                                         : ImGui::Selectable(label.c_str(), isCur);
        if (otherMap) ImGui::PopStyleColor();
        if (clicked) requestOpenRoute(r.stem, scene, session);
    }
}

void GuiManager::renderRouteFileControls(Scene* scene, SessionContext& session) {
    if (!scene) return;
    const bool dirty = routeDirty(scene, session);
    std::string preview = session.currentRouteName.empty() ? "(new route)" : session.currentRouteName;
    if (dirty) preview += " *";

    ImGui::AlignTextToFramePadding();
    ImGui::Text("Route:");
    ImGui::SameLine(72.0f);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##RouteFileCombo", preview.c_str())) {
        renderRouteOpenItems(scene, session, false);
        ImGui::EndCombo();
    }
    HelpUi::itemTip("Route File", "Route files (routes/*.json) hold the waypoints, their own settings, Loop and Shortest route. A route is saved apart from the map. '*' = unsaved changes.");

    const float thirdW = (ImGui::GetContentRegionAvail().x - 2.0f * ImGui::GetStyle().ItemSpacing.x) / 3.0f;
    ImGui::BeginDisabled(scene->mission.empty());
    if (ImGui::Button("Save##Route", ImVec2(thirdW, 24.0f))) requestSaveRoute(scene, session);
    ImGui::SameLine();
    if (ImGui::Button("Save as...##Route", ImVec2(thirdW, 24.0f))) openSaveRouteAsNextFrame = true;
    ImGui::EndDisabled();
    ImGui::SameLine();
    if (ImGui::Button("New##Route", ImVec2(thirdW, 24.0f))) requestNewRoute(scene, session);
    HelpUi::itemTip("New Route", "Start an empty route. The route file on disk is not touched.");
}
