#pragma once

#include "AppState.h"
#include "PathFollower.h"
#include "AutopilotDebugOverlay.h"
#include "MissionOverlay.h"
#include "../view/Renderer.h"
#include "../model/Robot.h"
#include "../model/Environment.h"
#include "../model/Point.h"
#include "../model/CircleObstacle.h"
#include "../model/RectObstacle.h"
#include "../model/Line.h"
#include "../model/PathEntity.h"
#include "../model/NavGrid.h"
#include "../model/TargetPoint.h"
#include "../model/Mission.h"
#include "../model/RunTelemetry.h"
#include "../model/PathTypes.h"
#include "../model/PlaceRef.h"
#include "../model/SpawnMarker.h"
#include "../model/RouteFile.h"

enum class TaskStatus {
    Idle,
    Driving,
    Arrived,
    Blocked,
    Waiting   // пауза в досягнутій точці маршруту
};

class Scene {
private:
    std::unique_ptr<Robot> robot;
    std::unique_ptr<Environment> environment;
    std::unique_ptr<Point> collisionPoint;
    std::unique_ptr<Line> velocityVector;


    bool lastAutoMode = false;
    NavGrid navGrid;
    bool pathNeedsUpdate = false;
    float lidarReplanTimer = 0.0f;            // час від останнього перепланування (Live Lidar), с
    float backoffTimer = 0.0f;                // > 0: від'їзд назад після зіткнення, с
    float waitTimer = 0.0f;                   // > 0: робот чекає в досягнутій точці, с

    bool newRunPending = true;                // наступний GO починає новий заїзд
    bool wasColliding = false;                // дотик на попередньому кроці (рахуємо дотики, а не кроки)

    // Слід, графіки й метрики заїзду після кроку фізики
    void recordRun(float dt, bool taskRunning, const glm::vec2& posBefore, bool collided);
    void applyWaypointSettings();             // власні параметри руху поточної точки маршруту
    void finishCurrentGoal();                 // ціль досягнуто: наступна точка або кінець завдання

    void planPath();                          // пошук шляху до цілі + передача його в follower
    void placeTarget(const glm::vec2& pos);   // ставить маркер цілі (рух не починає)
    void ensureNavGrid();
    float plannedPathLength(const glm::vec2& from, const glm::vec2& to) const;
    void dropStaleComparison();               // прибирає порівняння, якщо сітку перебудували
    void showRemainingPath();
    bool isPathAheadBlocked() const;

public:
    std::unique_ptr<PathEntity> pathEntity;
    std::unique_ptr<TargetPoint> targetPoint;

    bool showGrid = false;
    bool showBlockedCells = false;
    bool useLidarForPathfinding = false;
    bool requestGridClear = false;
    float pathfindingCellSize = 20.0f;
    float safetyMargin = 4.0f; // запас безпеки планувальника, px
    int selectedAlgorithm = 0; // номер алгоритму (PathAlgorithm), 0 = A* Euclidean
    PathAlgorithm algorithm() const { return pathAlgorithmFromIndex(selectedAlgorithm); }
    PathStats lastPathStats;

    // Порівняння алгоритмів: усі від робота до цілі на поточній сітці
    static constexpr int COMPARE_REPEATS = 5;  // запусків кожного алгоритму, час - медіана
    AlgorithmComparison comparison;
    std::vector<std::unique_ptr<PathEntity>> comparedPaths; // лінії шляхів у порядку PathAlgorithm
    bool showComparedPaths = true;
    float comparedPathWidth = 2.0f;
    // Виділений шлях (номер алгоритму, -1 = жодного): під курсором і клацнутий
    int comparedHover = -1;
    int comparedPinned = -1;

