// те, що малюється над картою: підписи, вікно точки маршруту, HUD і його налаштування
#include "GuiManager.h"
#include "GuiManagerInternal.h"

using namespace GuiInternal;

namespace {
// вигляд HUD, спільний для HUD і Preview у Configure HUD
const ImVec4 kHudBgColor(0.06f, 0.065f, 0.08f, 0.76f);        // альфу задає HudStyle::opacity

const ImVec4 kHudBorderColor(0.32f, 0.36f, 0.44f, 0.70f);

const ImVec4 kHudBorderMoveColor(0.62f, 0.80f, 1.0f, 1.0f);   // рамка, коли HUD можна тягнути (Alt)

const ImVec2 kHudPadding(10.0f, 7.0f);                        // при масштабі 1

ImVec4 hudBgColor(const HudStyle& style) {
    ImVec4 col = kHudBgColor;
    col.w = style.opacity;
    return col;
}

struct HudDragPayload {
    int item;      // HudItem
    int fromRow;   // номер рядка правого списку або -1, якщо з лівого
};

HudData collectHudData(Scene* scene, const FixedStepper& stepper) {
    HudData d;
    d.simTime = stepper.simTime;
    if (!scene) return d;
    const Robot* robot = scene->getRobot();
    if (!robot) return d;

    d.v = robot->motion.v;
    d.omega = robot->motion.omega;
    d.x = robot->entityPos.x;
    d.y = robot->entityPos.y;
    d.headingDeg = glm::degrees(robot->getAngle());
    d.cmdV = robot->command.v;
    d.cmdOmega = robot->command.omega;
    d.taskText = formatControlTaskText(scene->autonomousMode, taskKindOf(scene->taskStatus), isRobotMoving(*robot),
                                       scene->activeWaypointNumber());
    if (scene->targetPoint && scene->targetPoint->active) {
        d.hasTarget = true;
        d.targetDistance = glm::distance(robot->entityPos, scene->targetPoint->entityPos);
    }
    d.taskTime = static_cast<float>(scene->runMetrics.taskTime);
    d.drivenDistance = static_cast<float>(scene->runMetrics.drivenDistance);
    d.averageSpeed = scene->runMetrics.averageSpeed();
    d.crossTrackRms = scene->runMetrics.crossTrackRms();
    return d;
}

// рядки HUD "підпис значення", спільні для HUD і Preview
void drawHudLines(const std::vector<HudItem>& items, const HudData& data, float scale) {
    ImGui::PushFont(nullptr, ImGui::GetStyle().FontSizeBase * scale);

    // значення починаються з однієї вертикалі, за найдовшим підписом
    float labelW = 0.0f;
    for (HudItem item : items) {
        if (isHudDecoration(item)) continue;
        labelW = std::max(labelW, ImGui::CalcTextSize(hudItemInfo(item).label).x);
    }
    const float valueX = ImGui::GetCursorPosX() + labelW + 8.0f * scale;

    for (HudItem item : items) {
        if (item == HudItem::Separator) {
            ImGui::Separator();
            continue;
        }
        if (item == HudItem::EmptySpace) {
            ImGui::Dummy(ImVec2(0.0f, ImGui::GetTextLineHeight() * 0.5f));
            continue;
        }
        ImGui::TextColored(UiTheme::ColorLight, "%s", hudItemInfo(item).label);
        ImGui::SameLine(valueX);
        ImGui::TextUnformatted(formatHudValue(item, data).c_str());
    }

    ImGui::PopFont();
}
} // namespace

