#include "MapEditor.h"
#include "LidarProcessor.h"
#include "../model/CircleObstacle.h"
#include "../model/RectObstacle.h"
#include "../model/SpawnMarker.h"
#include <cmath>

glm::vec2 MapEditor::applySnap(const glm::vec2& worldPos, const Environment* env) const {
    if (!snapToGrid || !std::isfinite(snapStep) || snapStep < 1.0f) {
        return worldPos;
    }
    glm::vec2 origin = env ? env->entityPos : glm::vec2(0.0f);
    glm::vec2 rel = worldPos - origin;
    return origin + glm::vec2(
        std::round(rel.x / snapStep) * snapStep,
        std::round(rel.y / snapStep) * snapStep
    );
}

Obstacle* MapEditor::duplicateObstacle(Scene* scene, Obstacle* source, const glm::vec2& offset) {
    if (!scene || !source || !scene->getEnvironmentPointer()) return nullptr;
    Environment* env = scene->getEnvironmentPointer();

    Obstacle* copy = nullptr;
    if (const auto* circle = dynamic_cast<const CircleObstacle*>(source)) {
        copy = new CircleObstacle(circle->entityPos + offset, circle->getRadius());
    } else if (const auto* rect = dynamic_cast<const RectObstacle*>(source)) {
        copy = new RectObstacle(rect->entityPos + offset, rect->getWidth(), rect->getHeight());
    }

    if (copy) {
        copy->style = source->style;
        env->addObstacle(std::unique_ptr<Obstacle>(copy));
        scene->requestGridClear = true;
        selectedEntity = copy;
        spawnSelected = false;
    }
    return copy;
}

Obstacle* MapEditor::createObstacle(Scene* scene, int objectType, const glm::vec2& pos) {
    if (!scene || !scene->getEnvironmentPointer()) return nullptr;
    Obstacle* newObs = nullptr;
    if (objectType == 0) {
        newObs = new CircleObstacle(pos, newCircleRadius);
    } else if (objectType == 1) {
        newObs = new RectObstacle(pos, newRectWidth, newRectHeight);
    }
    if (!newObs) return nullptr;

    newObs->style.mode = static_cast<DrawMode>(newDrawMode);
    newObs->style.lineWidth = newLineWidth;
    newObs->style.fillColor = glm::vec4(newFillColor[0], newFillColor[1], newFillColor[2], newFillColor[3]);
    newObs->style.outlineColor = glm::vec4(newOutlineColor[0], newOutlineColor[1], newOutlineColor[2], newOutlineColor[3]);

    scene->getEnvironmentPointer()->addObstacle(std::unique_ptr<Obstacle>(newObs));
    scene->requestGridClear = true;
    selectedEntity = newObs; // Фокусуємось на створеному об'єкті для редагування
    spawnSelected = false;
    return newObs;
}

bool MapEditor::moveObstacleCenterTo(Scene* scene, Entity* entity, const glm::vec2& pos) {
    glm::vec2 lo(0.0f), hi(0.0f);
    if (!scene || !entity || !entity->getBounds(lo, hi)) return false;
    // entityPos у кола - центр, у прямокутника - кут, тому рахуємо від середини меж
    entity->entityPos += pos - (lo + hi) * 0.5f;
    scene->requestGridClear = true;
    return true;
}

