// панелі режиму Simulation: Robot, Route, Layers, Telemetry, Compare algorithms, Log
#include "GuiManager.h"
#include "GuiManagerInternal.h"

using namespace GuiInternal;

void GuiManager::renderLogPanelBody(bool scrollToTop, SessionContext& session) {
    if (ImGui::SmallButton("Clear History")) {
        session.statusLog.clear();
    }
    ImGui::SameLine();
    ImGui::TextDisabled("(%zu entries)", session.statusLog.entries().size());
    ImGui::Separator();

    ImGui::BeginChild("##LogScrollRegion", ImVec2(0.0f, 0.0f), false);
    if (scrollToTop) {
        ImGui::SetScrollHereY(0.0f);
    }
    const auto& entries = session.statusLog.entries();
    if (entries.empty()) {
        ImGui::TextDisabled("No messages yet.");
    } else {
        for (int i = static_cast<int>(entries.size()) - 1; i >= 0; --i) {
            const auto& e = entries[i];
            ImGui::TextDisabled("[%s]", e.timeText.c_str());
            ImGui::SameLine();
            ImGui::TextColored(levelColor(e.level), "%s %s", levelPrefix(e.level), e.message.c_str());
        }
    }
    ImGui::EndChild();
}

void GuiManager::renderSimRobotTabBody(Scene* scene, MapEditor* editor, FixedStepper& stepper, const Camera2D& camera, SessionContext& session) {
    Robot* robot = scene ? scene->getRobot() : nullptr;
    if (!robot) {
        ImGui::TextDisabled("No robot in scene.");
        return;
    }

    // === ПРОФІЛЬ РОБОТА ===
    auto profiles = ConfigLoader::listAvailableProfiles();
    ImGui::AlignTextToFramePadding();
    ImGui::Text("Profile:");
    ImGui::SameLine(72.0f);
    ImGui::SetNextItemWidth(-1.0f);
    if (ImGui::BeginCombo("##RobotProfileCombo", session.currentProfileName.c_str())) {
        for (const auto& p : profiles) {
            bool isSel = (p == session.currentProfileName);
            if (ImGui::Selectable(p.c_str(), isSel)) {
                switchRobotProfile(p, scene, editor, camera, session);
            }
            if (isSel) ImGui::SetItemDefaultFocus();
        }
        ImGui::EndCombo();
    }

    const float halfBtnW = (ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ItemSpacing.x) * 0.5f;
    if (ImGui::Button("Save", ImVec2(halfBtnW, 24.0f))) {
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
    HelpUi::itemTip("Save Profile", ("Overwrite robots/" + session.currentProfileName + ".json with the current robot parameters.").c_str());
    ImGui::SameLine();
    if (ImGui::Button("Save as...", ImVec2(halfBtnW, 24.0f))) {
        openSaveProfileAsNextFrame = true;
    }

    ImGui::Spacing();

    // розділи вкладки: все, що зберігається у профілі робота
    const SectionUiOptions& ui = sectionUi;
    auto num = [](const char* before, float v, const char* after, int decimals = 0) {
        char buf[64];
        std::snprintf(buf, sizeof(buf), "%s%.*f%s", before, decimals, v, after);
        return std::string(buf);
    };
    // елемент зведення: ключ, короткий текст, чи показується за замовчуванням
    auto item = [](const char* key, const std::string& text, bool byDefault = true) {
        SectionSummaryItem s;
        s.key = key;
        s.text = text;
        s.byDefault = byDefault;
        return s;
    };
    Lidar& lidar = robot->getLidar();
    AutopilotParams& ap = scene->follower.params; // параметри PathFollower (профіль -> navigation)
    const char* costmapSources[] = { "Global Static Environment", "Live Lidar Scan" };
    const char* drawModes[] = { "Outline", "Fill", "FillAndOutline" };

    // довідка параметра: що це, що буде якщо більше / менше, примітка (одиниці)
    auto help = [](const char* what, const char* more = "", const char* less = "", const char* note = "") {
        HelpText h;
        h.what = what;
        h.more = more;
        h.less = less;
        h.note = note;
        SectionField::help(h);
    };

    SectionGroup sections("sim.robot", session.sectionGroups, ui, 0);

    // === MOTION ===
    sections.add("motion", "Motion", {
        item("max_speed", num("max ", robot->getVelocity(), " px/s")),
        item("accel", num("accel ", robot->motionParams.linearAccel, ""), false),
        item("brake", num("braking ", robot->motionParams.brakeDecel, ""), false),
        item("turn_rate", num("turn ", glm::degrees(robot->motionParams.maxAngularSpeed), " deg/s"), false),
        item("turn_accel", num("turn accel ", glm::degrees(robot->motionParams.angularAccel), ""), false),
        item("reverse", num("reverse ", robot->motionParams.reverseSpeedFactor, " x", 2), false) }, [&]() {
        help("The highest linear speed of the robot, for manual control and for the autopilot.",
             "shorter drive time, longer braking distance.", "slower, more exact driving.",
             "px/s. Cruise Speed of the autopilot is never above it.");
        float maxSpeed = robot->getVelocity();
        if (SectionField::sliderFloat("max_speed", "Max Speed", &maxSpeed, ROBOT_VELOCITY_MIN, ROBOT_VELOCITY_MAX, "%.0f px/s", ui)) {
            robot->setVelocity(maxSpeed);
        }
        help("How fast the robot gains speed.", "the robot reaches its speed sooner.", "smooth, slow starts.", "px/s^2");
        SectionField::sliderFloat("accel", "Accel", &robot->motionParams.linearAccel, MOTION_ACCEL_MIN, MOTION_ACCEL_MAX, "%.0f px/s^2", ui);
        help("How fast the robot loses speed when it brakes.",
             "shorter braking distance: the robot keeps its speed closer to corners and to the target.",
             "longer braking distance: the robot starts to brake earlier.", "px/s^2");
        SectionField::sliderFloat("brake", "Braking", &robot->motionParams.brakeDecel, MOTION_BRAKE_MIN, MOTION_BRAKE_MAX, "%.0f px/s^2", ui);
        help("The highest turning speed.", "faster turns in place and on bends.", "slow, wide turns.", "deg/s");
        float maxOmegaDeg = glm::degrees(robot->motionParams.maxAngularSpeed);
        if (SectionField::sliderFloat("turn_rate", "Turn Rate", &maxOmegaDeg, MOTION_TURN_RATE_MIN_DEG, MOTION_TURN_RATE_MAX_DEG, "%.0f deg/s", ui)) {
            robot->motionParams.maxAngularSpeed = glm::radians(maxOmegaDeg);
        }
        help("How fast the turning speed changes.", "the robot answers steering sooner.",
             "smooth, late turns: the robot leaves the path more on bends.", "deg/s^2");
        float angAccelDeg = glm::degrees(robot->motionParams.angularAccel);
        if (SectionField::sliderFloat("turn_accel", "Turn Accel", &angAccelDeg, MOTION_TURN_ACCEL_MIN_DEG, MOTION_TURN_ACCEL_MAX_DEG, "%.0f deg/s^2", ui)) {
            robot->motionParams.angularAccel = glm::radians(angAccelDeg);
        }
        help("Share of Max Speed used when the robot drives backwards.", "faster reverse.", "slower reverse.",
             "1.00 = the same speed as forwards.");
        SectionField::sliderFloat("reverse", "Reverse", &robot->motionParams.reverseSpeedFactor, 0.1f, 1.0f, "%.2f x", ui);
    });

    // === LIDAR (видимість і колір променів у вкладці Layers) ===
    sections.add("lidar", "Lidar", {
        item("rays", std::to_string(lidar.getRayCount()) + " rays"),
        item("range", num("", lidar.getMaxDistance(), " px")),
        item("fov", num("FOV ", glm::degrees(lidar.getFov()), " deg"), false) }, [&]() {
        help("Number of lidar rays inside the field of view.",
             "finer picture of the obstacles, more computation on every step.",
             "gaps between the rays: a thin obstacle can be missed.");
        int rayCount = lidar.getRayCount();
        if (SectionField::sliderInt("rays", "Ray Count", &rayCount, LIDAR_RAY_MIN, LIDAR_RAY_MAX, ui)) {
            lidar.setRayCount(rayCount);
        }
        help("How far a lidar ray reaches.", "obstacles are seen earlier.",
             "only near obstacles are seen: the Live Lidar map is filled close to the robot only.", "px");
        float maxDist = lidar.getMaxDistance();
        if (SectionField::sliderFloat("range", "Range", &maxDist, LIDAR_DIST_MIN, LIDAR_DIST_MAX, "%.0f px", ui)) {
            lidar.setMaxDistance(maxDist);
        }
        help("Angle covered by the rays, centred on the heading of the robot.",
             "the robot also sees to the sides and behind (360 = all around).", "the robot sees only ahead.", "deg");
        float fovDeg = glm::degrees(lidar.getFov());
        if (SectionField::sliderFloat("fov", "FOV", &fovDeg, glm::degrees(LIDAR_FOV_MIN), glm::degrees(LIDAR_FOV_MAX), "%.0f deg", ui)) {
            lidar.setFov(glm::radians(fovDeg));
        }
    }, false);

    // === BODY & LOOK ===
    sections.add("body", "Body & Look", {
        item("radius", num("radius ", robot->getRadius(), " px", 1)),
        item("draw_mode", drawModes[std::clamp(static_cast<int>(robot->style.mode), 0, 2)], false),
        item("line_width", num("line ", robot->style.lineWidth, "", 1), false) }, [&]() {
        help("Radius of the robot body: used for collisions and for the inflation of obstacles on the planner grid.",
             "the robot needs wider passages.", "the robot passes narrower gaps.", "px");
        float radius = robot->getRadius();
        if (SectionField::sliderFloat("radius", "Radius", &radius, ROBOT_RADIUS_MIN, ROBOT_RADIUS_MAX, "%.1f px", ui)) {
            robot->setRadius(radius);
            scene->requestGridClear = true;
        }
        int geomMode = static_cast<int>(robot->style.mode);
        if (SectionField::combo("draw_mode", "Mode", &geomMode, drawModes, 3, ui)) {
            robot->style.mode = static_cast<DrawMode>(geomMode);
        }
        SectionField::label("fill_color", "Fill", ui);
        SectionField::valueColor(&robot->style.fillColor.r);
        ImGui::ColorEdit4("##RobotFillColor", &robot->style.fillColor.r);
        SectionField::label("outline_color", "Outline", ui);
        SectionField::valueColor(&robot->style.outlineColor.r);
        ImGui::ColorEdit4("##RobotOutColor", &robot->style.outlineColor.r);
        // мітка напрямку: відрізок від центра до краю корпусу
        help("Line from the centre of the robot to its edge: shows where the robot is heading.", "", "", "Alpha 0 hides it.");
        SectionField::label("heading_color", "Heading Mark", ui);
        SectionField::valueColor(&robot->headingMarkColor.r);
        ImGui::ColorEdit4("##RobotHeadingColor", &robot->headingMarkColor.r);
        SectionField::sliderFloat("line_width", "Line Width", &robot->style.lineWidth, 1.0f, 5.0f, "%.1f", ui);
    }, false);

    // === PLANNER: джерело карти, алгоритм, сітка ===
    SectionExtras plannerExtras;
    plannerExtras.help.title = "Planner";
    plannerExtras.help.what = "Builds the grid of free and blocked cells and searches the path from the robot to the target on it.";
    plannerExtras.help.note = "Last plan: expanded cells = cells the algorithm took from its queue and processed; "
                              "turns = sum of the turning angles in all kinks of the path. "
                              "All algorithms side by side: bottom panel Compare algorithms.";
    sections.addEx("planner", "Planner", {
        item("map_source", scene->useLidarForPathfinding ? "Live Lidar" : "Static"),
        item("algorithm", pathAlgorithmName(scene->algorithm())),
        item("cell", num("cell ", scene->pathfindingCellSize, " px")),
        item("margin", num("margin ", scene->safetyMargin, " px"), false) }, [&]() {
        help("The map the planner uses.", "", "",
             "Static: all obstacles of the map are known from the start. "
             "Live Lidar: only what the lidar has seen so far; the path is planned again when new obstacles appear.");
        if (SectionField::combo("map_source", "Map Source", &scene->selectedCostmapSource, costmapSources, 2, ui)) {
            scene->useLidarForPathfinding = (scene->selectedCostmapSource == 1);
            scene->requestGridClear = true;
            scene->requestPathUpdate();
        }
        if (scene->useLidarForPathfinding) {
            if (ImGui::Button("Reset Lidar Map", ImVec2(-1.0f, 24.0f))) {
                scene->requestGridClear = true;
                scene->requestPathUpdate();
                session.statusLog.info("Live Lidar map cleared");
            }
        }

        // алгоритм пошуку шляху, зміна одразу перераховує шлях
        SectionField::label("algorithm", "Algorithm", ui);
        SectionField::value("%s", pathAlgorithmName(scene->algorithm()));
        if (ImGui::BeginCombo("##AlgorithmSelector", pathAlgorithmName(scene->algorithm()))) {
            for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
                const PathAlgorithm algo = static_cast<PathAlgorithm>(a);
                const bool selected = (algo == scene->algorithm());
                if (ImGui::Selectable(pathAlgorithmName(algo), selected) && !selected) {
                    scene->selectedAlgorithm = a;
                    scene->requestPathUpdate();
                    session.statusLog.info(std::string("Planner algorithm: ") + pathAlgorithmName(algo));
                }
                HelpUi::itemTip(pathAlgorithmName(algo), pathAlgorithmHint(algo));
                if (selected) ImGui::SetItemDefaultFocus();
            }
            ImGui::EndCombo();
        }
        HelpUi::itemTip(pathAlgorithmName(scene->algorithm()), pathAlgorithmHint(scene->algorithm()));

        // числа останнього планування
        {
            const PathStats& last = scene->lastPathStats;
            ImGui::PushTextWrapPos(0.0f);
            if (last.found) {
                ImGui::TextDisabled("Last plan: %.2f ms, %d cells expanded", last.timeMs, last.expanded);
                ImGui::TextDisabled("Path: %.0f px, %d points, turns %.0f deg", last.lengthPx, last.points, last.turnDeg);
            } else if (last.timeMs > 0.0) {
                ImGui::TextDisabled("Last plan: no path (%.2f ms, %d cells expanded)", last.timeMs, last.expanded);
            } else {
                ImGui::TextDisabled("Last plan: - (set a target in Autopilot mode)");
            }
            ImGui::PopTextWrapPos();
        }

        help("Size of one cell of the planner grid.",
             "fewer cells: faster search, but the path is coarser and narrow passages may close.",
             "finer path and narrow passages stay open, but the search processes more cells.", "px");
        if (SectionField::sliderFloat("cell", "Cell Size", &scene->pathfindingCellSize, 8.0f, 40.0f, "%.0f px", ui)) {
            scene->requestGridClear = true;
            scene->requestPathUpdate();
        }
        help("Safety margin: extra distance kept from obstacles and walls when the path is planned.",
             "safer paths; narrow passages may close.", "tighter gaps are passable, but the robot may touch corners.",
             "px. Inflation of obstacles = robot radius + margin.");
        if (SectionField::sliderFloat("margin", "Margin", &scene->safetyMargin, 0.0f, 30.0f, "%.0f px", ui)) {
            // сітку треба перебудувати з новим запасом, шлях перерахувати
            scene->requestGridClear = true;
            scene->requestPathUpdate();
        }
        // роздування перешкод у NavGrid::bake = радіус робота + запас безпеки
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("Inflation: %.1f px (radius %.1f + margin %.1f)",
                            robot->getRadius() + scene->safetyMargin, robot->getRadius(), scene->safetyMargin);
        ImGui::PopTextWrapPos();
    }, plannerExtras);

    // === AUTOPILOT: слідування за шляхом (PathFollower) ===
    sections.add("autopilot", "Autopilot", {
        item("look_ahead", num("look-ahead ", ap.lookAheadDistance, " px")),
        item("cruise", num("cruise ", ap.cruiseSpeed, " px/s")),
        item("tolerance", num("tolerance ", ap.arrivalTolerance, " px"), false),
        item("kink", num("kink ", ap.kinkSpeed, " px/s"), false),
        item("corner", num("corner ", ap.cornerSpeed, " px/s"), false),
        item("anti_osc", ap.antiOscillation ? "anti-osc on" : "anti-osc off", false) }, [&]() {
        if (ImGui::Checkbox("Enable Autonomous Mode", &scene->autonomousMode)) {
            if (!scene->autonomousMode) {
                scene->stopTask();
                robot->stopCommand();
            } else if (scene->targetPoint && scene->targetPoint->active) {
                scene->requestPathUpdate();
            }
        }

        help("Look-ahead distance: how far along the path the autopilot aims.",
             "smoother turns, but corners are cut: from about 100 px the robot can touch the walls of narrow passages.",
             "the robot follows the path more exactly and steers more sharply.", "px");
        SectionField::sliderFloat("look_ahead", "Look-ahead", &ap.lookAheadDistance, AUTOPILOT_LOOKAHEAD_MIN, AUTOPILOT_LOOKAHEAD_MAX, "%.0f px", ui);
        help("Speed on the straight parts of the path.", "shorter drive time.", "slower, calmer driving.",
             "px/s. Never higher than Max Speed of the robot (section Motion).");
        SectionField::sliderFloat("cruise", "Cruise Speed", &ap.cruiseSpeed, AUTOPILOT_CRUISE_MIN, AUTOPILOT_CRUISE_MAX, "%.0f px/s", ui);
        help("Arrival tolerance: inside this distance from the end of the path the robot stops steering and brakes to a stop.",
             "the robot stops farther from the point.", "the robot stops closer to the point.", "px");
        SectionField::sliderFloat("tolerance", "Tolerance", &ap.arrivalTolerance, AUTOPILOT_TOLERANCE_MIN, AUTOPILOT_TOLERANCE_MAX, "%.0f px", ui);
        help("Speed on a moderate bend of the path (20..60 deg): the robot slows down to it and rounds the bend without stopping.",
             "faster, but the robot is carried wide after the bend and can touch a wall.", "slower, more exact bends.",
             "px/s. Default 80 (measured: no contacts).");
        SectionField::sliderFloat("kink", "Kink Speed", &ap.kinkSpeed, AUTOPILOT_KINK_SPEED_MIN, AUTOPILOT_KINK_SPEED_MAX, "%.0f px/s", ui);
        help("Speed of the approach to a sharp corner (more than 60 deg): at the corner the robot stops and turns in place.",
             "later and harder braking before the corner.", "earlier, softer approach.", "px/s. Default 55.");
        SectionField::sliderFloat("corner", "Corner Speed", &ap.cornerSpeed, AUTOPILOT_CORNER_SPEED_MIN, AUTOPILOT_CORNER_SPEED_MAX, "%.0f px/s", ui);
        help("ON: the turn is slowed down before the needed heading, rotation in place has two thresholds "
             "(start 38 deg, finish 10 deg), look-ahead grows with speed.", "", "", "OFF: basic pure pursuit, for comparison.");
        SectionField::checkbox("anti_osc", "Anti-oscillation", &ap.antiOscillation, ui);
        if (ap.cruiseSpeed > robot->getVelocity()) {
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("Cruise is limited by Max Speed (%.0f px/s).", robot->getVelocity());
            ImGui::PopTextWrapPos();
        }
    });

    sections.render();

    ImGui::Separator();
    if (ImGui::Button("Reset to defaults", ImVec2(-1.0f, 25.0f))) {
        RobotProfile defProf;
        std::string err;
        if (ConfigLoader::loadRobotProfile("robots/default.json", defProf, err)) {
            ConfigLoader::applyRobotProfile(*scene, defProf);
            session.currentProfileName = "default";
            saveSessionSettings(scene, editor, camera, session);
            session.statusLog.info("Robot reset to 'default' profile");
        } else {
            ConfigLoader::resetToDefaults(scene, "settings_default.json", false);
            session.currentProfileName = "default";
            saveSessionSettings(scene, editor, camera, session);
            session.statusLog.info("Robot reset to defaults");
        }
    }
    HelpUi::itemTip("Reset to Defaults", "Restore the robot parameters from robots/default.json.");
}