// підписи поверх карти: номери точок і числа debug-шарів автопілота
// малюємо у фоновому списку ImGui з обрізанням по області карти, щоб панелі були зверху
void GuiManager::renderMapLabels(Scene* scene, const Camera2D& camera, AppState currentState) {
    if (!scene) return;
    // у редакторі тільки номери точок, числа автопілота тільки в симуляції
    static const std::vector<MapLabel> kNoLabels;
    const std::vector<MapLabel>& waypointLabels = scene->missionOverlay.getLabels();
    const std::vector<MapLabel>& debugLabels = (currentState == AppState::Simulation) ? scene->debugOverlay.getLabels() : kNoLabels;
    if (waypointLabels.empty() && debugLabels.empty()) return;
    if (centralViewportRect.w <= 2.0f || centralViewportRect.h <= 2.0f) return;

    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
    const ImVec2 vpMin(centralViewportRect.x, centralViewportRect.y);
    const ImVec2 vpMax(centralViewportRect.x + centralViewportRect.w, centralViewportRect.y + centralViewportRect.h);
    ImFont* font = ImGui::GetFont();
    auto drawLabels = [&](const std::vector<MapLabel>& labels, float fontSize) {
        for (const MapLabel& label : labels) {
            const glm::vec2 p = camera.worldToScreen(label.worldPos);
            const ImU32 color = ImGui::ColorConvertFloat4ToU32(ImVec4(label.color.r, label.color.g, label.color.b, label.color.a));
            // темна тінь під текстом, прозорість як у підпису
            const ImU32 shadow = IM_COL32(0, 0, 0, static_cast<int>(220.0f * label.color.a));
            drawList->AddText(font, fontSize, ImVec2(p.x + 1.0f, p.y + 1.0f), shadow, label.text.c_str());
            drawList->AddText(font, fontSize, ImVec2(p.x, p.y), color, label.text.c_str());
            if (!label.suffix.empty()) {
                const float textWidth = font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, label.text.c_str()).x;
                const float sx = p.x + textWidth + 0.5f * fontSize;
                const ImU32 suffixColor = ImGui::ColorConvertFloat4ToU32(
                    ImVec4(label.suffixColor.r, label.suffixColor.g, label.suffixColor.b, label.suffixColor.a));
                const ImU32 suffixShadow = IM_COL32(0, 0, 0, static_cast<int>(220.0f * label.suffixColor.a));
                drawList->AddText(font, fontSize, ImVec2(sx + 1.0f, p.y + 1.0f), suffixShadow, label.suffix.c_str());
                drawList->AddText(font, fontSize, ImVec2(sx, p.y), suffixColor, label.suffix.c_str());
            }
        }
    };
    drawList->PushClipRect(vpMin, vpMax, true);
    drawLabels(waypointLabels, ImGui::GetFontSize());
    // підписи Debug: розмір тексту за Label Size
    drawLabels(debugLabels, ImGui::GetFontSize() * scene->debugLayers.style.labelScale);
    drawList->PopClipRect();
}