bool MapEditor::update(GLFWwindow* window, Scene* scene, glm::vec2 worldMousePos, bool mouseCapturedByUi) {
    if (!scene) return false;
    bool modifiedMap = false;

    int leftMouseState = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT);
    Environment* env = scene->getEnvironmentPointer();
    Robot* robot = scene->getRobot();

    // Перевіряємо затискання клавіші CTRL
    bool isCtrlPressed = (glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS ||
                          glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS);

    EditorTool effectiveTool = isCtrlPressed ? EditorTool::Select : currentTool;

    // 1. НАТИСКАННЯ МИШІ
    if (leftMouseState == GLFW_PRESS && !wasLeftPressed) {
        wasLeftPressed = true;
        if (mouseCapturedByUi) {
            isDragging = false;
            return false;
        }

        pressOnSelected = false;
        pressWorldPos = worldMousePos;
        // Вже вибраний об'єкт тягнемо першим, навіть коли зверху лежить інший
        // З Ctrl порядок звичайний (Ctrl+ЛКМ копіює перешкоду)
        const int selWp = scene->mission.selectedIndex;
        if (effectiveTool == EditorTool::Select && !isCtrlPressed) {
            if (!selectedEntity && !spawnSelected && scene->mission.validIndex(selWp)
                && glm::distance(worldMousePos, scene->mission.pointPos(selWp)) <= 15.0f) {
                waypointDragging = true;
                dragOffset = scene->mission.pointPos(selWp) - worldMousePos;
                pressOnSelected = true;
            } else if (spawnSelected && robot && spawnMarkerContains(robot->startPos, robot->getRadius(), worldMousePos)) {
                isDragging = true;
                dragOffset = robot->startPos - worldMousePos;
                pressOnSelected = true;
            } else if (selectedEntity && selectedEntity->containsPoint(worldMousePos)) {
                isDragging = true;
                dragOffset = selectedEntity->entityPos - worldMousePos;
                pressOnSelected = true;
            }
        }

        if (pressOnSelected) {
            // Вибір не змінюємо
        }
        else if (effectiveTool == EditorTool::Select) {
            spawnSelected = false;
            const int hitWaypoint = scene->mission.hitTest(worldMousePos);
            scene->mission.selectedIndex = -1;
            if (hitWaypoint >= 0) {
                // Точка маршруту лежить поверх усього, перевіряємо першою
                selectedEntity = nullptr;
                scene->mission.selectedIndex = hitWaypoint;
                waypointDragging = true;
                dragOffset = scene->mission.pointPos(hitWaypoint) - worldMousePos;
            }
            else if (robot && robot->containsPoint(worldMousePos)) {
                // Робот над маркером спавну: клік бере робота
                selectedEntity = robot;
                isDragging = true;
            }
            else if (robot && spawnMarkerContains(robot->startPos, robot->getRadius(), worldMousePos)) {
                // Маркер спавну
                selectedEntity = nullptr;
                spawnSelected = true;
                isDragging = true;
                dragOffset = robot->startPos - worldMousePos;
            }
            else {
                Obstacle* clickedObstacle = nullptr;
                const auto& obstacles = env->getObstacles();
                for (int i = static_cast<int>(obstacles.size()) - 1; i >= 0; --i) {
                    if (obstacles[i]->containsPoint(worldMousePos)) {
                        clickedObstacle = obstacles[i].get();
                        break;
                    }
                }

                if (clickedObstacle) {
                    // Ctrl+ЛКМ у режимі Select: копія перешкоди для перетягування
                    if (isCtrlPressed && currentTool == EditorTool::Select) {
                        Obstacle* copy = duplicateObstacle(scene, clickedObstacle, glm::vec2(0.0f));
                        selectedEntity = copy ? static_cast<Entity*>(copy) : static_cast<Entity*>(clickedObstacle);
                        modifiedMap = (copy != nullptr);
                    } else {
                        selectedEntity = clickedObstacle;
                    }
                    isDragging = true;
                }
                else if (env && env->containsPoint(worldMousePos)) {
                    selectedEntity = env;
                    isDragging = true;
                }
                else {
                    selectedEntity = nullptr; // Клік по порожньому місцю скидає фокус
                }
            }

            if (isDragging && selectedEntity) {
                dragOffset = selectedEntity->entityPos - worldMousePos;
            }
        }
        else if (effectiveTool == EditorTool::PlaceWaypoint) {
            // Додаємо точку в кінець маршруту, поки кнопка натиснута - її можна посунути
            if (scene->insideArena(worldMousePos)) {
                selectedEntity = nullptr;
                spawnSelected = false;
                scene->addWaypointInEditor(applySnap(worldMousePos, env));
                scene->mission.selectedIndex = scene->mission.size() - 1;
                waypointDragging = true;
                dragOffset = glm::vec2(0.0f);
            }
        }
        else if (effectiveTool == EditorTool::PlaceSpawn) {
            // Переносимо спавн, робот лишається на місці
            if (robot) {
                robot->startPos = applySnap(worldMousePos, env);
                selectedEntity = nullptr;
                spawnSelected = true;
                dragOffset = glm::vec2(0.0f);
                isDragging = true;
                modifiedMap = true;
            }
        }
        else {
            // Режим створення об'єктів (працює по кліку, якщо CTRL відпущено)
            if (createObstacle(scene, spawnObjectType, applySnap(worldMousePos, env))) {
                modifiedMap = true;
            }
        }
    }
    // 2. УТРИМАННЯ МИШІ (перетягування)
    else if (leftMouseState == GLFW_PRESS && wasLeftPressed) {
        if (waypointDragging && scene->mission.validIndex(scene->mission.selectedIndex)) {
            // Тягнемо точку маршруту, за межі арени не виходить
            glm::vec2 targetPos = applySnap(worldMousePos + dragOffset, env);
            if (env) {
                targetPos.x = glm::clamp(targetPos.x, env->entityPos.x, env->entityPos.x + env->width);
                targetPos.y = glm::clamp(targetPos.y, env->entityPos.y, env->entityPos.y + env->height);
            }
            scene->moveWaypoint(scene->mission.selectedIndex, targetPos);
        }
        else if (isDragging && spawnSelected && robot) {
            // Тягнемо спавн: змінюється карта, робот стоїть
            glm::vec2 targetPos = applySnap(worldMousePos + dragOffset, env);
            if (glm::distance(robot->startPos, targetPos) > 1e-3f) {
                robot->startPos = targetPos;
                modifiedMap = true;
            }
        }
        else if (isDragging && selectedEntity && effectiveTool == EditorTool::Select) {
            glm::vec2 rawTargetPos = worldMousePos + dragOffset;
            glm::vec2 targetPos = (selectedEntity == env) ? rawTargetPos : applySnap(rawTargetPos, env);
            if (glm::distance(selectedEntity->entityPos, targetPos) > 1e-3f) {
                selectedEntity->entityPos = targetPos;
                scene->requestGridClear = true;
                if (selectedEntity == robot) {
                    // Пересунули робота: спавн і карта не змінюються
                    if (env) {
                        LidarProcessor::updateLidar(*robot, *env);
                    }
                } else {
                    modifiedMap = true;
                }
            }
        }
    }
    // 3. ВІДПУСКАННЯ МИШІ
    else if (leftMouseState == GLFW_RELEASE) {
        // Клік по вибраному без перетягування: просимо список об'єктів під курсором
        if (wasLeftPressed && pressOnSelected && glm::distance(worldMousePos, pressWorldPos) < 1.5f) {
            pileRequested = true;
            pilePos = pressWorldPos;
        }
        pressOnSelected = false;
        wasLeftPressed = false;
        isDragging = false;
        if (waypointDragging && scene->mission.autoOrder) scene->optimizeMissionOrder(); // перераховуємо порядок
        waypointDragging = false;
    }

    return modifiedMap;
}