void GuiManager::renderSimNavTabBody(Scene* scene, SessionContext& session) {
    if (!scene) {
        ImGui::TextDisabled("No active scene.");
        return;
    }

    // файл маршруту і перемикач Single target / Route
    renderRouteFileControls(scene, session);
    ImGui::Spacing();
    {
        int modeIndex = scene->routeMode ? 1 : 0;
        ImGui::AlignTextToFramePadding();
        ImGui::Text("Drive:");
        ImGui::SameLine(72.0f);
        bool modeChanged = ImGui::RadioButton("Single target", &modeIndex, 0);
        HelpUi::itemTip("Single Target", "GO drives to one target only. The route is kept but is read-only: its points are dimmed and cannot be moved or changed.", { Action::SetTarget, Action::PointAsTarget });
        ImGui::SameLine();
        ImGui::BeginDisabled(scene->mission.empty());
        modeChanged |= ImGui::RadioButton("Route", &modeIndex, 1);
        ImGui::EndDisabled();
        HelpUi::itemTip("Route", "GO drives through all waypoints of the route in order. Points are moved and changed only in this mode. Adding a waypoint switches here by itself.", { Action::AddWaypoint, Action::MovePoint });
        if (modeChanged && (modeIndex == 1) != scene->routeMode) {
            scene->setRouteMode(modeIndex == 1);
            session.statusLog.info(modeIndex == 1 ? "Route mode: GO drives through the waypoints"
                                                  : "Single target mode: GO drives to the target only");
        }
    }
    ImGui::Spacing();

    Mission& mission = scene->mission;
    // у режимі Single target маршрут лише для читання
    const bool routeReadOnly = !scene->routeMode && !mission.empty();
    const SectionUiOptions& ui = sectionUi;
    // елемент зведення: ключ і короткий текст
    auto item = [](const char* key, const std::string& text) {
        SectionSummaryItem s;
        s.key = key;
        s.text = text;
        return s;
    };
    const bool hasSelected = mission.validIndex(mission.selectedIndex);

    SectionGroup sections("sim.nav", session.sectionGroups, ui, 0);

    // === WAYPOINTS: ціль, стан маршруту, список точок ===
    std::string stateText;
    if (!mission.empty() && !routeReadOnly) {
        stateText = mission.finished ? "all visited" : "next #" + std::to_string(mission.currentIndex + 1);
    }
    // довідка розділу: клавіші й миша для точок маршруту
    SectionExtras waypointsExtras;
    waypointsExtras.help.title = "Waypoints";
    waypointsExtras.help.what = "The points of the route in the order of the list. In Route mode GO drives through all of them; "
                                "in Single target mode the route is read-only.";
    waypointsExtras.help.keys = HelpUi::actionHelp(nullptr, nullptr, {
        Action::SetTarget, Action::AddWaypoint, Action::MovePoint, Action::PointWindow,
        Action::ListSelectPoint, Action::ListDriveToPoint, Action::ListReorderPoint }).keys;
    waypointsExtras.help.note = "Select, Drive Here and Reorder work on the rows of the list, the others on the map.";
    sections.addEx("waypoints", "Waypoints", {
        item("count", mission.empty() ? "none" : std::to_string(mission.size()) + " points"),
        item("state", stateText) }, [&]() {
        if (scene->targetPoint && scene->targetPoint->active) {
            ImGui::Text("Target: (%.1f, %.1f)", scene->targetPoint->entityPos.x, scene->targetPoint->entityPos.y);
        } else {
            ImGui::TextDisabled("Target: not set");
        }

        // послідовність точок: стан і список
        if (mission.empty()) {
            // з чого почати
            ImGui::TextDisabled("No waypoints yet.");
            HelpUi::keyCaps({ "Shift", "RMB" });
            ImGui::SameLine(0.0f, 6.0f);
            ImGui::AlignTextToFramePadding();
            ImGui::TextDisabled("on the map adds one");
        } else {
            if (routeReadOnly) {
                ImGui::Text("Waypoints: %d (route is off)", mission.size());
                { ImGui::SameLine(0.0f, 6.0f); HelpText markHelp; markHelp.title = "Route Is Off"; markHelp.what = "Single target mode: click a waypoint to make it the target, or switch to Route to drive through all of them."; HelpUi::marker(markHelp); }
            } else if (mission.finished) {
                ImGui::Text("Waypoints: %d, all visited", mission.size());
            } else {
                ImGui::Text("Waypoints: %d, visited: %d, next: #%d", mission.size(), mission.visitedCount(),
                            mission.currentIndex + 1);
            }
            if (mission.loop && mission.completedLoops > 0) {
                ImGui::TextDisabled("Loops done: %d", mission.completedLoops);
            }

            // не більше 6 рядків, далі прокрутка
            // точку прибираємо після циклу, не під час малювання списку
            int removeIndex = -1;
            int driveIndex = -1;            // подвійний клік по рядку: їхати до точки зараз
            int singleGoalIndex = -1;       // Single target: клік по рядку робить точку ціллю
            int moveFrom = -1, moveTo = -1; // рядок перетягнули на місце іншого
            // порядок об'їзду показуємо лише в режимі Shortest route
            const float orderWidth = mission.autoOrder ? ImGui::CalcTextSize("00").x + ImGui::GetStyle().ItemSpacing.x : 0.0f;
            const ImVec4 orderColor(scene->waypointOrderColor.r, scene->waypointOrderColor.g, scene->waypointOrderColor.b, 1.0f);
            const float removeBtnWidth = ImGui::GetFrameHeight();
            const int visibleRows = std::min(mission.size(), 6);
            const float listHeight = visibleRows * ImGui::GetFrameHeightWithSpacing() + 2.0f * ImGui::GetStyle().WindowPadding.y;
            if (ImGui::BeginChild("##WaypointList", ImVec2(0.0f, listHeight), ImGuiChildFlags_Borders)) {
                for (int i = 0; i < mission.size(); ++i) {
                    const glm::vec2 p = mission.pointPos(i);
                    // Single target: рядки сірі, виділена лише точка з ціллю
                    const bool isSingleGoal = routeReadOnly && scene->targetPoint->active
                        && glm::distance(scene->targetPoint->entityPos, p) < 0.5f;
                    const bool visited = routeReadOnly ? !isSingleGoal : mission.isVisited(i);
                    const bool current = routeReadOnly ? isSingleGoal : (!visited && i == mission.currentIndex);
                    ImGui::PushID(i);
                    const float removeBtnX = ImGui::GetCursorPosX() + ImGui::GetContentRegionAvail().x - removeBtnWidth;
                    const float rowWidth = ImGui::GetContentRegionAvail().x - removeBtnWidth - ImGui::GetStyle().ItemSpacing.x
                                         - orderWidth;
                    char rowText[64];
                    // зірочка: точка має власні налаштування
                    std::snprintf(rowText, sizeof(rowText), "%d%s  (%.0f, %.0f)", i + 1,
                                  mission.hasOwnSettings(i) ? "*" : "", p.x, p.y);
                    // пройдені точки сірі, поточна виділена кольором
                    ImVec4 rowColor = ImGui::GetStyleColorVec4(ImGuiCol_Text);
                    if (visited)      rowColor = ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled);
                    else if (current) rowColor = UiTheme::ColorCorrect;
                    // Selectable на висоту кнопки X, за нього рядок можна тягнути
                    ImGui::PushStyleColor(ImGuiCol_Text, rowColor);
                    ImGui::PushStyleVar(ImGuiStyleVar_SelectableTextAlign, ImVec2(0.0f, 0.5f));
                    // клік вибирає точку (розділ Selected point)
                    if (ImGui::Selectable(rowText, i == mission.selectedIndex, ImGuiSelectableFlags_None,
                                          ImVec2(rowWidth, ImGui::GetFrameHeight()))) {
                        mission.selectedIndex = i;
                        if (routeReadOnly && !isSingleGoal) singleGoalIndex = i;
                    }
                    if (ImGui::IsItemHovered()) waypointListHoverFrame = ImGui::GetFrameCount(); // для підказок статус-бару
                    ImGui::PopStyleVar();
                    ImGui::PopStyleColor();
                    if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) {
                        driveIndex = i;
                    }
                    // перетягування рядка на інший міняє порядок у списку
                    if (!routeReadOnly && ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) {
                        ImGui::SetDragDropPayload("WAYPOINT_ROW", &i, sizeof(int));
                        ImGui::Text("Waypoint %d", i + 1);
                        ImGui::EndDragDropSource();
                    }
                    if (ImGui::BeginDragDropTarget()) {
                        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("WAYPOINT_ROW")) {
                            moveFrom = *static_cast<const int*>(payload->Data);
                            moveTo = i;
                        }
                        ImGui::EndDragDropTarget();
                    }
                    if (mission.autoOrder) {
                        // порядок об'їзду тим самим кольором, що й на карті
                        ImGui::SameLine(removeBtnX - orderWidth);
                        ImGui::AlignTextToFramePadding();
                        ImVec4 c = orderColor;
                        if (visited) c.w = 0.45f;
                        ImGui::TextColored(c, "%d", mission.orderPosition(i) + 1);
                        HelpUi::itemTip("Visit Order", "The number of this waypoint on the shortest route.");
                    }
                    ImGui::SameLine(removeBtnX);
                    ImGui::BeginDisabled(routeReadOnly);
                    if (ImGui::Button("X", ImVec2(removeBtnWidth, 0.0f))) {
                        removeIndex = i;
                    }
                    ImGui::EndDisabled();
                    HelpUi::itemTip("Remove Waypoint", routeReadOnly ? "Switch to Route to change the route."
                                                                      : "Remove this waypoint from the route.");
                    ImGui::PopID();
                }
            }
            ImGui::EndChild();
            if (singleGoalIndex >= 0 && driveIndex < 0) {
                scene->setSingleGoalToWaypoint(singleGoalIndex);
                session.statusLog.info("Target: waypoint #" + std::to_string(singleGoalIndex + 1));
            }
            if (removeIndex >= 0) {
                scene->removeWaypoint(removeIndex);
            } else if (moveFrom >= 0) {
                scene->reorderWaypoint(moveFrom, moveTo);
            } else if (driveIndex >= 0) {
                scene->driveToWaypoint(driveIndex);
                if (scene->autonomousMode) {
                    session.statusLog.info("Driving to waypoint #" + std::to_string(driveIndex + 1));
                } else {
                    session.statusLog.info("Waypoint #" + std::to_string(driveIndex + 1) + " is the current target (Manual mode)");
                }
            }
        }

        ImGui::BeginDisabled(routeReadOnly || mission.empty());
        if (ImGui::Button("Clear Waypoints", ImVec2(-1.0f, 0.0f))) {
            scene->clearMission();
            session.statusLog.info("Waypoints cleared");
        }
        ImGui::EndDisabled();
    }, waypointsExtras);

    // === SELECTED POINT: власні налаштування вибраної точки ===
    // розділ є завжди, без вибраної точки в ньому лише підказка
    const std::string selectedTitle = hasSelected ? "Selected point: #" + std::to_string(mission.selectedIndex + 1) : "Selected point";
    sections.add("selected", selectedTitle, {
        item("own", hasSelected && mission.hasOwnSettings(mission.selectedIndex) ? "own settings" : "") }, [&]() {
        if (!hasSelected) {
            ImGui::PushTextWrapPos(0.0f); // без перенесення буде горизонтальна прокрутка панелі
            ImGui::TextDisabled("No point selected. To see its own settings:");
            ImGui::PopTextWrapPos();
            HelpUi::keyTable("##SelectHints", {
                { { "Click" }, "a row of the list" },
                { { "Alt", "LMB" }, "a point on the map" },
            });
            return;
        }
        ImGui::BeginDisabled(routeReadOnly);
        renderWaypointSettings(scene, mission.selectedIndex, session, 0.0f);
        ImGui::EndDisabled();
    });

    // === ROUTE OPTIONS: Loop, Shortest route ===
    sections.add("options", "Route options", {
        item("loop", mission.loop ? "loop" : ""),
        item("shortest", mission.autoOrder ? "shortest route" : "") }, [&]() {
        ImGui::BeginDisabled(routeReadOnly); // Loop, Shortest route, Clear змінюють маршрут
        ImGui::Checkbox("Loop Mission", &scene->mission.loop);
        HelpUi::itemTip("Loop Mission", "After the last waypoint the robot drives to the first one again (needs two or more waypoints).");
        bool shortestRoute = scene->mission.autoOrder;
        if (ImGui::Checkbox("Shortest route (auto order)", &shortestRoute)) {
            scene->setShortestRoute(shortestRoute); // одразу перераховує порядок об'їзду
        }
        HelpUi::itemTip("Shortest Route", "The robot chooses the order of the waypoints itself: the shortest total route from its position, measured along the planned paths around obstacles. Exact for up to 8 waypoints, nearest-waypoint rule for more. The list is not changed: the second number of every waypoint (on the map and in the list) shows the visit order.");
        if (scene->mission.autoOrder) {
            // якщо список уже в порядку об'їзду, кнопка неактивна
            ImGui::BeginDisabled(scene->mission.orderMatchesList());
            if (ImGui::Button("Apply order to list", ImVec2(-1.0f, 0.0f))) {
                scene->applyRouteOrderToList();
                session.statusLog.info("Waypoint list sorted by the visit order");
            }
            ImGui::EndDisabled();
            HelpUi::itemTip("Apply Order to List", "Sort the list rows by the visit order (the second numbers). After that both numbers of every waypoint are the same.");
        }
        ImGui::EndDisabled(); // routeReadOnly
    });

    sections.render();
}