// вікно Waypoint #k: щокадру стає біля своєї точки, за область карти не виходить
// вибір точки (Mission::selectedIndex) окремо: вікно закрилось, а точка ще вибрана
void GuiManager::renderWaypointWindow(Scene* scene, const Camera2D& camera, SessionContext& session, AppState currentState) {
    if (!scene) return;
    Mission& mission = scene->mission;
    // поза симуляцією або без шару Waypoints точок не видно: вікно закриваємо
    if (currentState != AppState::Simulation) {
        // в редакторі вибір точки належить редактору (Inspector, Objects), не чіпаємо
        mission.hoveredIndex = -1;
        waypointWindowOpen = false;
        return;
    }
    if (!scene->showWaypoints) {
        mission.selectedIndex = -1;
        mission.hoveredIndex = -1;
        waypointWindowOpen = false;
        return;
    }
    if (mission.hoveredIndex >= 0) {
        ImGui::SetMouseCursor(ImGuiMouseCursor_Hand);
    }
    const bool escape = !ImGui::GetIO().WantTextInput && !popupAtFrameStart && ActionInput::uiPressed(Action::DeselectPoint);
    if (!mission.validIndex(mission.selectedIndex) || escape) {
        mission.selectedIndex = -1;
        waypointWindowOpen = false;
        return;
    }
    if (!waypointWindowOpen) return;
    const Rect2D& area = centralViewportRect;
    if (area.w <= 2.0f || area.h <= 2.0f) return;

    const int index = mission.selectedIndex;
    const glm::vec2 worldPos = mission.pointPos(index);
    const glm::vec2 p = camera.worldToScreen(worldPos);

    // зсув від точки, щоб вікно не закривало її кружечок і номер
    const float offset = 18.0f;
    const float margin = 8.0f;
    const ImVec2 size = waypointWindowSize;
    ImVec2 pos(p.x + offset, p.y + offset);
    if (pos.x + size.x > area.x + area.w - margin) pos.x = p.x - offset - size.x; // праворуч не поміщається -> ліворуч
    if (pos.y + size.y > area.y + area.h - margin) pos.y = p.y - offset - size.y; // унизу не поміщається -> вище
    pos.x = std::clamp(pos.x, area.x + margin, std::max(area.x + margin, area.x + area.w - margin - size.x));
    pos.y = std::clamp(pos.y, area.y + margin, std::max(area.y + margin, area.y + area.h - margin - size.y));
    ImGui::SetNextWindowPos(pos, ImGuiCond_Always);

    char title[64];
    std::snprintf(title, sizeof(title), "Waypoint #%d###WaypointWindow", index + 1);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoNav |
                                   ImGuiWindowFlags_NoFocusOnAppearing;
    int action = 0; // 1 - їхати сюди, 2 - перенести робота, 3 - прибрати точку (виконуємо після End)
    bool windowHovered = false;
    if (ImGui::Begin(title, nullptr, flags)) {
        windowHovered = ImGui::IsWindowHovered(ImGuiHoveredFlags_RootAndChildWindows |
                                               ImGuiHoveredFlags_AllowWhenBlockedByActiveItem);
        ImGui::Text("(%.0f, %.0f)", worldPos.x, worldPos.y);
        if (mission.autoOrder) {
            ImGui::SameLine();
            ImGui::TextColored(ImVec4(scene->waypointOrderColor.r, scene->waypointOrderColor.g, scene->waypointOrderColor.b, 1.0f),
                               "visit order: %d", mission.orderPosition(index) + 1);
        }
        ImGui::SameLine();
        if (mission.isVisited(index)) {
            ImGui::TextDisabled("visited");
        } else if (index == mission.currentIndex) {
            ImGui::TextColored(UiTheme::ColorCorrect, "current target");
        } else {
            ImGui::TextDisabled("not visited");
        }

        if (ImGui::Button("Drive here now")) action = 1;
        HelpUi::itemTip("Drive Here Now", "Make this waypoint the current target and start driving to it. The other waypoints stay in the route and are visited after it.");
        ImGui::SameLine();
        if (ImGui::Button("Move robot here")) action = 2;
        HelpUi::itemTip("Move Robot Here", "Put the robot on this waypoint at once (speed 0, the task stops). A waypoint inside a wall: the nearest free cell is used. The route is not changed: visited marks and the current target stay.");
        ImGui::SameLine();
        const bool wpReadOnly = !scene->routeMode; // Single target: маршрут тільки для читання
        ImGui::BeginDisabled(wpReadOnly);
        if (ImGui::Button("Delete")) action = 3;
        ImGui::EndDisabled();
        HelpUi::itemTip("Delete Waypoint", "Remove this waypoint from the route.");

        ImGui::Separator();
        ImGui::BeginDisabled(wpReadOnly);
        renderWaypointSettings(scene, index, session, 150.0f);
        ImGui::EndDisabled();
        waypointWindowSize = ImGui::GetWindowSize();
    }
    ImGui::End();

    // тут ловимо кліки по панелях і вікнах ImGui (WantCaptureMouse),
    // кліки по карті бачить App::processInput і закриває вікно сам
    const bool clicked = ImGui::IsMouseClicked(ImGuiMouseButton_Left) || ImGui::IsMouseClicked(ImGuiMouseButton_Right);
    if (clicked && ImGui::GetIO().WantCaptureMouse && !windowHovered) {
        waypointWindowOpen = false;
    }

    const std::string number = "#" + std::to_string(index + 1);
    if (action == 1) {
        scene->driveToWaypoint(index);
        if (scene->autonomousMode) {
            session.statusLog.info("Driving to waypoint " + number);
        } else {
            session.statusLog.info("Waypoint " + number + " is the current target (Manual mode)");
        }
    } else if (action == 2) {
        glm::vec2 placed(0.0f);
        if (scene->moveRobotToWaypoint(index, &placed)) {
            const bool exact = glm::distance(placed, worldPos) < 0.5f;
            session.statusLog.info("Robot moved to waypoint " + number + (exact ? "" : " (nearest free cell)"));
        } else {
            session.statusLog.warning("Robot was not moved: no free cell near waypoint " + number);
        }
    } else if (action == 3) {
        scene->removeWaypoint(index); // Mission::removeAt сам знімає вибір прибраної точки
        session.statusLog.info("Waypoint " + number + " removed");
    }
}

