#include "GuiManager.h"
#include "GuiManagerInternal.h"
#include "HelpUi.h"

using namespace GuiInternal;

// pie-меню: до восьми команд довкола курсора (математика в model/PieMenu.h)
// це popup ImGui на все вікно без фону, тому панелі під ним мишу не отримують

void GuiManager::setPieKey(Action trigger, bool pressed, bool down) {
    for (PieKey& key : pieKeys) {
        if (key.trigger == trigger) {
            key.pressed = pressed;
            key.down = down;
            return;
        }
    }
    pieKeys.push_back(PieKey{ trigger, pressed, down });
}

void GuiManager::cameraCenterOnTarget(Scene* scene, Camera2D& camera, SessionContext& session) {
    if (!scene || !scene->targetPoint || !scene->targetPoint->active) return;
    camera.centerOn(scene->targetPoint->entityPos);
    camera.followRobot = false; // інакше камера одразу повернулася б до робота
    session.statusLog.info("Camera centered on target");
}

void GuiManager::cameraFitRoute(Scene* scene, Camera2D& camera, SessionContext& session) {
    if (!scene || scene->mission.empty()) return;
    glm::vec2 minBounds = scene->mission.pointPos(0);
    glm::vec2 maxBounds = minBounds;
    for (const Waypoint& point : scene->mission.points) {
        minBounds = glm::min(minBounds, point.pos);
        maxBounds = glm::max(maxBounds, point.pos);
    }
    camera.fit(frameRectAround(minBounds, maxBounds), 36.0f);
    camera.followRobot = false;
    session.statusLog.info("Camera fit to route");
}

void GuiManager::cameraZoomActual(Camera2D& camera, SessionContext& session) {
    camera.setZoom(1.0f); // центр вигляду лишається на місці
    session.statusLog.info("Zoom 100 %");
}