void GuiManager::renderSimLayersTabBody(Scene* scene, const MapEditor* editor, const Camera2D& camera, SessionContext& session) {
    if (!scene) {
        ImGui::TextDisabled("No active scene.");
        return;
    }
    Robot* robot = scene->getRobot();

    // довідка вкладки
    {
        HelpText help;
        help.title = "Layers";
        help.what = "Every row is one layer of the picture over the map.";
        help.note = "The order of the rows does not change the drawing order.";
        help.keys = {
            { { "Click" }, "the box: show or hide the layer" },
            { { "Click" }, "the row: open its settings" },
            { { "LMB", "drag" }, "the row: change the order of the list" },
        };
        ImGui::TextDisabled("Layers of the map");
        ImGui::SameLine();
        HelpUi::marker(help);
    }
    // довідка шару: значок (?) у заголовку рядка
    auto layerHelp = [](const char* title, const char* what, const char* note = "") {
        SectionExtras extras;
        extras.help.title = title;
        extras.help.what = what;
        extras.help.note = note;
        return extras;
    };

    // кожен шар - розділ з галочкою видимості в заголовку
    // порядок рядків на порядок малювання шарів не впливає
    const SectionUiOptions& ui = sectionUi;
    const bool hudShownBefore = session.showHud;
    SectionGroup layers("sim.layers", session.sectionGroups, ui, 0);

    // --- Карта ---
    layers.addToggle("grid", "Grid", &scene->showGrid, {}, [&]() {
        SectionField::label("grid_color", "Line Color", ui);
        SectionField::valueColor(&scene->gridLineColor.r);
        ImGui::ColorEdit4("##GridLineColor", &scene->gridLineColor.r, kLayerColorFlags);
    });
    layers.addToggle("blocked", "Blocked cells", &scene->showBlockedCells, {}, [&]() {
        SectionField::label("blocked_color", "Fill Color", ui);
        SectionField::valueColor(&scene->blockedCellColor.r);
        ImGui::ColorEdit4("##BlockedCellColor", &scene->blockedCellColor.r, kLayerColorFlags);
    });
    {
        // рядок без налаштувань, пояснення в підказці заголовка
        SectionExtras obstaclesExtras;
        obstaclesExtras.tooltip = "Hidden obstacles still block the robot and the lidar.\nTheir look is edited per obstacle in Map Editor.";
        layers.addToggle("obstacles", "Obstacles", &scene->showObstacles, {}, nullptr, obstaclesExtras);
    }

    // --- Лідар ---
    if (robot) {
        Lidar& lidar = robot->getLidar();
        layers.addToggle("lidar", "Lidar rays", &lidar.visible, {}, [&lidar, &ui]() {
            SectionField::label("lidar_color", "Ray Color", ui);
            SectionField::valueColor(&lidar.rayColor.r);
            ImGui::ColorEdit4("##LidarColor", &lidar.rayColor.r, kLayerColorFlags);
        });
    }
    // червона точка там, де робот торкнувся перешкоди чи стіни
    layers.addToggle("collision", "Collision point", &scene->showCollisionPoint, {}, nullptr);

    // --- Навігація ---
    if (scene->pathEntity) {
        layers.addToggle("path", "Planned path", &scene->showPlannedPath, {}, [&]() {
            SectionField::label("path_color", "Color", ui);
            SectionField::valueColor(&scene->pathEntity->style.outlineColor.r);
            ImGui::ColorEdit4("##PathColor", &scene->pathEntity->style.outlineColor.r, kLayerColorFlags);
            SectionField::label("path_style", "Style", ui);
            SectionField::valueOf(scene->pathEntity->renderType, "Line\0Dots\0Squares\0");
            ImGui::Combo("##PathRenderType", &scene->pathEntity->renderType, "Line\0Dots\0Squares\0");
            if (scene->pathEntity->renderType == 0) {
                SectionField::sliderFloat("path_width", "Line Width", &scene->pathEntity->style.lineWidth, 1.0f, 5.0f, "%.1f", ui);
            }
        });
    }
    if (scene->targetPoint) {
        layers.addToggle("target", "Target marker", &scene->showTargetMarker, {}, [&]() {
            SectionField::label("target_color", "Cross Color", ui);
            SectionField::valueColor(&scene->targetPoint->style.outlineColor.r);
            ImGui::ColorEdit4("##TargetCrossColor", &scene->targetPoint->style.outlineColor.r, kLayerColorFlags);
            SectionField::sliderFloat("target_width", "Line Width", &scene->targetPoint->style.lineWidth, 1.0f, 5.0f, "%.1f", ui);
        });
    }
    // точка спавну: куди робот стає після Reset Run
    layers.addToggle("spawn", "Spawn point", &scene->showSpawn, {}, [&]() {
        SectionField::label("spawn_color", "Color", ui);
        SectionField::valueColor(&scene->spawnColor.r);
        ImGui::ColorEdit4("##SpawnColor", &scene->spawnColor.r, kLayerColorFlags);
        const char* spawnLooks[] = { "Robot outline", "Dot" };
        scene->spawnStyle = (scene->spawnStyle == 1) ? 1 : 0;
        SectionField::combo("spawn_look", "Look", &scene->spawnStyle, spawnLooks, 2, ui);
    }, layerHelp("Spawn point", "Where the robot returns on R. The outline has the size of the robot, the tick shows the heading.",
                 "In the Map Editor the marker is always visible."));
    // точки маршруту: лінія, кружечки і номери
    layers.addToggle("waypoints", "Waypoints", &scene->showWaypoints, {}, [&]() {
        SectionField::label("waypoint_color", "Color", ui);
        SectionField::valueColor(&scene->waypointColor.r);
        ImGui::ColorEdit4("##WaypointColor", &scene->waypointColor.r, kLayerColorFlags);
        SectionField::label("waypoint_order_color", "Order Color", ui);
        SectionField::valueColor(&scene->waypointOrderColor.r);
        ImGui::ColorEdit4("##WaypointOrderColor", &scene->waypointOrderColor.r, kLayerColorFlags);
        HelpUi::itemTip("Order Color", "Colour of the second number: the visit order in the Shortest route mode.");
        SectionField::checkbox("waypoint_numbers", "Numbers", &scene->showWaypointNumbers, ui);
        HelpUi::itemTip("Numbers", "Number of every waypoint next to its marker (and its visit order in the Shortest route mode).");
    });
    // слід пройденого шляху
    if (scene->trailEntity) {
        layers.addToggle("trail", "Driven trail", &scene->showTrail, {}, [&]() {
            SectionField::label("trail_color", "Color", ui);
            SectionField::valueColor(&scene->trailEntity->style.outlineColor.r);
            ImGui::ColorEdit4("##TrailColor", &scene->trailEntity->style.outlineColor.r, kLayerColorFlags);
            SectionField::sliderFloat("trail_width", "Line Width", &scene->trailEntity->style.lineWidth, 1.0f, 5.0f, "%.1f", ui);
            ImGui::Checkbox("Clear on New Run", &scene->trailClearOnNewRun);
            HelpUi::itemTip("Clear on New Run", "A new run (GO after a new target or after the route is finished) starts the trail again. Off: the trail stays until Clear Trail or Reset Run.");
            if (ImGui::Button("Clear Trail", ImVec2(-1.0f, 0.0f))) {
                scene->clearTrail();
            }
        }, layerHelp("Driven trail", "The line the robot has really driven (manual control too).",
                     "Keeps the last 5000 points, one every 3 px. A jump of the robot starts the trail again."));
    }
    layers.addToggle("velocity", "Velocity vector", &scene->showVelocityVector, {}, nullptr);

    // шляхи всіх алгоритмів з останнього порівняння
    layers.addToggle("compared", "Compared paths", &scene->showComparedPaths, {}, [&]() {
        SectionField::sliderFloat("compared_width", "Line Width", &scene->comparedPathWidth, 1.0f, 5.0f, "%.1f", ui);
        for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
            const PathAlgorithm algo = static_cast<PathAlgorithm>(a);
            const glm::vec4 col = pathAlgorithmColor(algo);
            ImGui::ColorButton(pathAlgorithmId(algo), ImVec4(col.r, col.g, col.b, 1.0f),
                               ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(12.0f, 12.0f));
            ImGui::SameLine();
            ImGui::TextUnformatted(pathAlgorithmName(algo));
        }
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled(scene->comparison.valid ? "Paths of the last comparison are on the map."
                                                    : "Empty until Compare Algorithms is pressed (bottom panel Compare algorithms).");
        ImGui::PopTextWrapPos();
    });

    // --- HUD ---
    layers.addToggle("hud", "HUD", &session.showHud, {}, [&]() {
        if (ImGui::Checkbox("Hide HUD with UI", &session.hideHudWithUi)) {
            saveSessionSettings(scene, editor, camera, session);
        }
        HelpUi::itemTip("Hide HUD with UI", "The HUD disappears together with the panels. The same switch as View -> HUD.", { Action::ToggleInterface });
        // вміст і порядок HUD налаштовує окреме вікно
        if (ImGui::Button("Configure HUD...", ImVec2(-1.0f, 0.0f))) {
            showHudConfigWindow = true;
            focusHudConfigNextFrame = true;
        }
        HelpUi::itemTip("Configure HUD", "Choose what the HUD shows and in which order.");
    });

    // --- Debug: проміжні розрахунки на карті, галочка рядка вимикає всю групу ---
    layers.addToggle("debug", "Debug", &scene->debugLayers.enabled, {}, [&]() {
        // підгрупи (поки одна: розрахунки автопілота)
        SectionGroup debugGroups("sim.layers/debug", session.sectionGroups, ui, 1);
        SectionExtras autopilotExtras;
        autopilotExtras.help.title = "Autopilot calculations";
        autopilotExtras.help.what = "What the autopilot computes on every step, drawn on the map while it is driving.";
        autopilotExtras.help.keys = { { { "P" }, "pause: the last step stays on screen" } };
        debugGroups.addEx("autopilot", "Autopilot calculations", {}, [&]() {
            ImGui::BeginDisabled(!scene->debugLayers.enabled);
            // тут лише галочки, вигляд шарів в окремому вікні: у вузькій панелі не вміщається
            for (const DebugLayerRow& row : autopilotDebugRows(scene)) {
                ImGui::Checkbox(row.label, row.flag);
                HelpUi::itemTip(row.label, row.tooltip);
            }
            ImGui::EndDisabled();
            if (ImGui::Button("Configure Debug Layers...", ImVec2(-1.0f, 0.0f))) {
                showDebugConfigWindow = true;
                focusDebugConfigNextFrame = true;
            }
            HelpUi::itemTip("Configure Debug Layers", "Colour, line width and style, point size and labels of every debug layer.");
        }, autopilotExtras, false);
        debugGroups.render();
    });

    layers.render();

    // HUD показали / сховали -> одразу в settings.json
    if (session.showHud != hudShownBefore) {
        saveSessionSettings(scene, editor, camera, session);
    }
}