// власні налаштування точки, спільні для вікна Waypoint #k і панелі Route
// sliderWidth <= 0: до правого краю панелі (вікну з авторозміром треба фіксована ширина)
void GuiManager::renderWaypointSettings(Scene* scene, int index, SessionContext& session, float sliderWidth) {
    if (!scene || !scene->getRobot() || !scene->mission.validIndex(index)) return;
    Mission& mission = scene->mission;
    const Robot* robot = scene->getRobot();
    WaypointSettings& s = mission.points[static_cast<size_t>(index)].settings;
    const MotionParams& profile = robot->motionParams;
    const bool inPanel = sliderWidth <= 0.0f;

    const float startX = ImGui::GetCursorPosX();
    const float labelX = startX + ImGui::GetFrameHeight() + ImGui::GetStyle().ItemInnerSpacing.x;
    const float sliderX = labelX + ImGui::CalcTextSize("Turn Accel:").x + ImGui::GetStyle().ItemSpacing.x;

    // true, якщо значення точки змінилося
    auto row = [&](const char* label, bool& use, float& value, float profileValue, float minV, float maxV,
                   const char* format, const char* tip) {
        bool changed = false;
        ImGui::PushID(label);
        if (ImGui::Checkbox("##use", &use) && use) {
            value = std::clamp(profileValue, minV, maxV); // своє значення починається зі значення профілю
            changed = true;
        }
        HelpUi::itemTip("Own Value", "On: this waypoint has its own value. Off: the value of the robot profile is used.");
        ImGui::SameLine(labelX);
        ImGui::TextUnformatted(label);
        HelpUi::itemTip(label, tip);
        ImGui::SameLine(sliderX);
        ImGui::SetNextItemWidth(inPanel ? -1.0f : sliderWidth);
        ImGui::BeginDisabled(!use);
        float shown = use ? value : profileValue;
        if (ImGui::SliderFloat("##value", &shown, minV, maxV, format, ImGuiSliderFlags_AlwaysClamp) && use) {
            value = shown;
            changed = true;
        }
        ImGui::EndDisabled();
        ImGui::PopID();
        return changed;
    };

    ImGui::TextDisabled("On the way to this point");
    { ImGui::SameLine(0.0f, 6.0f); HelpText markHelp; markHelp.title = "On the Way to This Point"; markHelp.what = "Ticked values replace the values of the robot profile while the autopilot drives to this waypoint. The robot profile itself is not changed."; HelpUi::marker(markHelp); }
    // не більша за максимальну швидкість робота
    const float speedMax = std::max(robot->getVelocity(), AUTOPILOT_CRUISE_MIN + 1.0f);
    const float profileCruise = std::min(scene->follower.params.cruiseSpeed, robot->getVelocity());
    row("Speed:", s.useSpeed, s.speed, profileCruise, AUTOPILOT_CRUISE_MIN, speedMax, "%.0f px/s",
        "Cruise speed on the way to this waypoint.\nNever higher than Max Speed of the robot (Robot tab).");
    row("Accel:", s.useAccel, s.accel, profile.linearAccel, MOTION_ACCEL_MIN, MOTION_ACCEL_MAX, "%.0f px/s^2",
        "Linear acceleration on the way to this waypoint");
    row("Braking:", s.useBrake, s.brake, profile.brakeDecel, MOTION_BRAKE_MIN, MOTION_BRAKE_MAX, "%.0f px/s^2",
        "Braking on the way to this waypoint");
    // кути зберігаються в радіанах, показуються в градусах
    float turnRateDeg = glm::degrees(s.turnRate);
    if (row("Turn Rate:", s.useTurnRate, turnRateDeg, glm::degrees(profile.maxAngularSpeed),
            MOTION_TURN_RATE_MIN_DEG, MOTION_TURN_RATE_MAX_DEG, "%.0f deg/s", "Highest turn rate on the way to this waypoint")) {
        s.turnRate = glm::radians(turnRateDeg);
    }
    float turnAccelDeg = glm::degrees(s.turnAccel);
    if (row("Turn Accel:", s.useTurnAccel, turnAccelDeg, glm::degrees(profile.angularAccel),
            MOTION_TURN_ACCEL_MIN_DEG, MOTION_TURN_ACCEL_MAX_DEG, "%.0f deg/s^2", "Turn acceleration on the way to this waypoint")) {
        s.turnAccel = glm::radians(turnAccelDeg);
    }

    ImGui::TextDisabled("At this point");
    ImGui::AlignTextToFramePadding();
    ImGui::TextUnformatted("Wait:");
    HelpUi::itemTip("Wait", "The robot stands at this waypoint for this time before it drives on. 0 = no waiting.");
    ImGui::SameLine(sliderX);
    ImGui::SetNextItemWidth(inPanel ? -1.0f : sliderWidth);
    ImGui::SliderFloat("##wait", &s.waitSeconds, 0.0f, WAYPOINT_WAIT_MAX, "%.1f s", ImGuiSliderFlags_AlwaysClamp);

    // у панелі кнопки одна під одною на всю ширину, у вікні поруч
    const std::string number = "#" + std::to_string(index + 1);
    const ImVec2 buttonSize(inPanel ? -1.0f : 0.0f, 0.0f);
    ImGui::BeginDisabled(!s.hasOwn());
    if (ImGui::Button("Reset to profile", buttonSize)) {
        mission.resetSettings(index);
        session.statusLog.info("Waypoint " + number + ": own settings removed");
    }
    ImGui::EndDisabled();
    HelpUi::itemTip("Reset to Profile", "Remove the own settings of this waypoint: robot profile values on the way to it, no waiting.");
    if (!inPanel) ImGui::SameLine();
    ImGui::BeginDisabled(mission.size() < 2);
    if (ImGui::Button("Copy to all points", buttonSize)) {
        mission.copySettingsToAll(index);
        session.statusLog.info("Settings of waypoint " + number + " copied to all waypoints");
    }
    ImGui::EndDisabled();
    HelpUi::itemTip("Copy to All Points", "Give every waypoint the same settings as this one.");
}

