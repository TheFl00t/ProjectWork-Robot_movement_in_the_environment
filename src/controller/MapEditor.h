#pragma once

#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include "Scene.h"
#include "../model/Entity.h"

enum class EditorTool {
    Select,
    Create,
    PlaceSpawn, // точка спавну робота
    PlaceWaypoint // точка маршруту
};

class MapEditor {
private:
    Entity* selectedEntity = nullptr;
    glm::vec2 dragOffset = glm::vec2(0.0f);
    bool isDragging = false;
    bool wasLeftPressed = false;
    // Спавн не Entity, тому його вибір - окремий прапорець
    bool spawnSelected = false;
    // Точку маршруту зараз тягнуть мишею
    bool waypointDragging = false;
    // Натиснули у вже вибраний об'єкт (для списку об'єктів під курсором)
    bool pressOnSelected = false;
    glm::vec2 pressWorldPos = glm::vec2(0.0f);
    bool pileRequested = false;
    glm::vec2 pilePos = glm::vec2(0.0f);

public:
    EditorTool currentTool = EditorTool::Select;
    int spawnObjectType = 0; // 0 = Circle, 1 = Rectangle

    // Прив'язка до сітки
    bool snapToGrid = false;
    float snapStep = 20.0f;

    // Конфігурація для створення нових об'єктів
    float newCircleRadius = 40.0f;
    float newRectWidth = 80.0f;
    float newRectHeight = 50.0f;
    int newDrawMode = 2; 
    float newFillColor[4] = { 0.5f, 0.5f, 0.5f, 0.4f };
    float newOutlineColor[4] = { 1.0f, 1.0f, 1.0f, 1.0f };
    float newLineWidth = 1.5f;

    MapEditor() = default;
    ~MapEditor() = default;

    // Прив'язка до кроку сітки від лівого верхнього кута арени
    glm::vec2 applySnap(const glm::vec2& worldPos, const Environment* env) const;

    // Повертає true, якщо геометрія карти змінилась
    bool update(GLFWwindow* window, Scene* scene, glm::vec2 worldMousePos, bool mouseCapturedByUi = false);

    // Дублювання перешкоди зі зсувом (копія або nullptr)
    Obstacle* duplicateObstacle(Scene* scene, Obstacle* source, const glm::vec2& offset = glm::vec2(20.0f, 20.0f));
    
    // Нова перешкода в точці pos (0 = коло, 1 = прямокутник), стає вибраною
    Obstacle* createObstacle(Scene* scene, int objectType, const glm::vec2& pos);
    // Переносимо перешкоду серединою в точку pos
    bool moveObstacleCenterTo(Scene* scene, Entity* entity, const glm::vec2& pos);

    Entity* getSelectedEntity() const { return selectedEntity; }
    void setSelectedEntity(Entity* ent) { selectedEntity = ent; spawnSelected = false; }
    bool isSpawnSelected() const { return spawnSelected; }
    void selectSpawn() { selectedEntity = nullptr; spawnSelected = true; }
    void clearSelection() { selectedEntity = nullptr; spawnSelected = false; }
    // true один раз після кліку по вже вибраному об'єкту
    bool takePileRequest(glm::vec2& pos) {
        if (!pileRequested) return false;
        pileRequested = false;
        pos = pilePos;
        return true;
    }
};