// Відкриває вкладку Compare algorithms у нижній панелі
void GuiManager::showSimComparePanel(SessionContext& session) {
    const CollapsiblePanelId id = CollapsiblePanelId::SimCompare;
    if (session.sideTabs.isCollapsed(id)) {
        session.sideTabs.openFlyout(id); // згорнута в бічну вкладку -> виїжджає поверх карти
    } else if (session.sideTabs.isDocked(id)) {
        session.sideTabs.entry(id).open = true;
        pendingFocusPanel[SideTabManager::indexOf(id)] = true;
        pendingRowRestore[SideTabManager::indexOf(id)] = true; // якщо нижня панель згорнута до заголовка
    }
}

namespace {
// Кольори ліній: фактичне значення яскраве, задане - тонка жовта
const ImU32 kPlotActualColor = IM_COL32(82, 255, 95, 255);

const ImU32 kPlotCommandColor = IM_COL32(255, 255, 128, 200);

// Графік Telemetry: задане і фактичне значення проти часу. PlotLines уміє лише один ряд
// scale: рад/с -> град/с, дії миші пишемо в action. true = курсор над графіком
bool drawTelemetryPlot(int plot, const PlotHistory& hist, const PlotHistory::Series& actual,
                       const PlotHistory::Series& commanded, float scale, float rangeMin, float rangeMax,
                       const ImVec2& size, TelemetryPlotView& view, TelemetryPlotAction& action, double& hoverTime) {
    ImDrawList* dl = ImGui::GetWindowDrawList();
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 p0 = ImGui::GetCursorScreenPos();
    const ImVec2 p1(p0.x + size.x, p0.y + size.y);
    // невидима кнопка: графік бере мишу, коліщатко не прокручує панель
    ImGui::InvisibleButton("##plot", size, ImGuiButtonFlags_MouseButtonLeft | ImGuiButtonFlags_MouseButtonMiddle);
    const bool hovered = ImGui::IsItemHovered();
    ImGui::SetItemKeyOwner(ImGuiKey_MouseWheelY);

    const size_t pi = static_cast<size_t>(plot);
    const double dt = static_cast<double>(PlotHistory::SAMPLE_INTERVAL);
    const double tEnd = view.viewEnd(hist.latestTime()); // правий край (з відступом, поки їдемо за даними)
    const double tStart = tEnd - view.span;
    const double tOldest = hist.count > 0 ? hist.timeAt(0) : 0.0;

    // зразки у видимій ділянці (+1 з кожного боку, щоб лінія доходила до країв)
    int iFirst = 0, iLast = -1;
    if (hist.count > 0) {
        iFirst = std::clamp(static_cast<int>(std::floor((tStart - tOldest) / dt)) - 1, 0, hist.count - 1);
        iLast = std::clamp(static_cast<int>(std::ceil((tEnd - tOldest) / dt)) + 1, 0, hist.count - 1);
    }

    // вертикальна вісь: межі робота, розширені видимими значеннями, поля 8 %
    float lo = rangeMin;
    float hi = rangeMax;
    for (int i = iFirst; i <= iLast; ++i) {
        const float a = hist.at(actual, i) * scale;
        const float c = hist.at(commanded, i) * scale;
        lo = std::min(lo, std::min(a, c));
        hi = std::max(hi, std::max(a, c));
    }
    if (hi - lo < 1e-3f) hi = lo + 1.0f;
    const float pad = (hi - lo) * 0.08f;
    view.baseY[pi] = AxisRange{ static_cast<double>(lo - pad), static_cast<double>(hi + pad) };
    const AxisRange yRange = view.yCustom[pi] ? view.y[pi] : view.baseY[pi];

    auto xOf = [&](double t) { return p0.x + static_cast<float>((t - tStart) / view.span) * size.x; };
    auto yOf = [&](double value) { return p1.y - static_cast<float>((value - yRange.lo) / yRange.span()) * size.y; };

    dl->AddRectFilled(p0, p1, ImGui::GetColorU32(ImGuiCol_FrameBg), 3.0f);
    dl->PushClipRect(p0, p1, true);

    // сітка: круглі поділки обох осей
    const float lineH = ImGui::GetTextLineHeight();
    const ImU32 gridCol = IM_COL32(255, 255, 255, 22);
    const ImU32 zeroCol = IM_COL32(255, 255, 255, 60);
    const ImU32 dimCol = ImGui::GetColorU32(ImGuiCol_TextDisabled);
    char text[96];
    int decimals = 0;
    for (double v : axisTickValues(yRange, std::clamp(static_cast<int>(size.y / 38.0f), 2, 8), &decimals)) {
        const float y = yOf(v);
        dl->AddLine(ImVec2(p0.x, y), ImVec2(p1.x, y), v == 0.0 ? zeroCol : gridCol);
        if (y - lineH * 0.5f < p0.y + 2.0f || y + lineH * 0.5f > p1.y - lineH - 2.0f) continue; // не налазити на край і на підписи часу
        std::snprintf(text, sizeof(text), "%.*f", decimals, v);
        dl->AddText(ImVec2(p0.x + 5.0f, y - lineH * 0.5f), dimCol, text);
    }
    for (double t : axisTickValues(AxisRange{ tStart, tEnd }, std::clamp(static_cast<int>(size.x / 110.0f), 2, 14), &decimals)) {
        const float x = xOf(t);
        dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), gridCol);
        std::snprintf(text, sizeof(text), "%.*f s", decimals, t);
        dl->AddText(ImVec2(x + 3.0f, p1.y - lineH - 2.0f), dimCol, text);
    }

    // ряди
    const int visible = iLast - iFirst + 1;
    std::vector<ImVec2> points(static_cast<size_t>(std::max(0, visible)));
    auto drawSeries = [&](const PlotHistory::Series& series, ImU32 color, float thickness) {
        if (visible < 2) return;
        for (int i = iFirst; i <= iLast; ++i) {
            points[static_cast<size_t>(i - iFirst)] = ImVec2(xOf(hist.timeAt(i)), yOf(hist.at(series, i) * scale));
        }
        dl->AddPolyline(points.data(), visible, color, ImDrawFlags_None, thickness);
    };
    drawSeries(commanded, kPlotCommandColor, 1.0f);
    drawSeries(actual, kPlotActualColor, 1.8f);

    // зразок під курсором: курсор не далі 12 px від лінії
    const ImVec2 mouse = io.MousePos;
    auto sampleAt = [&](double t) { return std::clamp(static_cast<int>(std::lround((t - tOldest) / dt)), 0, hist.count - 1); };
    bool ownHover = false;
    if (hovered && view.panningPlot < 0 && hist.count > 0) {
        const int i = sampleAt(tStart + static_cast<double>((mouse.x - p0.x) / size.x) * view.span);
        const float ya = yOf(hist.at(actual, i) * scale), yc = yOf(hist.at(commanded, i) * scale);
        if (std::min(std::abs(mouse.y - ya), std::abs(mouse.y - yc)) <= 12.0f) {
            ownHover = true;
            hoverTime = hist.timeAt(i);
            ImGui::BeginTooltip();
            ImGui::Text("t = %.2f s", hist.timeAt(i));
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kPlotActualColor), "actual: %.2f", hist.at(actual, i) * scale);
            ImGui::TextColored(ImGui::ColorConvertU32ToFloat4(kPlotCommandColor), "commanded: %.2f", hist.at(commanded, i) * scale);
            ImGui::EndTooltip();
        }
    }
    // позначка тієї самої миті: тут щойно знайдена, на другому графіку з минулого кадру
    const double markTime = ownHover ? hoverTime : view.hoverTime;
    if (markTime >= 0.0 && markTime >= tStart && markTime <= tEnd && hist.count > 0) {
        const int i = sampleAt(markTime);
        const float x = xOf(hist.timeAt(i));
        dl->AddLine(ImVec2(x, p0.y), ImVec2(x, p1.y), IM_COL32(255, 255, 255, 70));
        dl->AddCircleFilled(ImVec2(x, yOf(hist.at(commanded, i) * scale)), 3.5f, kPlotCommandColor);
        dl->AddCircleFilled(ImVec2(x, yOf(hist.at(actual, i) * scale)), 4.5f, kPlotActualColor);
        dl->AddCircle(ImVec2(x, yOf(hist.at(actual, i) * scale)), 6.5f, IM_COL32(255, 255, 255, 220), 0, 1.2f);
        if (!ownHover) {
            // курсор над іншим графіком: підказка ImGui одна, тому віконце малюємо самі
            // праворуч-нижче точки, якщо не вміщається - з іншого боку
            char lines[3][48];
            std::snprintf(lines[0], sizeof(lines[0]), "t = %.2f s", hist.timeAt(i));
            std::snprintf(lines[1], sizeof(lines[1]), "actual: %.2f", hist.at(actual, i) * scale);
            std::snprintf(lines[2], sizeof(lines[2]), "commanded: %.2f", hist.at(commanded, i) * scale);
            const ImU32 lineCols[3] = { ImGui::GetColorU32(ImGuiCol_Text), kPlotActualColor, kPlotCommandColor };
            float boxW = 0.0f;
            for (const auto& line : lines) boxW = std::max(boxW, ImGui::CalcTextSize(line).x);
            const ImVec2 boxSize(boxW + 16.0f, 3.0f * lineH + 12.0f);
            ImVec2 bp(x + 18.0f, yOf(hist.at(actual, i) * scale) + 18.0f);
            if (bp.x + boxSize.x > p1.x - 4.0f) bp.x = x - 18.0f - boxSize.x;
            if (bp.y + boxSize.y > p1.y - 4.0f) bp.y = yOf(hist.at(actual, i) * scale) - 18.0f - boxSize.y;
            bp.x = std::max(bp.x, p0.x + 4.0f);
            bp.y = std::max(bp.y, p0.y + 4.0f);
            dl->AddRectFilled(bp, ImVec2(bp.x + boxSize.x, bp.y + boxSize.y), ImGui::GetColorU32(ImGuiCol_PopupBg), 3.0f);
            dl->AddRect(bp, ImVec2(bp.x + boxSize.x, bp.y + boxSize.y), ImGui::GetColorU32(ImGuiCol_Border), 3.0f);
            for (int k = 0; k < 3; ++k) {
                dl->AddText(ImVec2(bp.x + 8.0f, bp.y + 6.0f + static_cast<float>(k) * lineH), lineCols[k], lines[k]);
            }
        }
    }

    // праворуч угорі: що змінено і як повернути
    if (view.changed()) {
        const char* note = view.follow ? "R: reset view" : "view stopped  -  F: latest, R: reset";
        dl->AddText(ImVec2(p1.x - 6.0f - ImGui::CalcTextSize(note).x, p0.y + 4.0f), dimCol, note);
    }

    dl->PopClipRect();
    dl->AddRect(p0, p1, ImGui::GetColorU32(ImGuiCol_Border), 3.0f);

    // дії лише запам'ятовуємо, панель застосує їх до обох графіків
    if (hovered) {
        if (io.MouseWheel != 0.0f) {
            const double factor = std::pow(0.85, static_cast<double>(io.MouseWheel));
            if (!io.KeyCtrl || io.KeyShift) { // без клавіш обидві осі, Shift - лише час
                action.zoomX *= factor;
                action.anchorX = static_cast<double>((mouse.x - p0.x) / size.x);
            }
            if (!io.KeyShift || io.KeyCtrl) { // Ctrl - лише вертикальна вісь
                action.zoomY *= factor;
                action.anchorY = static_cast<double>((p1.y - mouse.y) / size.y);
            }
        }
        if (ImGui::IsMouseClicked(ImGuiMouseButton_Middle)) view.panningPlot = plot;
        // подвійний клік = R: вигляд за замовчуванням
        if (ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) action.reset = true;
        if (!io.WantTextInput) {
            if (ActionInput::uiPressed(Action::PlotReset)) action.reset = true;
            if (ActionInput::uiPressed(Action::PlotFollow)) action.latest = true;
        }
    }
    if (view.panningPlot == plot) {
        if (!ImGui::IsMouseDown(ImGuiMouseButton_Middle)) {
            view.panningPlot = -1;
        } else {
            action.panX += static_cast<double>(io.MouseDelta.x / size.x);
            action.panY += static_cast<double>(-io.MouseDelta.y / size.y);
        }
    }
    return hovered;
}
} // namespace

