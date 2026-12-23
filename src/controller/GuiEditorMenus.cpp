// контекстне меню і меню Add редактора карти (правила рядків у model/EditorMenus.h)
#include "GuiManager.h"
#include "GuiManagerInternal.h"
#include "HelpUi.h"
#include "../model/EditorMenus.h"

using namespace GuiInternal;

// усе під точкою карти, згори донизу: точки маршруту, робот, спавн, перешкоди, межа арени
std::vector<GuiManager::PileItem> GuiManager::editorObjectsAt(Scene* scene, const glm::vec2& pos) const {
    std::vector<PileItem> items;
    if (!scene) return items;
    Robot* robot = scene->getRobot();
    Environment* env = scene->getEnvironmentPointer();
    for (int i = scene->mission.size() - 1; i >= 0; --i) {
        if (glm::distance(pos, scene->mission.pointPos(i)) <= 15.0f) items.push_back(PileItem{ 0, i, nullptr, "[Waypoint] #" + std::to_string(i + 1) });
    }
    if (robot && robot->containsPoint(pos)) items.push_back(PileItem{ 1, -1, robot, "[Robot]" });
    if (robot && spawnMarkerContains(robot->startPos, robot->getRadius(), pos)) items.push_back(PileItem{ 2, -1, nullptr, "[Spawn] Point" });
    if (env) {
        const auto& obstacles = env->getObstacles();
        for (int i = static_cast<int>(obstacles.size()) - 1; i >= 0; --i) {
            if (!obstacles[static_cast<size_t>(i)]->containsPoint(pos)) continue;
            const bool isCircle = (dynamic_cast<const CircleObstacle*>(obstacles[static_cast<size_t>(i)].get()) != nullptr);
            items.push_back(PileItem{ 3, -1, obstacles[static_cast<size_t>(i)].get(),
                                      std::string(isCircle ? "[Circle]" : "[Rect]") + " Obstacle #" + std::to_string(i + 1) });
        }
        if (env->containsPoint(pos)) items.push_back(PileItem{ 3, -1, env, "[Arena] Bounds" });
    }
    return items;
}

// вибране в редакторі тим самим записом (kind -1 = нічого не вибрано)
GuiManager::PileItem GuiManager::editorSelectionItem(Scene* scene, MapEditor* editor) const {
    PileItem item;
    item.kind = -1;
    if (!scene || !editor) return item;
    Robot* robot = scene->getRobot();
    Environment* env = scene->getEnvironmentPointer();
    Entity* entity = editor->getSelectedEntity();
    if (entity && entity == robot) {
        item = PileItem{ 1, -1, robot, "[Robot]" };
    } else if (entity && entity == env) {
        item = PileItem{ 3, -1, env, "[Arena] Bounds" };
    } else if (entity) {
        item = PileItem{ 3, -1, entity, "Obstacle" };
        if (env) {
            const auto& obstacles = env->getObstacles();
            for (size_t i = 0; i < obstacles.size(); ++i) {
                if (obstacles[i].get() != entity) continue;
                const bool isCircle = (dynamic_cast<const CircleObstacle*>(entity) != nullptr);
                item.label = std::string(isCircle ? "[Circle]" : "[Rect]") + " Obstacle #" + std::to_string(i + 1);
            }
        }
    } else if (editor->isSpawnSelected()) {
        item = PileItem{ 2, -1, nullptr, "[Spawn] Point" };
    } else if (scene->mission.validIndex(scene->mission.selectedIndex)) {
        item = PileItem{ 0, scene->mission.selectedIndex, nullptr, "[Waypoint] #" + std::to_string(scene->mission.selectedIndex + 1) };
    }
    return item;
}

bool GuiManager::samePileItem(const PileItem& a, const PileItem& b) {
    if (a.kind != b.kind || a.kind < 0) return false;
    if (a.kind == 0) return a.index == b.index;
    if (a.kind == 3) return a.entity == b.entity;
    return true; // робот і спавн по одному
}