    // Точка спавну: сам спавн у Robot::startPos / startAngle
    // Поточне місце робота - окрема річ, спавн від нього не залежить
    std::unique_ptr<PathEntity> spawnOutline;  // коло розміром із робота + риска курсу
    std::unique_ptr<PathEntity> spawnDot;
    bool showSpawn = false;                    // шар Spawn point (у редакторі видно завжди)
    glm::vec4 spawnColor{ 1.0f, 0.45f, 0.85f, 0.9f };
    int spawnStyle = 0;                        // 0 = контур, 1 = точка
    bool spawnHighlighted = false;             // спавн вибрано в редакторі: маркер товщий
    void setSpawnToRobot();                    // спавн туди, де стоїть робот (місце і курс)
    void moveRobotToSpawn();
    bool robotOnSpawn() const;
    // Move to: місце об'єкта (робот / спавн / точка) і перенесення на інший
    bool placePosition(const PlaceRef& place, glm::vec2& pos) const;
    bool placeHeading(const PlaceRef& place, float& angle) const; // false, якщо курсу в об'єкта немає
    bool movePlaceTo(const PlaceRef& what, const PlaceRef& target, bool copyHeading);
    // те саме в довільну точку карти (точка маршруту лише в межах арени)
    bool movePlaceToPoint(const PlaceRef& what, const glm::vec2& pos);
    bool compareAlgorithms();                  // false, якщо немає цілі
    void clearComparison();
    int selectedCostmapSource = 0; // 0 = Global Static Environment, 1 = Live Lidar Scan

    bool showCollisionPoint = true;
    bool showVelocityVector = false;

    // Шари: у редакторі перешкоди, шлях і ціль видно завжди
    bool showObstacles = true;
    bool showPlannedPath = true;
    bool showTargetMarker = true;
    bool showLookAheadPoint = true;

    // Послідовність точок. Порожня місія = одна ціль (targetPoint).
    // Якщо точки є, targetPoint стоїть у поточній точці місії
    Mission mission;
    MissionOverlay missionOverlay;
    bool showWaypoints = true;
    bool showWaypointNumbers = true;
    glm::vec4 waypointOrderColor{ 0.35f, 0.9f, 0.75f, 0.95f }; // колір порядку об'їзду
    glm::vec4 waypointColor{ 1.0f, 0.75f, 0.15f, 0.95f };

    // Слід, графіки v(t), omega(t) і метрики заїзду (заповнює recordRun)
    std::unique_ptr<PathEntity> trailEntity;
    bool showTrail = true;
    bool trailClearOnNewRun = true;
    PlotHistory plotHistory;
    RunMetrics runMetrics;
    void clearTrail() { trailEntity->waypoints.clear(); }
    void resetRunMetrics() { runMetrics = RunMetrics(); }

    // Debug: які шари ввімкнені, розрахунки останнього кроку, лінії та підписи
    AutopilotDebugLayers debugLayers;
    AutopilotDebugInfo autopilotDebug;
    AutopilotDebugOverlay debugOverlay;
    glm::vec4 gridLineColor{ 1.0f, 1.0f, 1.0f, 0.08f };
    glm::vec4 blockedCellColor{ 1.0f, 0.0f, 0.0f, 0.18f };
    bool autonomousMode = false;
    TaskStatus taskStatus = TaskStatus::Idle;

    // Слідування за шляхом, follower.params належать профілю робота
    PathFollower follower;
    int replanCount = 0;   // перепланувань від старту завдання

    // Live Lidar: перепланування не частіше цього інтервалу, с
    // (або одразу, якщо перешкода перекрила шлях)
    static constexpr float LIDAR_REPLAN_INTERVAL = 0.2f;

    // Після зіткнення: від'їзд назад BACKOFF_TIME с зі швидкістю BACKOFF_SPEED
    // і новий план, після BACKOFF_LIMIT спроб стан Blocked
    static constexpr float BACKOFF_TIME = 0.4f;
    static constexpr float BACKOFF_SPEED = 50.0f;
    static constexpr int BACKOFF_LIMIT = 5;
    int backoffCount = 0;