// Вкладка Telemetry: графіки v(t), omega(t) і метрики заїзду, стовпчиком на всю ширину
void GuiManager::renderSimTelemetryPanelBody(Scene* scene, SessionContext& session) {
    if (!scene || !scene->getRobot()) {
        ImGui::TextDisabled("No active scene.");
        return;
    }
    const Robot& robot = *scene->getRobot();
    const PlotHistory& hist = scene->plotHistory;
    const RunMetrics& m = scene->runMetrics;

    session.telemetryLayout = sanitizeTelemetryLayout(session.telemetryLayout);
    TelemetryLayout& layout = session.telemetryLayout; // звідси лише висота графіків
    // порядок і сховані графіки - у сховищі розділів (ui.section_groups -> "sim.telemetry")
    const char* kGroupId = "sim.telemetry";
    const std::set<std::string> closedBlocks = session.sectionGroups.group(kGroupId).closed;
    auto blockHidden = [&closedBlocks](int block) { return closedBlocks.count(telemetryBlockKey(block)) > 0; };
    const ImGuiStyle& style = ImGui::GetStyle();
    ImGuiIO& io = ImGui::GetIO();
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const ImVec2 avail = ImGui::GetContentRegionAvail();
    const float headerH = ImGui::GetFrameHeight();
    const float splitterH = 7.0f;

    // висота графіків без власної: порівну решту панелі, але не менше 84 px (далі прокрутка)
    float taken = static_cast<float>(TELEMETRY_BLOCKS) * (headerH + style.ItemSpacing.y);
    int autoPlots = 0;
    for (int p = 0; p < TELEMETRY_PLOTS; ++p) {
        if (blockHidden(p)) continue;
        taken += splitterH + 2.0f * style.ItemSpacing.y;
        if (layout.plotHeight[static_cast<size_t>(p)] > 0.0f) taken += layout.plotHeight[static_cast<size_t>(p)];
        else ++autoPlots;
    }
    taken += telemetryMetricsHeight + style.ItemSpacing.y;
    const float autoHeight = std::clamp((avail.y - taken) / static_cast<float>(std::max(1, autoPlots)), 84.0f, TELEMETRY_PLOT_MAX_H);

    // межі шкал з профілю: від швидкості заднього ходу до максимальної, і +- Turn Rate
    const float vMax = robot.getVelocity();
    const float omegaMaxDeg = glm::degrees(robot.motionParams.maxAngularSpeed);

    // --- Метрики заїзду: таблиця назва / значення (у широкій панелі дві пари в рядку) ---
    auto drawMetrics = [&]() {
        struct MetricRow {
            const char* label;
            std::string value;
            const char* tooltip;
        };
        char buf[96];
        auto text = [&buf](const char* format, double a = 0.0, double b = 0.0, double c = 0.0) {
            std::snprintf(buf, sizeof(buf), format, a, b, c);
            return std::string(buf);
        };
        const bool hasRun = m.plans > 0 || m.taskTime > 0.0;
        const MetricRow rows[] = {
            { "Task time",
              formatSimClockText(m.taskTime) + (m.waitTime > 0.0 ? text("  (waited %.1f s)", m.waitTime) : std::string()),
              "Time the autopilot has been running the task.\nFreezes on STOP, goes on after GO; a new target or R starts from zero." },
            { "Average speed", text("%.1f px/s", m.averageSpeed()),
              "Driven distance / task time (waits at waypoints are not counted)" },
            { "Driven", text("%.0f px", m.drivenDistance),
              "Distance the robot has really driven in this run" },
            { "Planned", m.plannedLength > 1.0f ? text("%.0f px (driven %.0f %%)", m.plannedLength, m.drivenToPlannedPercent())
                                                : text("%.0f px", m.plannedLength),
              "Length of the planned route: the path to every goal of the run,\nmeasured when the goal was planned for the first time.\n"
              "In brackets: driven distance / planned length. 100 % = exactly the planned length.\n"
              "More: detours, back-offs, re-planning. Less: corners cut by the look-ahead." },
            { "Cross-track", m.crossTrackSamples > 0 ? text("RMS %.1f, max %.1f px", m.crossTrackRms(), m.crossTrackMax)
                                                     : std::string("-"),
              "Cross-track error: distance from the robot to the planned path.\nRMS = sqrt(mean of d^2) over all steps of the run; max = the largest value." },
            { "Planning", hasRun ? text("re-plans %.0f, last %.2f ms", m.replans(), m.lastPlanMs) : std::string("-"),
              "How many times the path was planned again during the run\n(Live Lidar found an obstacle, back-off after a contact, GO after STOP)\nand how long the last path search took" },
            { "Expanded cells", hasRun ? text("last %.0f, total %.0f", m.lastPlanExpanded, static_cast<double>(m.expandedTotal))
                                       : std::string("-"),
              "Cells the planner took from its queue and processed:\nin the last path search and in all searches of the run.\n"
              "Fewer cells = less work for the same path (the algorithm is chosen in Robot -> Planner)." },
            { "Collisions", text("%.0f", m.collisions),
              "How many times the robot touched an obstacle or a wall during the run" },
        };
        const int pairsPerRow = (avail.x >= 600.0f) ? 2 : 1;
        if (ImGui::BeginTable("##RunMetrics", pairsPerRow * 2, ImGuiTableFlags_SizingFixedFit | ImGuiTableFlags_NoSavedSettings,
                              ImVec2(0.0f, 0.0f))) {
            for (int p = 0; p < pairsPerRow; ++p) {
                ImGui::TableSetupColumn("Name", ImGuiTableColumnFlags_WidthFixed, 118.0f);
                ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch);
            }
            for (const MetricRow& row : rows) {
                ImGui::TableNextColumn();
                ImGui::TextColored(UiTheme::ColorLight, "%s", row.label);
                HelpUi::itemTip(row.label, row.tooltip);
                ImGui::TableNextColumn();
                ImGui::TextUnformatted(row.value.c_str());
            }
            ImGui::EndTable();
        }

        if (ImGui::Button("Reset Metrics")) {
            scene->resetRunMetrics();
            scene->plotHistory.clear();
        }
        HelpUi::itemTip("Reset Metrics", "Zero the run metrics and clear the plots. A new run and Reset Run do the same.", { Action::ResetRun });
    };

    TelemetryPlotAction action;
    double hoverTime = -1.0;
    bool plotHovered = false;
    SectionGroup blocks(kGroupId, session.sectionGroups, sectionUi, 0);
    char plotTip[640];
    std::snprintf(plotTip, sizeof(plotTip),
                  "Click: hide / show.  Drag onto another header: change the order.\n"
                  "Green: actual value. Yellow: commanded value. Simulation time, the last %.0f s are kept.\n"
                  "Over the plot - wheel: zoom (Shift: time only, Ctrl: value only), MMB: move,\n"
                  "F: back to the latest values, R: reset the view. Both plots change together.\n"
                  "Drag the bottom edge of the plot to change its height (double-click: automatic).",
                  PlotHistory::windowSeconds());

    for (int block = 0; block < TELEMETRY_PLOTS; ++block) {
        const size_t bi = static_cast<size_t>(block);
        const PlotHistory::Series& actual = (block == TELEMETRY_BLOCK_V) ? hist.v : hist.omega;
        const PlotHistory::Series& commanded = (block == TELEMETRY_BLOCK_V) ? hist.vCmd : hist.omegaCmd;
        const float scale = (block == TELEMETRY_BLOCK_V) ? 1.0f : 57.29578f;
        // поточні значення в заголовку завжди, і коли графік сховано
        std::vector<SectionSummaryItem> values;
        if (hist.count > 0) {
            char text[64];
            SectionSummaryItem cmd;
            cmd.key = "cmd";
            std::snprintf(text, sizeof(text), "cmd %.2f", hist.at(commanded, hist.count - 1) * scale);
            cmd.text = text;
            SectionSummaryItem now;
            now.key = "actual";
            std::snprintf(text, sizeof(text), "now %.2f", hist.at(actual, hist.count - 1) * scale);
            now.text = text;
            values = { cmd, now };
        }
        SectionExtras extras;
        extras.alwaysSummary = true;
        extras.noIndent = true;
        extras.tooltip = plotTip;
        blocks.addEx(telemetryBlockKey(block), block == TELEMETRY_BLOCK_V ? "v, px/s" : "w, deg/s", values,
                     [&, block, bi, scale]() {
            const float width = std::max(60.0f, ImGui::GetContentRegionAvail().x);
            const float height = layout.plotHeight[bi] > 0.0f ? layout.plotHeight[bi] : autoHeight;
            const float rangeMin = (block == TELEMETRY_BLOCK_V) ? -vMax * robot.motionParams.reverseSpeedFactor : -omegaMaxDeg;
            const float rangeMax = (block == TELEMETRY_BLOCK_V) ? vMax : omegaMaxDeg;
            ImGui::PushID(block);
            if (drawTelemetryPlot(block, hist, actual, commanded, scale, rangeMin, rangeMax, ImVec2(width, height),
                                  telemetryView, action, hoverTime)) {
                plotHovered = true;
            }
            // нижній край графіка: тягнемо - висота, подвійний клік - автоматична
            const ImVec2 sp = ImGui::GetCursorScreenPos();
            ImGui::InvisibleButton("##resize", ImVec2(width, splitterH));
            const bool splitterHot = ImGui::IsItemHovered() || ImGui::IsItemActive();
            if (splitterHot) ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeNS);
            if (ImGui::IsItemActive() && io.MouseDelta.y != 0.0f) {
                layout.plotHeight[bi] = std::clamp(height + io.MouseDelta.y, TELEMETRY_PLOT_MIN_H, TELEMETRY_PLOT_MAX_H);
            }
            if (ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left)) layout.plotHeight[bi] = 0.0f;
            dl->AddLine(ImVec2(sp.x + width * 0.4f, sp.y + splitterH * 0.5f), ImVec2(sp.x + width * 0.6f, sp.y + splitterH * 0.5f),
                        ImGui::GetColorU32(splitterHot ? ImGuiCol_SeparatorHovered : ImGuiCol_Separator), 2.0f);
            ImGui::PopID();
        }, extras);
    }
    {
        // таблицю метрик ховати не можна: розділ завжди розкритий
        SectionExtras extras;
        extras.alwaysOpen = true;
        extras.noIndent = true;
        extras.tooltip = "Drag onto another header: change the order.";
        blocks.addEx(telemetryBlockKey(TELEMETRY_BLOCK_METRICS), "Run metrics", {}, [&]() {
            ImGui::BeginGroup();
            drawMetrics();
            ImGui::EndGroup();
            telemetryMetricsHeight = ImGui::GetItemRectSize().y; // потрібна наступного кадру для висоти графіків
        }, extras);
    }
    blocks.render();

    applyTelemetryPlotAction(telemetryView, action, hist.latestTime(), hist.count > 0 ? hist.timeAt(0) : 0.0,
                             static_cast<double>(PlotHistory::windowSeconds()));
    telemetryView.hoverTime = hoverTime;
    if (plotHovered) telemetryHoverFrame = ImGui::GetFrameCount(); // App: клавіші R і F зараз належать графікам
}