void GuiManager::renderPieMenu(GLFWwindow* window, std::unique_ptr<Scene>& sceneOwner, MapEditor* editor, FixedStepper& stepper,
                               Camera2D& camera, SessionContext& session, AppState& currentState, float topY, float bottomY) {
    const char* popupName = "##PieMenu";
    ImGuiIO& io = ImGui::GetIO();
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    const unsigned modeBit = pieModeOf(currentState);

    auto keyOf = [this](Action trigger) {
        for (const PieKey& key : pieKeys) {
            if (key.trigger == trigger) return key;
        }
        return PieKey{};
    };

    // --- 1. Відкриття: клавіша або пункт меню ---
    if (!pie.gesture.open) {
        const PieDef* wanted = pieOpenRequest;
        const bool fromMenu = wanted != nullptr;
        pieOpenRequest = nullptr;
        // не відкриваємо в полі введення, поверх іншого popup, посеред перетягування
        // і поки йде запуск експерименту
        const bool busy = io.WantTextInput || ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId) || ImGui::IsAnyMouseDown()
                       || experimentsPage.running();
        // курсор має бути у вікні програми, нижче рядка меню і вище рядка стану
        ImVec2 at = io.MousePos;
        const bool cursorOk = ImGui::IsMousePosValid(&at) && at.x >= viewport->Pos.x && at.x < viewport->Pos.x + viewport->Size.x
                           && at.y >= topY && at.y < bottomY;
        for (const PieDef* def : allPieDefs()) {
            if ((def->modes & modeBit) == 0) continue;
            if (keyOf(def->trigger).pressed) wanted = def;
        }
        if (wanted && (wanted->modes & modeBit) != 0 && !busy && cursorOk) {
            pie = PieSession{};
            pie.def = wanted;
            pie.gesture.open = true;
            pie.needPlace = true;
            // з пункту меню клавішу ніхто не тримає: одразу чекаємо клацання
            pie.gesture.clickMode = fromMenu;
            pie.centerX = pie.openX = at.x;
            pie.centerY = pie.openY = at.y;
            ImGui::OpenPopup(popupName);
        }
    }

    // --- 2. Відкрите меню ---
    Action runAction = Action::Count;
    std::function<void()> runCommand;
    if (pie.gesture.open && pie.def) {
        ImGui::SetNextWindowPos(viewport->Pos, ImGuiCond_Always);
        ImGui::SetNextWindowSize(viewport->Size, ImGuiCond_Always);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
        ImGui::PushStyleVar(ImGuiStyleVar_PopupBorderSize, 0.0f);
        const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoMove |
                                       ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav;
        if (ImGui::BeginPopup(popupName, flags)) {
            struct Shown {
                bool filled = false;
                std::string label;
                std::string keyText;
                bool enabled = false;
                bool toggle = false; // перемикач або значення вибору: ліворуч лампочка стану
                bool on = false;
                bool current = false; // поточне значення вибору: вибрати не можна, але малюється звичайним
                Action action = Action::Count;
                int command = -1;    // номер у списку команд палітри
                float width = 0.0f;
                PieRect box;
            };
            std::vector<PaletteCommand> commands = buildPaletteCommands(window, sceneOwner, editor, stepper, camera, session, currentState);
            Shown shown[PIE_SLOT_COUNT];
            for (const PieItem& item : pie.def->items) {
                Shown& s = shown[static_cast<int>(item.slot)];
                s.filled = true;
                s.label = pieItemLabel(item);
                if (item.action != Action::Count) {
                    s.action = item.action;
                    s.keyText = actionKeyText(item.action);
                    s.enabled = true;
                    for (const PaletteCommand& cmd : commands) {
                        if (cmd.action == item.action) s.enabled = cmd.entry.enabled; // доступність як у палітрі
                    }
                    if (item.action == Action::ToggleInterface) { s.toggle = true; s.on = !showUi; }
                    if (item.action == Action::ToggleFullscreen) { s.toggle = true; s.on = session.fullscreen; }
                    // інструменти редактора: лампочка горить у поточного
                    if (editor) {
                        const bool create = editor->currentTool == EditorTool::Create;
                        if (item.action == Action::ToolSelect) { s.toggle = true; s.on = editor->currentTool == EditorTool::Select; }
                        if (item.action == Action::ToolRectangle) { s.toggle = true; s.on = create && editor->spawnObjectType == 1; }
                        if (item.action == Action::ToolCircle) { s.toggle = true; s.on = create && editor->spawnObjectType == 0; }
                        if (item.action == Action::ToolSpawn) { s.toggle = true; s.on = editor->currentTool == EditorTool::PlaceSpawn; }
                        if (item.action == Action::ToolWaypoint) { s.toggle = true; s.on = editor->currentTool == EditorTool::PlaceWaypoint; }
                    }
                } else {
                    const std::string id = menuCommandId(item.category, item.name);
                    for (size_t i = 0; i < commands.size(); ++i) {
                        if (commands[i].entry.id != id) continue;
                        s.command = static_cast<int>(i);
                        s.enabled = commands[i].entry.enabled;
                        s.toggle = item.choice || !commands[i].entry.stateText.empty();
                        s.on = commandStateOn(commands[i].entry.stateText);
                        s.current = item.choice && commands[i].entry.stateText == "current";
                    }
                    // команди в цьому режимі немає: місце лишається, але сіре
                }
            }

            // розміри від розміру шрифту
            const float em = ImGui::GetFontSize();
            const float lineH = ImGui::GetTextLineHeight();
            const float padX = em * 0.7f;
            const float padY = em * 0.42f;
            const float markW = lineH * 0.55f + em * 0.55f; // лампочка перемикача і проміжок після неї
            const float boxH = lineH + padY * 2.0f;
            const float radius = std::max(84.0f, em * 6.2f);
            const float deadZone = em * 1.3f;
            for (int i = 0; i < PIE_SLOT_COUNT; ++i) {
                Shown& s = shown[i];
                if (!s.filled) continue;
                s.width = padX * 2.0f + ImGui::CalcTextSize(s.label.c_str()).x + (s.toggle ? markW : 0.0f)
                        + (s.keyText.empty() ? 0.0f : em * 0.9f + ImGui::CalcTextSize(s.keyText.c_str()).x);
            }
            // кутовому підпису потрібна ширина бічного (W або E), якщо той є
            auto boxOf = [&shown, radius, boxH](int i, float cx, float cy) {
                const Shown& side = shown[static_cast<int>(pieSideSlot(static_cast<PieSlot>(i)))];
                return pieBoxRect(static_cast<PieSlot>(i), cx, cy, radius, shown[i].width, boxH, side.filled ? side.width : 0.0f);
            };
            std::vector<PieRect> atZero;
            for (int i = 0; i < PIE_SLOT_COUNT; ++i) {
                if (shown[i].filled) atZero.push_back(boxOf(i, 0.0f, 0.0f));
            }

            // перший кадр: біля краю вікна зсуваємо центр, щоб усі підписи було видно
            // курсор не рухаємо: вибрана та команда, в чий бік від центра він лежить
            if (pie.needPlace) {
                pie.needPlace = false;
                const PieRect area{ viewport->Pos.x + 8.0f, topY + 8.0f, viewport->Size.x - 16.0f, bottomY - topY - 16.0f };
                const PieVec placed = pieClampCenter(pie.centerX, pie.centerY, area, atZero, deadZone);
                pie.centerX = placed.x;
                pie.centerY = placed.y;
            }
            const ImVec2 center(pie.centerX, pie.centerY);
            for (int i = 0; i < PIE_SLOT_COUNT; ++i) {
                if (shown[i].filled) shown[i].box = boxOf(i, center.x, center.y);
            }

            // підпис під курсором, інакше сектор за напрямком від центра
            ImVec2 mouse = io.MousePos;
            const bool mouseValid = ImGui::IsMousePosValid(&mouse);
            const float dx = mouseValid ? mouse.x - center.x : 0.0f;
            const float dy = mouseValid ? mouse.y - center.y : 0.0f;
            // зрушив = далі 6 px від місця відкриття (тремтіння руки не рахуємо)
            if (mouseValid && (std::fabs(mouse.x - pie.openX) > 6.0f || std::fabs(mouse.y - pie.openY) > 6.0f)) pie.cursorMoved = true;
            int pointed = -1;
            if (mouseValid) {
                for (int i = 0; i < PIE_SLOT_COUNT; ++i) {
                    if (shown[i].filled && shown[i].box.contains(mouse.x, mouse.y)) pointed = i;
                }
            }
            if (pointed < 0) pointed = pieSlotAt(dx, dy, deadZone);
            const int hovered = (pointed >= 0 && shown[pointed].filled && shown[pointed].enabled) ? pointed : -1;

            const PieKey key = keyOf(pie.def->trigger);
            const bool focusLost = glfwGetWindowAttrib(window, GLFW_FOCUSED) != GLFW_TRUE;
            PieFrameInput in;
            in.keyDown = key.down;
            in.dt = io.DeltaTime;
            in.hovered = hovered;
            in.moved = pie.cursorMoved;
            in.click = ImGui::IsMouseClicked(ImGuiMouseButton_Left);
            // клавішу натиснули вдруге, коли меню вже чекало клацання: закрити
            in.cancel = ImGui::IsMouseClicked(ImGuiMouseButton_Right) || focusLost || (pie.gesture.clickMode && key.down && !pie.prevKeyDown);
            pie.prevKeyDown = key.down;
            const PieOutcome outcome = pieStep(pie.gesture, in);

            if (outcome == PieOutcome::Run && pie.gesture.chosen >= 0) {
                const Shown& s = shown[pie.gesture.chosen];
                if (s.action != Action::Count) runAction = s.action;
                else if (s.command >= 0) runCommand = commands[static_cast<size_t>(s.command)].run;
            }

            if (outcome == PieOutcome::Open) {
                ImDrawList* dl = ImGui::GetWindowDrawList();
                const ImU32 ringCol = ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.55f));
                const ImU32 ringBack = ImGui::GetColorU32(ImVec4(0.0f, 0.0f, 0.0f, 0.45f));
                const ImU32 accent = ImGui::GetColorU32(UiTheme::ColorAccent);
                const ImVec4 textCol = ImGui::GetStyle().Colors[ImGuiCol_Text];
                const ImVec4 dimCol = ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];

                // кільце в центрі = мертва зона, дуга показує напрямок курсора
                dl->AddCircle(center, deadZone, ringBack, 48, 5.0f);
                dl->AddCircle(center, deadZone, ringCol, 48, 2.0f);
                if (pointed >= 0) {
                    const PieVec dir = pieSlotDirection(static_cast<PieSlot>(pointed));
                    const float angle = std::atan2(dir.y, dir.x);
                    dl->PathArcTo(center, deadZone, angle - 0.39f, angle + 0.39f, 12); // 0.39 рад = половина сектора 45°
                    dl->PathStroke(hovered >= 0 ? accent : ringCol, ImDrawFlags_None, 5.0f);
                }
                // назва меню над кільцем, з темною підкладкою (карта буває світлою)
                {
                    const ImVec2 size = ImGui::CalcTextSize(pie.def->title.c_str());
                    const ImVec2 at(center.x - size.x * 0.5f, center.y - deadZone - lineH - 8.0f);
                    dl->AddRectFilled(ImVec2(at.x - 6.0f, at.y - 2.0f), ImVec2(at.x + size.x + 6.0f, at.y + lineH + 2.0f), ringBack, 4.0f);
                    dl->AddText(at, ImGui::GetColorU32(textCol), pie.def->title.c_str());
                }

                for (int i = 0; i < PIE_SLOT_COUNT; ++i) {
                    const Shown& s = shown[i];
                    if (!s.filled) continue;
                    const bool hot = (i == hovered);
                    const ImVec2 bmin(s.box.x, s.box.y);
                    const ImVec2 bmax(s.box.x + s.box.w, s.box.y + s.box.h);
                    const bool plain = s.enabled || s.current;
                    if (hot) {
                        dl->AddRectFilled(bmin, bmax, ImGui::GetColorU32(ImVec4(0.20f, 0.38f, 0.62f, 0.98f)), 5.0f);
                        dl->AddRect(bmin, bmax, accent, 5.0f, ImDrawFlags_None, 2.0f);
                    } else if (plain) {
                        dl->AddRectFilled(bmin, bmax, ImGui::GetColorU32(ImVec4(0.10f, 0.10f, 0.12f, 0.94f)), 5.0f);
                        dl->AddRect(bmin, bmax, ImGui::GetColorU32(ImVec4(1.0f, 1.0f, 1.0f, 0.22f)), 5.0f, ImDrawFlags_None, 1.0f);
                    } else {
                        dl->AddRectFilled(bmin, bmax, ImGui::GetColorU32(ImVec4(0.07f, 0.07f, 0.08f, 0.94f)), 5.0f);
                    }

                    float x = bmin.x + padX;
                    const float textY = bmin.y + padY;
                    const ImU32 dimU32 = ImGui::GetColorU32(ImVec4(dimCol.x, dimCol.y, dimCol.z, dimCol.w * (plain ? 1.0f : 0.8f)));
                    const ImU32 labelCol = plain ? ImGui::GetColorU32(textCol) : dimU32;
                    if (s.toggle) {
                        const ImVec2 dot(x + lineH * 0.275f, textY + lineH * 0.5f);
                        if (s.on) dl->AddCircleFilled(dot, lineH * 0.27f, !plain ? dimU32 : (hot ? ImGui::GetColorU32(textCol) : accent), 16);
                        else dl->AddCircle(dot, lineH * 0.21f, dimU32, 16, 1.2f);
                        x += markW;
                    }
                    dl->AddText(ImVec2(x, textY), labelCol, s.label.c_str());
                    if (!s.keyText.empty()) {
                        const float keyW = ImGui::CalcTextSize(s.keyText.c_str()).x;
                        dl->AddText(ImVec2(bmax.x - padX - keyW, textY), dimU32, s.keyText.c_str());
                    }
                }
            } else {
                ImGui::CloseCurrentPopup();
            }
            ImGui::EndPopup();
        } else {
            // popup закрили ззовні (Esc, дія MenuClose)
            pie.gesture.open = false;
        }
        ImGui::PopStyleVar(2);
    }

    // поки меню відкрите, інші клавіші не працюють
    ActionInput::setExclusive(pie.gesture.open);

    // виконуємо після закриття меню
    if (runAction != Action::Count) {
        ActionInput::trigger(runAction);
    } else if (runCommand) {
        runCommand();
    }
}
