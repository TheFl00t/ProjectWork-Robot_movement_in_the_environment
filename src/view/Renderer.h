#pragma once

#include "../config.h"
#include "ShaderManager.h"
#include "Shader.h"
#include "LidarMesh.h"
#include "../model/IEntityVisitor.h"

class Entity;
class Robot;
class Environment;
class CircleObstacle;
class RectObstacle;
class Line;
class Point;
class PathEntity;
class Mesh;
class TargetPoint;
class NavGrid;

// Параметри сітки (передаємо як дані, щоб View не залежав від Scene)
struct GridOptions {
    bool showGrid = false;
    bool showBlockedCells = false;
    glm::vec4 gridColor{ 1.0f, 1.0f, 1.0f, 0.08f };     // лінії сітки
    glm::vec4 blockedColor{ 1.0f, 0.0f, 0.0f, 0.18f };  // заливка заблокованих комірок
};

// Renderer - відвідувач моделі: кожен visit() малює свій тип об'єкта
class Renderer : public IEntityVisitor {
private:
    ShaderManager* shaderManager;
    Shader* currentShader = nullptr;
    glm::mat4 projection;

    // Лінивий кеш для мешів: View сам створює та оновлює буфери OpenGL для об'єктів Моделі (щоб оптимізувати роботу)
    std::unordered_map<const Entity*, Mesh*> viewMeshCache;
    std::unordered_map<const Robot*, LidarMesh*> lidarMeshCache;
    std::unordered_map<const class PathEntity*, class PathMesh*> pathMeshCache;

    Renderer();
    void internalRender(const Entity* entity, Mesh* mesh);

public:
    static Renderer* getInstance();
    ~Renderer();

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void setShader(Shader* shader);
    void setProjection(const glm::mat4& proj);
    void applyProjectionToAllShaders();
    void clearCache();
    
    // Головний метод для рендеру
    void renderEntity(const Entity* entity);

    // Реалізація IEntityVisitor
    void visit(const Robot& robot) override;
    void visit(const Environment& env) override;
    void visit(const CircleObstacle& circle) override;
    void visit(const RectObstacle& rect) override;
    void visit(const Line& line) override;
    void visit(const Point& point) override;
    void visit(const PathEntity& path) override;
    void visit(const TargetPoint& target) override;

    // Окремі функції для відмальовування конкретних типів об'єктів сцени
    void drawRobot(const Robot* robot);
    void drawEnvironment(const Environment* env);
    void drawCircleObstacle(const CircleObstacle* circle);
    void drawRectObstacle(const RectObstacle* rect);
    void drawLine(const Line* line);
    void drawPoint(const Point* point);
    void drawLidar(const Robot* robot);
    void drawPath(const PathEntity* path);
    void drawGrid(const NavGrid& grid, const Environment& environment, GridOptions options);
    void drawTargetPoint(const TargetPoint* target);
    
    // Очищення відеопам'яті під час видалення об'єкта з арени
    void freeEntityMesh(const Entity* entity);
};