    Scene(std::unique_ptr<Robot> r, std::unique_ptr<Environment> env);
    ~Scene();

    Scene(const Scene&) = delete;
    Scene& operator=(const Scene&) = delete;

    void update(float dt);
    void updateIdlePreview();  // Сітка, маршрут і лідар на паузі без кроку фізики
    void updateEditor();       
    void render(Renderer* renderer, AppState state);

    Robot* getRobot() { return robot.get(); }
    Environment* getEnvironmentPointer() { return environment.get(); }
    const std::vector<glm::vec2>& getWaypoints() const { return pathEntity->waypoints; }
    const NavGrid& getNavGrid() const { return navGrid; }

    CollisionInfo checkHypotheticalCollision(const glm::vec2& pos);
    Point* getDebugPoint() const { return collisionPoint.get(); }
    bool checkCollision(const glm::vec2& newPos) { return checkHypotheticalCollision(newPos).collided; }

    void requestPathUpdate() { pathNeedsUpdate = true; }
    void setTarget(const glm::vec2& pos);                       // одна ціль, послідовність очищається

    // Режим Route: робот об'їжджає точки маршруту.
    // Single target: їде до однієї цілі, маршрут лишається без змін
    bool routeMode = false;
    bool routeActive() const { return routeMode && !mission.empty(); } // їдемо маршрутом, а не до однієї цілі
    void setRouteMode(bool on);                                 // завдання при цьому зупиняється
    void setFreeTarget(const glm::vec2& pos);                   // вільна ціль (Single target), маршрут не чіпає
    void setSingleGoalToWaypoint(int index);
    // Маршрут як дані (routes/*.json читає ConfigLoader)
    RouteData currentRoute(const std::string& name, const std::string& mapFile) const { return routeFromMission(mission, name, mapFile); }
    // Точки з файлу + режим Route. false + error, якщо точка поза ареною
    bool applyRoute(const RouteData& route, std::string* error = nullptr);
    // те саме без перевірки арени (для Undo редактора)
    void restoreRoute(const RouteData& route);
    // Точка маршруту в заблокованій клітинці або поза сіткою (редактор)
    bool waypointBlocked(int index) const;
    // Редактор: нова точка в кінець маршруту (стара ціль точкою не стає)
    void addWaypointInEditor(const glm::vec2& pos);
    // Точка всередині арени. Environment::containsPoint не годиться:
    // він перевіряє лише смугу вздовж меж
    bool insideArena(const glm::vec2& pos) const;
    void addWaypoint(const glm::vec2& pos);
    void removeWaypoint(int index);
    void moveWaypoint(int index, const glm::vec2& pos);
    void clearMission();
    void reorderWaypoint(int from, int to);                     // перетягування рядка у списку точок
    void driveToWaypoint(int index);                            // точка стає поточною ціллю
    void setShortestRoute(bool enabled);
    void optimizeMissionOrder();                                // найкоротший порядок об'їзду
    void applyRouteOrderToList();
    // Робот одразу в точці (у стіні - найближча вільна клітинка), швидкість нуль.
    // Місію не чіпає. placedPos - куди поставлено
    bool moveRobotTo(const glm::vec2& pos, glm::vec2* placedPos = nullptr);
    bool moveRobotToWaypoint(int index, glm::vec2* placedPos = nullptr);
    // Номер точки (з одиниці), до якої їде робот, для звичайної цілі 1
    int activeWaypointNumber() const { return routeActive() ? mission.currentIndex + 1 : 1; }
    // Скільки ще чекати в точці, с (0 - не чекає)
    float waitTimeLeft() const { return waitTimer; }

    // Довжина шляху, якого немає (такий порядок точок не обирається)
    static constexpr float UNREACHABLE_COST = 1.0e9f;
    bool startTask();   // true, якщо завдання щойно запущено
    void stopTask();
    bool toggleTask();  // true, якщо перемкнули в GO
    void resetRobotState(bool exitAutopilot = false);
};