// поки меню відкрите, об'єкт могли видалити клавішею
bool GuiManager::pileItemAlive(Scene* scene, const PileItem& item) {
    if (!scene) return false;
    if (item.kind == 0) return scene->mission.validIndex(item.index);
    if (item.kind == 1 || item.kind == 2) return scene->getRobot() != nullptr;
    if (item.kind != 3) return false;
    Environment* env = scene->getEnvironmentPointer();
    if (!env) return false;
    if (item.entity == env) return true;
    for (const auto& obstacle : env->getObstacles()) {
        if (obstacle.get() == item.entity) return true;
    }
    return false;
}

void GuiManager::selectPileItem(Scene* scene, MapEditor* editor, const PileItem& item) {
    if (item.kind == 0) {
        editor->clearSelection();
        scene->mission.selectedIndex = item.index;
    } else if (item.kind == 2) {
        editor->selectSpawn();
        scene->mission.selectedIndex = -1;
    } else if (item.kind == 1 || item.kind == 3) {
        editor->setSelectedEntity(item.entity);
        scene->mission.selectedIndex = -1;
    }
}

// контекстне меню: об'єкт стає вибраним, далі та сама дія реєстру, що й від клавіші
// allowOpen = false під час Move to...: там права кнопка скасовує
void GuiManager::updateEditorContextMenu(Scene* scene, MapEditor* editor, const Camera2D& camera, SessionContext& session, bool allowOpen) {
    const char* menuName = "##EditorContextMenu";
    ImGuiIO& io = ImGui::GetIO();
    Robot* robot = scene->getRobot();
    Environment* env = scene->getEnvironmentPointer();
    if (!robot || !env) return;

    auto kindOf = [env](const PileItem& item) {
        if (item.kind == 0) return EditorObjectKind::Waypoint;
        if (item.kind == 1) return EditorObjectKind::Robot;
        if (item.kind == 2) return EditorObjectKind::Spawn;
        if (item.kind == 3) return item.entity == env ? EditorObjectKind::Arena : EditorObjectKind::Obstacle;
        return EditorObjectKind::None;
    };
    auto placeOf = [](const PileItem& item) {
        if (item.kind == 0) return PlaceRef{ PlaceKind::Waypoint, item.index };
        if (item.kind == 1) return PlaceRef{ PlaceKind::Robot, -1 };
        if (item.kind == 2) return PlaceRef{ PlaceKind::Spawn, -1 };
        return PlaceRef{};
    };

    // io.WantCaptureMouse тут питати не можна: поки відкритий будь-який popup, він true,
    // а праве клацання поруч має відкрити меню заново. Тому HoveredWindow + межі карти
    const ImVec2 mouse = io.MousePos;
    const bool selfOpen = ImGui::IsPopupOpen(menuName);
    const bool overMap = ImGui::IsMousePosValid(&mouse) && ImGui::GetCurrentContext()->HoveredWindow == nullptr
                      && mouse.x >= centralViewportRect.x && mouse.x <= centralViewportRect.x + centralViewportRect.w
                      && mouse.y >= centralViewportRect.y && mouse.y <= centralViewportRect.y + centralViewportRect.h;
    // чуже відкрите меню (палітра, pie, список) це клацання тільки закриває
    if (allowOpen && overMap && ImGui::IsMouseClicked(ImGuiMouseButton_Right) && !ImGui::IsMouseDown(ImGuiMouseButton_Left)
        && (!popupAtFrameStart || selfOpen)) {
        editorContext.world = camera.screenToWorld(glm::vec2(mouse.x, mouse.y));
        editorContext.under = editorObjectsAt(scene, editorContext.world);
        editorContext.target = PileItem{};
        editorContext.target.kind = -1;
        // вибраний об'єкт має перевагу над тим, що лежить зверху
        const PileItem selected = editorSelectionItem(scene, editor);
        for (const PileItem& item : editorContext.under) {
            if (samePileItem(item, selected)) editorContext.target = item;
        }
        if (editorContext.target.kind < 0 && !editorContext.under.empty()) editorContext.target = editorContext.under.front();
        ImGui::OpenPopup(menuName);
    }

    ContextCommand chosen = ContextCommand::Separator;
    bool haveChoice = false;
    int pick = -1; // рядок підменю Under The Cursor
    PileItem selected;
    selected.kind = -1;
    PlaceRef targetPlace;
    glm::vec2 dest(0.0f);
    if (ImGui::BeginPopup(menuName)) {
        const bool hasTarget = editorContext.target.kind >= 0;
        if (hasTarget && !pileItemAlive(scene, editorContext.target)) {
            // об'єкт зник, поки меню було відкрите
            ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
            return;
        }
        selected = editorSelectionItem(scene, editor);
        // куди Move ... Here: об'єкт-місце під курсором (точно на нього) або точка клацання
        dest = editor->applySnap(editorContext.world, env);
        if (hasTarget) targetPlace = placeOf(editorContext.target);
        if (targetPlace.valid()) scene->placePosition(targetPlace, dest);

        ContextMenuInput in;
        in.target = kindOf(editorContext.target);
        in.selected = kindOf(selected);
        in.selectedName = selected.label;
        in.sameObject = hasTarget && samePileItem(editorContext.target, selected);
        in.pointInArena = scene->insideArena(dest);

        if (hasTarget) ImGui::TextDisabled("%s", editorContext.target.label.c_str());
        else ImGui::TextDisabled("Empty place (%.0f, %.0f)", dest.x, dest.y);
        ImGui::Separator();
        for (const ContextRow& row : buildContextMenu(in)) {
            if (row.command == ContextCommand::Separator) {
                ImGui::Separator();
                continue;
            }
            const std::string keyText = row.action != Action::Count ? actionKeyText(row.action) : std::string();
            if (ImGui::MenuItem(row.label.c_str(), keyText.empty() ? nullptr : keyText.c_str(), false, row.enabled)) {
                chosen = row.command;
                haveChoice = true;
            }
        }
        if (editorContext.under.size() >= 2) {
            ImGui::Separator();
            if (ImGui::BeginMenu("Under The Cursor")) {
                for (size_t i = 0; i < editorContext.under.size(); ++i) {
                    const PileItem& item = editorContext.under[i];
                    ImGui::PushID(static_cast<int>(i));
                    if (pileItemAlive(scene, item) && ImGui::MenuItem(item.label.c_str(), nullptr, samePileItem(item, selected))) {
                        pick = static_cast<int>(i);
                    }
                    ImGui::PopID();
                }
                ImGui::EndMenu();
            }
        }
        ImGui::EndPopup();
    }

    if (pick >= 0) {
        selectPileItem(scene, editor, editorContext.under[static_cast<size_t>(pick)]);
        return;
    }
    if (!haveChoice) return;

    const PileItem target = editorContext.target;
    // робот, спавн і точка маршруту: функціями Scene, перешкода: серединою в цю точку
    auto moveHere = [&](const PileItem& item, bool withHeading) {
        const PlaceRef what = placeOf(item);
        bool moved = false;
        if (what.valid()) {
            moved = (targetPlace.valid() && targetPlace != what) ? scene->movePlaceTo(what, targetPlace, withHeading)
                                                                 : scene->movePlaceToPoint(what, dest);
            if (moved && what.kind == PlaceKind::Spawn) session.mapDirty = true; // спавн зберігається у файлі карти
        } else if (item.kind == 3 && item.entity != env) {
            moved = editor->moveObstacleCenterTo(scene, item.entity, dest);
            if (moved) session.mapDirty = true;
        }
        if (!moved) {
            session.statusLog.warning(item.label + " cannot be moved there");
            return;
        }
        char where[64];
        std::snprintf(where, sizeof(where), "(%.0f, %.0f)", dest.x, dest.y);
        session.statusLog.info(item.label + " moved to " + (targetPlace.valid() ? placeName(targetPlace) : std::string(where))
                               + (withHeading ? " (place and heading)" : ""));
    };

    switch (chosen) {
        case ContextCommand::MoveSelectedHere:
            moveHere(selected, false);
            break;
        case ContextCommand::MoveSelectedHereHeading:
            moveHere(selected, true);
            break;
        case ContextCommand::MoveRobotHere:
            moveHere(PileItem{ 1, -1, robot, "[Robot]" }, false);
            break;
        case ContextCommand::MoveSpawnHere:
            moveHere(PileItem{ 2, -1, nullptr, "[Spawn] Point" }, false);
            break;
        case ContextCommand::Select:
            selectPileItem(scene, editor, target);
            break;
        case ContextCommand::MoveTo:
            selectPileItem(scene, editor, target);
            movePick = MovePick{};
            movePick.active = true;
            movePick.source = placeOf(target);
            session.statusLog.info("Move " + placeName(movePick.source) + ": pick the target on the map or in the Objects list");
            break;
        case ContextCommand::Duplicate:
            selectPileItem(scene, editor, target);
            ActionInput::trigger(Action::EditorDuplicate);
            break;
        case ContextCommand::Frame:
            selectPileItem(scene, editor, target);
            ActionInput::trigger(Action::EditorFrame);
            break;
        case ContextCommand::Delete:
            selectPileItem(scene, editor, target);
            ActionInput::trigger(Action::EditorDelete);
            break;
        case ContextCommand::Deselect:
            editor->clearSelection();
            scene->mission.selectedIndex = -1;
            break;
        case ContextCommand::FitArena:
            ActionInput::trigger(Action::CameraFit);
            break;
        case ContextCommand::Separator:
            break;
    }
}