void GuiManager::renderSimulationHud(Scene* scene, const MapEditor* editor, const FixedStepper& stepper,
                                     const Camera2D& camera, SessionContext& session, AppState currentState) {
    const bool visible = shouldShowSimulationHud(currentState, session.showHud, showUi, session.hideHudWithUi) &&
                         scene && scene->getRobot() &&
                         !session.hudItems.empty() &&   // з HUD могли прибрати всі елементи
                         centralViewportRect.w >= 140.0f && centralViewportRect.h >= 60.0f;
    if (!visible) {
        hudDragging = false;
        hudMoveHighlight = false;
        return;
    }

    const HudStyle style = sanitizeHudStyle(session.hudStyle);
    const Rect2D& area = centralViewportRect;
    ImGuiIO& io = ImGui::GetIO();

    // HUD не приймає мишу (кліки йдуть на карту), крім Alt або поки його тягнуть
    const bool interactive = io.KeyAlt || hudDragging;

    // частки posX / posY -> точка в області з відступом HUD_EDGE_MARGIN. З pivot = (posX, posY)
    // це та сама формула, що в hudAxisPosition: лівий край = початок + відступ + f * вільний хід
    const float m = HUD_EDGE_MARGIN;
    const ImVec2 anchor(area.x + m + style.posX * (area.w - 2.0f * m),
                        area.y + m + style.posY * (area.h - 2.0f * m));
    ImGui::SetNextWindowPos(anchor, ImGuiCond_Always, ImVec2(style.posX, style.posY));

    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kHudPadding.x * style.scale, kHudPadding.y * style.scale));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowRounding, 4.0f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowBorderSize, 1.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, hudBgColor(style));
    ImGui::PushStyleColor(ImGuiCol_Border, hudMoveHighlight ? kHudBorderMoveColor : kHudBorderColor);

    ImGuiWindowFlags hudFlags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
                                ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoFocusOnAppearing |
                                ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoMove |
                                ImGuiWindowFlags_NoDocking;
    if (!interactive) {
        hudFlags |= ImGuiWindowFlags_NoInputs;
    }

    bool hovered = false;
    bool held = false;
    if (ImGui::Begin("##SimulationHud", nullptr, hudFlags)) {
        drawHudLines(session.hudItems, collectHudData(scene, stepper), style.scale);

        ImGuiWindow* win = ImGui::GetCurrentWindow();
        if (interactive) {
            // вся площа HUD - одна невидима кнопка
            const ImGuiID dragId = win->GetID("##HudDragArea");
            ImGui::KeepAliveID(dragId);
            ImGui::PushClipRect(win->Pos, ImVec2(win->Pos.x + win->Size.x, win->Pos.y + win->Size.y), false);
            // середня кнопка миші: Alt + ліва зайнята вікном точки маршруту
            ImGui::ButtonBehavior(win->Rect(), dragId, &hovered, &held, ImGuiButtonFlags_MouseButtonMiddle);
            ImGui::PopClipRect();
            if (hovered || held) {
                hudHoverFrame = ImGui::GetFrameCount(); // для підказок статус-бару
                ImGui::SetMouseCursor(ImGuiMouseCursor_ResizeAll);
            }
        }

        if (held) {
            if (!hudDragging) {
                hudDragging = true;
                hudGrabOffset = ImVec2(io.MousePos.x - win->Pos.x, io.MousePos.y - win->Pos.y);
            }
            // лівий верхній кут HUD -> частки 0..1 з прилипанням до країв і центру
            session.hudStyle.posX = hudAxisFraction(io.MousePos.x - hudGrabOffset.x, area.x, area.w, win->Size.x);
            session.hudStyle.posY = hudAxisFraction(io.MousePos.y - hudGrabOffset.y, area.y, area.h, win->Size.y);
        } else if (hudDragging) {
            // відпустили: нове положення одразу в settings.json
            hudDragging = false;
            saveSessionSettings(scene, editor, camera, session);
        }
    }
    ImGui::End();
    hudMoveHighlight = hovered || held;

    ImGui::PopStyleColor(2);
    ImGui::PopStyleVar(3);
}