// Вкладка Compare algorithms: таблиця останнього порівняння, рядок на алгоритм
void GuiManager::renderSimComparePanelBody(Scene* scene, SessionContext& session) {
    if (!scene) return;

    // рядок керування
    const bool hasTarget = scene->targetPoint && scene->targetPoint->active;
    ImGui::BeginDisabled(!hasTarget);
    if (ImGui::Button("Compare Algorithms")) {
        if (scene->compareAlgorithms()) {
            const AlgorithmComparison& done = scene->comparison;
            if (done.bestLength() > 0.0f) {
                // найкоротший шлях і найшвидший пошук пишемо в журнал
                const PathStats* shortest = nullptr;
                const PathStats* fastest = nullptr;
                for (const PathStats& row : done.rows) {
                    if (!row.found) continue;
                    if (!shortest || row.lengthPx < shortest->lengthPx) shortest = &row;
                    if (!fastest || row.timeMs < fastest->timeMs) fastest = &row;
                }
                char msg[200];
                std::snprintf(msg, sizeof(msg), "Algorithms compared: shortest path %s (%.0f px), fastest search %s (%.3f ms)",
                              pathAlgorithmName(shortest->algorithm), shortest->lengthPx,
                              pathAlgorithmName(fastest->algorithm), fastest->timeMs);
                session.statusLog.info(msg);
            } else {
                session.statusLog.warning("Algorithms compared: no path to the target");
            }
        }
    }
    ImGui::EndDisabled();
    HelpUi::itemTip("Compare Algorithms", hasTarget ? "Runs all path search algorithms from the robot to the current target on the grid that is used now (cell size, margin and map source: Robot -> Planner). The robot keeps the path of the algorithm selected in Robot -> Planner." : "Set a target on the map first.", { Action::SetTarget });
    ImGui::SameLine();
    ImGui::BeginDisabled(!scene->comparison.valid);
    if (ImGui::Button("Clear")) {
        scene->clearComparison();
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::Checkbox("Show paths on the map", &scene->showComparedPaths);
    HelpUi::itemTip("Show Paths on the Map", "Draws the compared paths over the map. The same switch as Layers -> Compared paths.");
    // довідка панелі: що робить миша в таблиці
    {
        HelpText help;
        help.title = "Compare algorithms";
        help.what = "Every path search algorithm is run from the robot to the target on the current grid.";
        help.note = "The measured time depends on the computer; the other numbers repeat exactly.";
        help.keys = {
            { { "Hover" }, "a row: its path on the map becomes thicker" },
            { { "Click" }, "a row: keep it highlighted (click again to release)" },
            { { "Click" }, "a column header: sort the rows (third click = usual order)" },
        };
        ImGui::SameLine();
        HelpUi::marker(help);
    }

    if (!scene->comparison.valid) {
        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("No comparison yet. Set a target (RMB on the map) and press Compare Algorithms.");
        ImGui::PopTextWrapPos();
        return;
    }
    const AlgorithmComparison& cmp = scene->comparison;

    ImGui::PushTextWrapPos(0.0f);
    ImGui::TextDisabled("From (%.0f, %.0f) to (%.0f, %.0f)  |  cell %.0f px, margin %.0f px, %s  |  time = median of %d runs",
                        cmp.start.x, cmp.start.y, cmp.goal.x, cmp.goal.y, cmp.cellSize, cmp.safetyMargin,
                        cmp.lidarMap ? "Live Lidar map" : "static map", cmp.repeats);
    ImGui::PopTextWrapPos();

    const float best = cmp.bestLength();
    // Sortable + SortTristate: третє клацання по заголовку повертає звичайний порядок
    const ImGuiTableFlags flags = ImGuiTableFlags_Borders | ImGuiTableFlags_RowBg | ImGuiTableFlags_SizingStretchProp |
                                  ImGuiTableFlags_NoSavedSettings | ImGuiTableFlags_Sortable | ImGuiTableFlags_SortTristate;
    if (ImGui::BeginTable("##AlgorithmComparison", 7, flags)) {
        struct ColumnInfo { const char* name; float weight; const char* tooltip; };
        static const ColumnInfo columns[7] = {
            { "Algorithm", 2.6f, "Name of the algorithm; \"(in use)\" marks the one the robot drives by" },
            { "Time, ms", 1.0f, "Search time, median of the repeats. Depends on the computer." },
            { "Expanded", 1.0f, "Cells taken from the queue and processed: the amount of work of the search" },
            { "Length, px", 1.1f, "Length of the found path from the robot position" },
            { "vs shortest", 1.1f, "How much longer than the shortest path found, %" },
            { "Points", 0.8f, "Number of points of the path" },
            { "Turns, deg", 1.1f, "Sum of the turning angles in all kinks of the path" },
        };
        for (const ColumnInfo& column : columns) {
            ImGui::TableSetupColumn(column.name, ImGuiTableColumnFlags_WidthStretch, column.weight);
        }
        // заголовки вручну: у кожного підказка з поясненням стовпця
        ImGui::TableNextRow(ImGuiTableRowFlags_Headers);
        for (int col = 0; col < 7; ++col) {
            ImGui::TableSetColumnIndex(col);
            ImGui::PushID("compare_header");
            ImGui::PushID(col);
            ImGui::TableHeader(columns[col].name);
            HelpUi::itemTip(columns[col].name, columns[col].tooltip);
            ImGui::PopID();
            ImGui::PopID();
        }

        // рядки в порядку сортування, алгоритм без шляху завжди внизу
        std::vector<const PathStats*> shownRows;
        for (const PathStats& row : cmp.rows) shownRows.push_back(&row);
        if (const ImGuiTableSortSpecs* specs = ImGui::TableGetSortSpecs()) {
            if (specs->SpecsCount > 0) {
                const int sortColumn = specs->Specs[0].ColumnIndex;
                const bool ascending = specs->Specs[0].SortDirection != ImGuiSortDirection_Descending;
                std::stable_sort(shownRows.begin(), shownRows.end(), [&](const PathStats* a, const PathStats* b) {
                    if (sortColumn == 0) {
                        const int order = std::strcmp(pathAlgorithmName(a->algorithm), pathAlgorithmName(b->algorithm));
                        return ascending ? order < 0 : order > 0;
                    }
                    if (sortColumn >= 3 && a->found != b->found) return a->found; // "no path" внизу в обох напрямках
                    double va = 0.0, vb = 0.0;
                    switch (sortColumn) {
                        case 1: va = a->timeMs; vb = b->timeMs; break;
                        case 2: va = a->expanded; vb = b->expanded; break;
                        case 3: case 4: va = a->lengthPx; vb = b->lengthPx; break;
                        case 5: va = a->points; vb = b->points; break;
                        default: va = a->turnDeg; vb = b->turnDeg; break;
                    }
                    return ascending ? va < vb : va > vb;
                });
            }
        }

        for (const PathStats* rowPtr : shownRows) {
            const PathStats& row = *rowPtr;
            ImGui::TableNextRow();
            ImGui::TableNextColumn();
            // весь рядок - одна кнопка: наведення потовщує шлях на карті, клік закріплює
            const int algoIndex = static_cast<int>(row.algorithm);
            ImGui::PushID("compare_row");
            ImGui::PushID(algoIndex);
            if (ImGui::Selectable("##row", scene->comparedPinned == algoIndex,
                                  ImGuiSelectableFlags_SpanAllColumns | ImGuiSelectableFlags_AllowOverlap)) {
                scene->comparedPinned = (scene->comparedPinned == algoIndex) ? -1 : algoIndex;
            }
            if (ImGui::IsItemHovered()) scene->comparedHover = algoIndex;
            ImGui::PopID();
            ImGui::PopID();
            ImGui::SameLine(0.0f, 0.0f);
            const glm::vec4 col = pathAlgorithmColor(row.algorithm);
            ImGui::ColorButton(pathAlgorithmId(row.algorithm), ImVec4(col.r, col.g, col.b, 1.0f),
                               ImGuiColorEditFlags_NoTooltip | ImGuiColorEditFlags_NoDragDrop, ImVec2(12.0f, 12.0f));
            ImGui::SameLine();
            // алгоритм, яким зараз їде робот
            if (row.algorithm == scene->algorithm()) {
                ImGui::TextColored(UiTheme::ColorNormal, "%s (in use)", pathAlgorithmName(row.algorithm));
            } else {
                ImGui::TextUnformatted(pathAlgorithmName(row.algorithm));
            }
            HelpUi::itemTip(pathAlgorithmName(row.algorithm), pathAlgorithmHint(row.algorithm));

            ImGui::TableNextColumn(); ImGui::Text("%.3f", row.timeMs);
            ImGui::TableNextColumn(); ImGui::Text("%d", row.expanded);
            if (row.found) {
                ImGui::TableNextColumn(); ImGui::Text("%.0f", row.lengthPx);
                ImGui::TableNextColumn(); ImGui::Text("%+.1f %%", best > 0.0f ? 100.0f * (row.lengthPx / best - 1.0f) : 0.0f);
                ImGui::TableNextColumn(); ImGui::Text("%d", row.points);
                ImGui::TableNextColumn(); ImGui::Text("%.0f", row.turnDeg);
            } else {
                ImGui::TableNextColumn(); ImGui::TextDisabled("no path");
                ImGui::TableNextColumn(); ImGui::TextDisabled("-");
                ImGui::TableNextColumn(); ImGui::TextDisabled("-");
                ImGui::TableNextColumn(); ImGui::TextDisabled("-");
            }
        }
        ImGui::EndTable();
    }
}