// меню Add: об'єкт з'являється там, де був курсор при відкритті меню,
// якщо курсор не над картою - посередині видимої частини карти
void GuiManager::updateEditorAddMenu(Scene* scene, MapEditor* editor, const Camera2D& camera, SessionContext& session) {
    const char* menuName = "##EditorAddMenu";
    ImGuiIO& io = ImGui::GetIO();
    Environment* env = scene->getEnvironmentPointer();
    if (!env) return;

    if (!io.WantTextInput && !popupAtFrameStart && ActionInput::uiPressed(Action::EditorAddMenu)) editorAdd.openRequest = true;
    if (movePick.active) editorAdd.openRequest = false; // під час Move to... меню не відкриваємо
    // запит із меню Edit чекає кадр, поки те меню закриється
    if (editorAdd.openRequest && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopupId)) {
        editorAdd.openRequest = false;
        const ImVec2 mouse = io.MousePos;
        editorAdd.atCursor = ImGui::IsMousePosValid(&mouse) && !io.WantCaptureMouse
                          && mouse.x >= centralViewportRect.x && mouse.x <= centralViewportRect.x + centralViewportRect.w
                          && mouse.y >= centralViewportRect.y && mouse.y <= centralViewportRect.y + centralViewportRect.h;
        editorAdd.screen = editorAdd.atCursor ? glm::vec2(mouse.x, mouse.y)
                         : glm::vec2(centralViewportRect.x + centralViewportRect.w * 0.5f, centralViewportRect.y + centralViewportRect.h * 0.5f);
        editorAdd.world = camera.screenToWorld(editorAdd.screen);
        editorAdd.query[0] = '\0';
        editorAdd.selected = 0;
        ImGui::OpenPopup(menuName);
    }

    // біля курсора місце вибирає ImGui, посередині карти ставимо самі
    if (!editorAdd.atCursor) ImGui::SetNextWindowPos(ImVec2(editorAdd.screen.x, editorAdd.screen.y), ImGuiCond_Appearing, ImVec2(0.5f, 0.3f));
    ImGui::SetNextWindowSize(ImVec2(std::max(250.0f, ImGui::GetFontSize() * 17.0f), 0.0f), ImGuiCond_Always);
    int chosen = -1;
    if (ImGui::BeginPopup(menuName, ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoSavedSettings)) {
        const glm::vec2 pos = editor->applySnap(editorAdd.world, env);
        const bool inArena = scene->insideArena(pos);
        ImGui::TextDisabled("Add at (%.0f, %.0f)", pos.x, pos.y);

        // поле пошуку тримає клавіатуру, поки меню відкрите
        ImGui::SetNextItemWidth(-1.0f);
        if (ImGui::IsWindowAppearing() || !ImGui::IsAnyItemActive()) ImGui::SetKeyboardFocusHere();
        if (ImGui::InputTextWithHint("##AddQuery", "Type to filter", editorAdd.query, sizeof(editorAdd.query))) editorAdd.selected = 0;

        const std::vector<AddItem>& items = addMenuItems();
        const std::vector<size_t> order = filterAddItems(editorAdd.query);
        const int count = static_cast<int>(order.size());
        if (count > 0) {
            if (ActionInput::uiPressed(Action::PaletteNext, true)) editorAdd.selected = (editorAdd.selected + 1) % count;
            if (ActionInput::uiPressed(Action::PalettePrev, true)) editorAdd.selected = (editorAdd.selected + count - 1) % count;
            editorAdd.selected = std::max(0, std::min(editorAdd.selected, count - 1));
        } else {
            editorAdd.selected = 0;
        }
        const bool closeKey = ActionInput::uiPressed(Action::PaletteClose);
        const bool runKey = ActionInput::uiPressed(Action::PaletteRun);

        if (count == 0) ImGui::TextDisabled("Nothing found");
        const ImVec4 dimCol = ImGui::GetStyle().Colors[ImGuiCol_TextDisabled];
        for (int row = 0; row < count; ++row) {
            const AddItem& item = items[order[static_cast<size_t>(row)]];
            // точку маршруту поза ареною не ставимо
            const bool enabled = item.kind != AddKind::Waypoint || inArena;
            ImGui::PushID("add");
            ImGui::PushID(row);
            ImGui::BeginDisabled(!enabled);
            const bool clicked = ImGui::Selectable(item.name, row == editorAdd.selected);
            ImGui::EndDisabled();
            const ImVec2 mouseMove = io.MouseDelta;
            if (ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled) && (mouseMove.x != 0.0f || mouseMove.y != 0.0f)) editorAdd.selected = row;
            if (!enabled) {
                const char* why = "outside the arena";
                const ImVec2 rmin = ImGui::GetItemRectMin();
                const ImVec2 rmax = ImGui::GetItemRectMax();
                ImGui::GetWindowDrawList()->AddText(ImVec2(rmax.x - ImGui::CalcTextSize(why).x - 4.0f, rmin.y), ImGui::GetColorU32(dimCol), why);
            }
            if ((clicked || (runKey && row == editorAdd.selected)) && enabled) chosen = static_cast<int>(order[static_cast<size_t>(row)]);
            ImGui::PopID();
            ImGui::PopID();
        }
        if (count > 0) {
            ImGui::Separator();
            ImGui::PushTextWrapPos(0.0f);
            ImGui::TextDisabled("%s", items[order[static_cast<size_t>(editorAdd.selected)]].detail);
            ImGui::PopTextWrapPos();
        }
        if (chosen >= 0 || closeKey) ImGui::CloseCurrentPopup();
        ImGui::EndPopup();
    }

    if (chosen < 0) return;
    const AddItem& item = addMenuItems()[static_cast<size_t>(chosen)];
    const glm::vec2 pos = editor->applySnap(editorAdd.world, env);
    char where[64];
    std::snprintf(where, sizeof(where), " added at (%.0f, %.0f)", pos.x, pos.y);
    if (item.kind == AddKind::Rectangle || item.kind == AddKind::Circle) {
        // той самий код, що в інструмента Rectangle / Circle
        if (editor->createObstacle(scene, item.kind == AddKind::Rectangle ? 1 : 0, pos)) {
            scene->mission.selectedIndex = -1; // новий об'єкт стає вибраним
            session.mapDirty = true;
            session.statusLog.info(std::string(item.name) + where);
        }
    } else if (item.kind == AddKind::Waypoint && scene->insideArena(pos)) {
        editor->clearSelection();
        scene->addWaypointInEditor(pos);
        scene->mission.selectedIndex = scene->mission.size() - 1;
        session.statusLog.info("Waypoint #" + std::to_string(scene->mission.size()) + where);
    }
}