// вікно Configure HUD: Preview, список схованих елементів і список рядків HUD
void GuiManager::renderHudConfigWindow(Scene* scene, const MapEditor* editor, const FixedStepper& stepper,
                                       const Camera2D& camera, SessionContext& session) {
    if (!showHudConfigWindow) {
        hudConfigDragRow = -1;
        return;
    }

    if (focusHudConfigNextFrame) {
        ImGui::SetNextWindowFocus();
        focusHudConfigNextFrame = false;
    }
    centerNextWindowOnAppearing();
    ImGui::SetNextWindowSize(ImVec2(540.0f, 580.0f), ImGuiCond_FirstUseEver);
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDocking | ImGuiWindowFlags_NoCollapse;
    if (ImGui::Begin("Configure HUD", &showHudConfigWindow, flags)) {
        session.hudStyle = sanitizeHudStyle(session.hudStyle);
        HudStyle& style = session.hudStyle;

        // --- Preview: ті самі рядки і той самий вигляд, що в HUD поверх карти ---
        ImGui::TextColored(UiTheme::ColorAccent, "Preview");
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(kHudPadding.x * style.scale, kHudPadding.y * style.scale));
        ImGui::PushStyleVar(ImGuiStyleVar_ChildRounding, 4.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_ChildBorderSize, 1.0f);
        ImGui::PushStyleColor(ImGuiCol_ChildBg, hudBgColor(style));
        ImGui::PushStyleColor(ImGuiCol_Border, kHudBorderColor);
        if (ImGui::BeginChild("##HudPreview", ImVec2(0.0f, 0.0f),
                              ImGuiChildFlags_Borders | ImGuiChildFlags_AutoResizeX | ImGuiChildFlags_AutoResizeY)) {
            if (session.hudItems.empty()) {
                ImGui::TextDisabled("HUD is empty");
            } else {
                drawHudLines(session.hudItems, collectHudData(scene, stepper), style.scale);
            }
        }
        ImGui::EndChild();
        ImGui::PopStyleColor(2);
        ImGui::PopStyleVar(3);

        ImGui::PushTextWrapPos(0.0f);
        if (!session.showHud) {
            ImGui::TextColored(UiTheme::ColorImportant, "The HUD layer is hidden now (View -> HUD -> Show HUD).");
        }
        ImGui::Spacing();
        ImGui::TextDisabled("Drag an item to the right list to show it in the HUD. Drag inside the right list to change "
                            "the order. Drop a row outside the right list to remove it. Double-click also moves an item.");
        ImGui::PopTextWrapPos();
        ImGui::Spacing();

        // список міняємо після малювання обох списків, щоб не зіпсувати цикл по ньому
        enum class Request { None, Insert, Move, Remove };
        Request request = Request::None;
        HudItem requestItem = HudItem::Speed;   // для Insert
        int requestFrom = -1;                   // для Move / Remove: номер рядка правого списку
        int requestTo = 0;                      // для Insert / Move: на місце якого рядка
        const int shownCount = static_cast<int>(session.hudItems.size());

        // true, поки елемент тягнуть
        auto dragSource = [](HudItem item, int fromRow) {
            if (!ImGui::BeginDragDropSource(ImGuiDragDropFlags_None)) return false;
            const HudDragPayload payload{ static_cast<int>(item), fromRow };
            ImGui::SetDragDropPayload("HUD_ITEM", &payload, sizeof(payload));
            ImGui::TextUnformatted(hudItemInfo(item).title);
            ImGui::EndDragDropSource();
            return true;
        };
        // чи відпустили елемент над останнім намальованим віджетом
        auto droppedHere = [](HudDragPayload& out) {
            bool dropped = false;
            if (ImGui::BeginDragDropTarget()) {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("HUD_ITEM")) {
                    out = *static_cast<const HudDragPayload*>(payload->Data);
                    dropped = true;
                }
                ImGui::EndDragDropTarget();
            }
            return dropped;
        };
        auto doubleClicked = []() {
            return ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(ImGuiMouseButton_Left);
        };
        auto availableRow = [&](HudItem item) {
            ImGui::PushID(static_cast<int>(item));
            ImGui::Selectable(hudItemInfo(item).title);
            if (doubleClicked()) {
                request = Request::Insert;
                requestItem = item;
                requestTo = shownCount;
            }
            dragSource(item, -1);
            ImGui::PopID();
        };

        const ImGuiStyle& imStyle = ImGui::GetStyle();
        const float gapW = imStyle.ItemSpacing.x;
        const float listW = (ImGui::GetContentRegionAvail().x - gapW) * 0.5f;
        // під списками: рядок повзунків, підказка (до двох рядків), рядок кнопок
        const float footerH = 2.0f * ImGui::GetFrameHeightWithSpacing() + 2.0f * ImGui::GetTextLineHeightWithSpacing() + 10.0f;
        const float listH = std::max(150.0f, ImGui::GetContentRegionAvail().y - footerH - ImGui::GetTextLineHeightWithSpacing());

        // --- Лівий список: чого немає в HUD, унизу окремо оформлення ---
        ImGui::BeginGroup();
        ImGui::TextColored(UiTheme::ColorLight, "Available (hidden)");
        ImGui::BeginChild("##HudAvailable", ImVec2(listW, listH), ImGuiChildFlags_Borders);
        {
            // лінія + два рядки (Separator, Empty space)
            const float decorH = 2.0f * ImGui::GetTextLineHeightWithSpacing() + imStyle.ItemSpacing.y + 2.0f;
            ImGui::BeginChild("##HudAvailableItems", ImVec2(0.0f, -decorH));
            for (HudItem item : hiddenHudItems(session.hudItems)) {
                availableRow(item);
            }
            ImGui::EndChild();
            ImGui::Separator();
            availableRow(HudItem::Separator);
            availableRow(HudItem::EmptySpace);
        }
        ImGui::EndChild();
        {
            // рядок HUD відпустили над лівим списком -> прибрати з HUD
            HudDragPayload dropped{ 0, -1 };
            if (droppedHere(dropped) && dropped.fromRow >= 0) {
                request = Request::Remove;
                requestFrom = dropped.fromRow;
            }
        }
        ImGui::EndGroup();

        ImGui::SameLine();

        // --- Правий список: рядки HUD у порядку показу ---
        int draggedRowNow = -1;
        ImGui::BeginGroup();
        ImGui::TextColored(UiTheme::ColorLight, "Shown in HUD (top to bottom)");
        ImGui::BeginChild("##HudShown", ImVec2(listW, listH), ImGuiChildFlags_Borders);
        for (int i = 0; i < shownCount; ++i) {
            const HudItem item = session.hudItems[static_cast<size_t>(i)];
            char rowText[96];
            std::snprintf(rowText, sizeof(rowText), "%d. %s", i + 1, hudItemInfo(item).title);
            ImGui::PushID(i);   // номер рядка, бо Separator / Empty space можуть повторюватись
            ImGui::Selectable(rowText);
            if (doubleClicked()) {
                request = Request::Remove;
                requestFrom = i;
            }
            if (dragSource(item, i)) {
                draggedRowNow = i;
            }
            // відпустили над цим рядком -> елемент стає на його місце
            HudDragPayload dropped{ 0, -1 };
            if (droppedHere(dropped)) {
                request = (dropped.fromRow >= 0) ? Request::Move : Request::Insert;
                requestItem = static_cast<HudItem>(dropped.item);
                requestFrom = dropped.fromRow;
                requestTo = i;
            }
            ImGui::PopID();
        }
        ImGui::EndChild();
        const ImVec2 shownMin = ImGui::GetItemRectMin();
        const ImVec2 shownMax = ImGui::GetItemRectMax();
        {
            // відпустили над порожнім місцем правого списку -> у кінець HUD
            HudDragPayload dropped{ 0, -1 };
            if (droppedHere(dropped)) {
                request = (dropped.fromRow >= 0) ? Request::Move : Request::Insert;
                requestItem = static_cast<HudItem>(dropped.item);
                requestFrom = dropped.fromRow;
                requestTo = shownCount;
            }
        }
        ImGui::EndGroup();

        // рядок тягнули в попередньому кадрі, а зараз кнопку відпущено поза правим списком
        // -> прибрати цей рядок з HUD
        if (request == Request::None && hudConfigDragRow >= 0 && draggedRowNow < 0 &&
            !ImGui::IsMouseHoveringRect(shownMin, shownMax, false)) {
            request = Request::Remove;
            requestFrom = hudConfigDragRow;
        }
        hudConfigDragRow = draggedRowNow;

        bool changed = false;

        // --- Масштаб і прозорість ---
        // true, коли повзунок відпустили
        auto sliderRow = [&](const char* label, const char* id, float* value, float lo, float hi, const char* format) {
            ImGui::BeginGroup();
            ImGui::AlignTextToFramePadding();
            ImGui::TextUnformatted(label);
            ImGui::SameLine();
            ImGui::SetNextItemWidth(listW - ImGui::CalcTextSize(label).x - imStyle.ItemSpacing.x);
            ImGui::SliderFloat(id, value, lo, hi, format, ImGuiSliderFlags_AlwaysClamp);
            const bool released = ImGui::IsItemDeactivatedAfterEdit();
            ImGui::EndGroup();
            return released;
        };
        if (sliderRow("Scale", "##HudScale", &style.scale, HUD_SCALE_MIN, HUD_SCALE_MAX, "x%.2f")) {
            changed = true;
        }
        style.scale = std::round(style.scale * 20.0f) / 20.0f;   // крок 0.05: менше різних розмірів шрифту
        HelpUi::itemTip("Scale", "Size of the HUD text and spacing.");
        ImGui::SameLine();
        float opacityPercent = style.opacity * 100.0f;
        if (sliderRow("Opacity", "##HudOpacity", &opacityPercent, HUD_OPACITY_MIN * 100.0f, HUD_OPACITY_MAX * 100.0f, "%.0f %%")) {
            changed = true;
        }
        style.opacity = opacityPercent / 100.0f;
        HelpUi::itemTip("Opacity", "Opacity of the HUD background (the text stays solid).");

        ImGui::PushTextWrapPos(0.0f);
        ImGui::TextDisabled("To move the HUD: hold Alt and drag it with the middle mouse button. It snaps to the edges and to the centre.");
        ImGui::PopTextWrapPos();

        // --- Кнопки ---
        if (ImGui::Button("Reset to default")) {
            session.hudItems = defaultHudItems();
            session.hudStyle = HudStyle{};
            changed = true;
        }
        HelpUi::itemTip("Reset HUD", "Only v and w, top-left corner, scale x1, default opacity.");
        ImGui::SameLine(ImGui::GetWindowContentRegionMax().x - 80.0f);
        if (ImGui::Button("Close", ImVec2(80.0f, 0.0f))) {
            showHudConfigWindow = false;
        }

        switch (request) {
            case Request::Insert: insertHudItem(session.hudItems, requestItem, requestTo); changed = true; break;
            case Request::Move:   moveHudRow(session.hudItems, requestFrom, requestTo);    changed = true; break;
            case Request::Remove: removeHudRow(session.hudItems, requestFrom);             changed = true; break;
            case Request::None:   break;
        }
        if (changed) {
            saveSessionSettings(scene, editor, camera, session);
        }
    }
    ImGui::End();
}
