#include "Scene.h"
#include "LidarProcessor.h"
#include "Pathfinder.h"
#include "RobotPhysics.h"
#include "RouteOrder.h"
#include <algorithm>
#include <chrono>
#include <cmath>

// Конструктор: ініціалізуємо дебаг-об'єкти з початковими параметрами
Scene::Scene(std::unique_ptr<Robot> r, std::unique_ptr<Environment> env)
    : robot(std::move(r)), environment(std::move(env))
{
    collisionPoint = std::make_unique<Point>(glm::vec2(0.f, 0.f), glm::vec4(1.f, 0.f, 0.f, 0.f));
    velocityVector = std::make_unique<Line>();
    pathEntity = std::make_unique<PathEntity>();
    targetPoint = std::make_unique<TargetPoint>();

    // слід пройденого шляху: та сама лінія, інший колір
    trailEntity = std::make_unique<PathEntity>();
    trailEntity->style.outlineColor = glm::vec4(0.15f, 0.9f, 1.0f, 0.85f);
    trailEntity->style.lineWidth = 2.0f;

    // маркер спавну, геометрію рахує spawnMarkerSegments()
    spawnOutline = std::make_unique<PathEntity>();
    spawnOutline->renderType = 3; // окремі відрізки
    spawnDot = std::make_unique<PathEntity>();
    spawnDot->renderType = 1;     // кружечок
    spawnDot->dotRadius = SPAWN_DOT_RADIUS;
}

void Scene::setSpawnToRobot() {
    if (!robot) return;
    robot->startPos = robot->entityPos;
    robot->startAngle = robot->getAngle();
}

void Scene::moveRobotToSpawn() {
    if (!robot) return;
    stopTask();
    robot->entityPos = robot->startPos;
    robot->setAngle(robot->startAngle);
    robot->haltImmediately();
    if (environment) LidarProcessor::updateLidar(*robot, *environment);
    requestGridClear = true;
    requestPathUpdate();
}

bool Scene::placePosition(const PlaceRef& place, glm::vec2& pos) const {
    if (place.kind == PlaceKind::Robot && robot) { pos = robot->entityPos; return true; }
    if (place.kind == PlaceKind::Spawn && robot) { pos = robot->startPos; return true; }
    if (place.kind == PlaceKind::Waypoint && mission.validIndex(place.index)) { pos = mission.pointPos(place.index); return true; }
    return false;
}

bool Scene::placeHeading(const PlaceRef& place, float& angle) const {
    if (place.kind == PlaceKind::Robot && robot) { angle = robot->getAngle(); return true; }
    if (place.kind == PlaceKind::Spawn && robot) { angle = robot->startAngle; return true; }
    return false;
}

// what стає на місце target. Курс копіюється лише коли він є в обох
bool Scene::movePlaceTo(const PlaceRef& what, const PlaceRef& target, bool copyHeading) {
    glm::vec2 pos(0.0f), old(0.0f);
    if (what == target || !placePosition(target, pos) || !placePosition(what, old)) return false;
    float angle = 0.0f;
    const bool withHeading = copyHeading && placeHasHeading(what) && placeHeading(target, angle);

    if (what.kind == PlaceKind::Robot) {
        // завдання зупиняється, швидкості нуль, лідар і сітка оновлюються
        stopTask();
        robot->entityPos = pos;
        if (withHeading) robot->setAngle(angle);
        robot->haltImmediately();
        if (environment) LidarProcessor::updateLidar(*robot, *environment);
        requestGridClear = true;
        requestPathUpdate();
    } else if (what.kind == PlaceKind::Spawn) {
        robot->startPos = pos;
        if (withHeading) robot->startAngle = angle;
    } else {
        moveWaypoint(what.index, pos);
        if (mission.autoOrder) optimizeMissionOrder(); // порядок об'їзду перераховується
    }
    return true;
}

// Перенесення в довільну точку карти, курс не змінюється
bool Scene::movePlaceToPoint(const PlaceRef& what, const glm::vec2& pos) {
    glm::vec2 old(0.0f);
    if (!robot || !placePosition(what, old)) return false;
    if (what.kind == PlaceKind::Robot) {
        stopTask();
        robot->entityPos = pos;
        robot->haltImmediately();
        if (environment) LidarProcessor::updateLidar(*robot, *environment);
        requestGridClear = true;
        requestPathUpdate();
    } else if (what.kind == PlaceKind::Spawn) {
        robot->startPos = pos;
    } else {
        if (!insideArena(pos)) return false; // точки маршруту лише в арені
        moveWaypoint(what.index, pos);
        if (mission.autoOrder) optimizeMissionOrder();
    }
    return true;
}

bool Scene::robotOnSpawn() const {
    return robot && robotIsOnSpawn(robot->entityPos, robot->getAngle(), robot->startPos, robot->startAngle);
}

Scene::~Scene() {}

CollisionInfo Scene::checkHypotheticalCollision(const glm::vec2& pos) {
    if (!robot || !environment) return CollisionInfo{};
    return RobotPhysics::checkAt(*robot, *environment, pos);
}

// Планування шляху від робота до цілі обраним алгоритмом
void Scene::planPath() {
    const auto planStart = std::chrono::steady_clock::now();
    lastPathStats = Pathfinder::findPath(navGrid, robot->entityPos, targetPoint->entityPos, environment->entityPos, algorithm());
    pathEntity->waypoints = lastPathStats.path;
    const double planMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - planStart).count();
    ++replanCount;
    const bool taskRunning = targetPoint->isMovingTo; // планування під час завдання йде в метрики

    if (pathEntity->waypoints.empty()) {
        // шляху немає: ціль недосяжна
        if (taskRunning) runMetrics.addPlan(0.0f, targetPoint->entityPos, planMs, lastPathStats.expanded);
        follower.clear();
        taskStatus = TaskStatus::Blocked;
        targetPoint->isMovingTo = false;
        robot->stopCommand();
        return;
    }
    follower.setPath(robot->entityPos, pathEntity->waypoints);
    if (taskRunning) {
        // довжина ламаної робот -> центри клітинок шляху
        runMetrics.addPlan(polylineLength(follower.getPolyline()), targetPoint->entityPos, planMs, lastPathStats.expanded);
    }
    if (taskStatus == TaskStatus::Blocked) {
        taskStatus = targetPoint->isMovingTo ? TaskStatus::Driving : TaskStatus::Idle;
    }
}

void Scene::showRemainingPath() {
    const std::vector<glm::vec2>& poly = follower.getPolyline();
    pathEntity->waypoints.clear();
    pathEntity->waypoints.push_back(robot->entityPos);
    for (size_t i = follower.getSegmentIndex() + 1; i < poly.size(); ++i) {
        pathEntity->waypoints.push_back(poly[i]);
    }
}

bool Scene::isPathAheadBlocked() const {
    const std::vector<glm::vec2>& poly = follower.getPolyline();
    for (size_t i = follower.getSegmentIndex() + 1; i < poly.size(); ++i) {
        int c = 0, r = 0;
        if (navGrid.worldToCell(poly[i], environment->entityPos, c, r) && navGrid.isBlocked(c, r)) return true;
    }
    return false;
}

void Scene::update(float dt) {
    if (!robot || !environment || !targetPoint) return;

    pathEntity->elementSize = pathfindingCellSize;

    pathEntity->arenaPos = environment->entityPos;
    pathEntity->arenaWidth = environment->width;
    pathEntity->arenaHeight = environment->height;

    // Для метрик: чи йшло завдання на початку кроку і де стояв робот
    // (крок прибуття теж зараховується)
    const bool taskRunning = autonomousMode && targetPoint->active && targetPoint->isMovingTo;
    const glm::vec2 posBefore = robot->entityPos;
    bool collided = false;

    // 1. ОЧИСТКА / ПЕРЕРАХУНОК СІТКИ (Оптимізовано: не запікаємо всю сітку при зміні цілі в GSE)
    bool shouldBakeGrid = false;

    if (navGrid.cols == 0 || requestGridClear) {
        shouldBakeGrid = true;
    } else if (useLidarForPathfinding && targetPoint->active && targetPoint->isMovingTo) {
        shouldBakeGrid = true; // Лідар оновлює сітку динамічно в русі
    }

    bool gridChanged = false;
    if (shouldBakeGrid) {
        navGrid.cellSize = pathfindingCellSize;
        navGrid.safetyMargin = safetyMargin;
        gridChanged = navGrid.bake(*environment, robot->getRadius(), robot.get(), useLidarForPathfinding, requestGridClear);
        requestGridClear = false;
    }
    dropStaleComparison();

    // 2. ПОШУК ШЛЯХУ
    //    Статична карта: лише при зміні цілі або GO (pathNeedsUpdate).
    //    Live Lidar: коли сітка змінилась і не частіше LIDAR_REPLAN_INTERVAL,
    //    або одразу, якщо нова перешкода лежить на шляху
    const bool drivingWithLidar = useLidarForPathfinding && autonomousMode
                                  && targetPoint->active && targetPoint->isMovingTo;
    lidarReplanTimer = drivingWithLidar ? (lidarReplanTimer + dt) : 0.0f;
    const bool lidarReplan = drivingWithLidar && gridChanged
                             && (lidarReplanTimer >= LIDAR_REPLAN_INTERVAL || isPathAheadBlocked());

    if (!targetPoint->isMovingTo) waitTimer = 0.0f; // завдання зупинено -> пауза скасовується
    if (pathNeedsUpdate || lidarReplan) {
        // поки робот чекає в точці, шлях не плануємо
        if (autonomousMode && targetPoint->active && waitTimer <= 0.0f) {
            planPath();
        }
        pathNeedsUpdate = false;
        lidarReplanTimer = 0.0f;
    }

    // 3. АВТОПІЛОТ: follower (Pure Pursuit) дає команди v та omega
    applyWaypointSettings();
    bool followerActive = false;
    if (autonomousMode && targetPoint->active && targetPoint->isMovingTo) {
        if (waitTimer > 0.0f) {
            // пауза в досягнутій точці (Wait)
            robot->stopCommand();
            taskStatus = TaskStatus::Waiting;
            waitTimer -= dt;
            if (waitTimer <= 0.0f) {
                waitTimer = 0.0f;
                finishCurrentGoal();
            }
        } else if (backoffTimer > 0.0f) {
            // після зіткнення: назад по прямій, потім новий план
            backoffTimer -= dt;
            robot->command.v = -BACKOFF_SPEED;
            robot->command.omega = 0.0f;
            if (backoffTimer <= 0.0f) pathNeedsUpdate = true;
        } else if (follower.hasPath()) {
            taskStatus = TaskStatus::Driving;
            const PathFollower::Output out = follower.computeCommand(*robot);
            robot->command = out.cmd;
            autopilotDebug = out.debug;
            followerActive = true;
            showRemainingPath();

            if (out.arrived) {
                follower.clear();
                pathEntity->waypoints.clear();
                followerActive = false;
                // точка з паузою зараховується після очікування
                const float wait = mission.validIndex(mission.currentIndex)
                    ? mission.points[static_cast<size_t>(mission.currentIndex)].settings.waitSeconds : 0.0f;
                if (routeActive() && wait > 0.0f) {
                    waitTimer = wait;
                    robot->stopCommand();
                    taskStatus = TaskStatus::Waiting;
                } else {
                    finishCurrentGoal();
                }
            }
        } else {
            // рух увімкнено, а шляху немає
            robot->stopCommand();
            targetPoint->isMovingTo = false;
            taskStatus = TaskStatus::Blocked;
        }
    } else if (autonomousMode && !targetPoint->isMovingTo) {
        robot->stopCommand();
        if (!targetPoint->active && taskStatus == TaskStatus::Driving) {
            taskStatus = TaskStatus::Idle;
        }
    }
    if (!followerActive) autopilotDebug.valid = false; // автопілот не веде робота -> шари Debug порожні

    if (autonomousMode != lastAutoMode) {
        if (!autonomousMode) {
            pathEntity->waypoints.clear();
            follower.clear();
            targetPoint->isMovingTo = false;
            taskStatus = TaskStatus::Idle;
        } else {
            if (robot) robot->stopCommand();
            taskStatus = TaskStatus::Idle;
            if (targetPoint->active) pathNeedsUpdate = true;
        }
        lastAutoMode = autonomousMode;
    }

    // ФІЗИКА РУХУ ТА ОБРОБКИ КОЛІЗІЙ
    if (robot && environment) {
        RobotPhysics::StepResult stepRes = RobotPhysics::step(*robot, *environment, dt);
        collided = stepRes.collided;
        if (!stepRes.collided) {
            if (collisionPoint) collisionPoint->setAlpha(0.0f);
        } else if (collisionPoint) {
            collisionPoint->entityPos = stepRes.collision.contactPoint;
            collisionPoint->setAlpha(1.0f);
        }

        // Автопілот зачепив перешкоду, вперед звідси він не виїде
        if (stepRes.collided && autonomousMode && targetPoint->isMovingTo) {
            if (backoffTimer > 0.0f) {
                backoffTimer = 0.0f;      // перешкода ще й позаду: плануємо з цього місця
                pathNeedsUpdate = true;
            } else if (++backoffCount > BACKOFF_LIMIT) {
                stopTask();               // знову і знову впирається в перешкоду
                taskStatus = TaskStatus::Blocked;
            } else {
                backoffTimer = BACKOFF_TIME;
            }
        }
    }

    recordRun(dt, taskRunning, posBefore, collided);

    if (showVelocityVector && robot) {
        glm::vec2 start = robot->entityPos;
        glm::vec2 heading = robot->getHeading();
        float speed = robot->motion.v;

        glm::vec2 end;
        if (std::abs(speed) <= 0.5f) {
            velocityVector->style.outlineColor = glm::vec4(0.5f, 0.5f, 1.0f, 1.0f);
            end = start + heading * robot->getRadius();
        } else {
            velocityVector->style.outlineColor = (speed >= 0.0f)
                ? glm::vec4(0.0f, 0.4f, 1.0f, 1.0f)
                : glm::vec4(1.0f, 0.4f, 0.0f, 1.0f);
            end = start + robot->getVelocityVector() * 0.5f;
        }
        velocityVector->setPoints(start, end);
    }

    if (robot && environment) {
        LidarProcessor::updateLidar(*robot, *environment);
    }
}

// Слід і графіки пишуться завжди, метрики - лише під час завдання автопілота
void Scene::recordRun(float dt, bool taskRunning, const glm::vec2& posBefore, bool collided) {
    appendTrailPoint(trailEntity->waypoints, robot->entityPos);
    plotHistory.addStep(dt, robot->motion.v, robot->command.v, robot->motion.omega, robot->command.omega);

    if (taskRunning) {
        runMetrics.addStep(dt, glm::distance(posBefore, robot->entityPos), taskStatus == TaskStatus::Waiting);
        // відхилення від шляху: відстань до запланованої ламаної
        if (follower.hasPath()) {
            runMetrics.addCrossTrack(PathFollower::distanceToPolyline(robot->entityPos, follower.getPolyline()));
        }
        // дотик триває кілька кроків, рахуємо один раз
        if (collided && !wasColliding) ++runMetrics.collisions;
    }
    wasColliding = collided;
}

// Власні налаштування точки діють, поки автопілот веде робота до неї.
// Профіль робота не змінюється, значення точки лежать окремо
void Scene::applyWaypointSettings() {
    const bool driving = autonomousMode && targetPoint->active && targetPoint->isMovingTo
                         && routeActive() && mission.validIndex(mission.currentIndex);
    if (!driving) {
        robot->legMotionActive = false;
        follower.cruiseOverride = 0.0f;
        return;
    }
    const WaypointSettings& s = mission.points[static_cast<size_t>(mission.currentIndex)].settings;
    robot->legMotion = legMotionParams(robot->motionParams, s);
    robot->legMotionActive = s.changesMotion();
    follower.cruiseOverride = s.useSpeed ? s.speed : 0.0f;
}

// Поточну ціль досягнуто (пауза в точці вже минула)
void Scene::finishCurrentGoal() {
    if (routeActive() && mission.advance()) {
        // Є наступна точка: переставляємо ціль, шлях сплануємо на наступному кроці
        targetPoint->entityPos = mission.currentGoal();
        taskStatus = TaskStatus::Driving;
        pathNeedsUpdate = true;
        return;
    }
    robot->stopCommand();
    targetPoint->isMovingTo = false;
    taskStatus = TaskStatus::Arrived;
    newRunPending = true; // заїзд завершено, метрики лишаються до наступного GO
    if (!routeActive()) {
        targetPoint->active = false; // звичайна ціль після прибуття зникає
    } else {
        // Послідовність пройдено, advance уже повернув поточну точку на першу
        targetPoint->entityPos = mission.currentGoal();
        pathNeedsUpdate = true;
    }
}

void Scene::render(Renderer* renderer, AppState state) {
    renderer->setShader(ShaderManager::getInstance()->getShader("default"));

    // У редакторі перешкоди, шлях і ціль видно завжди
    const bool inEditor = (state == AppState::Editor);

    renderer->renderEntity(environment.get());
    if (inEditor || showObstacles) {
        for (const auto& obs : environment->getObstacles()) {
            renderer->renderEntity(obs.get());
        }
    }

    // Відображення ліній сітки та заблокованих ячеєк
    if (showGrid || showBlockedCells) {
        renderer->drawGrid(navGrid, *environment,
                           GridOptions{ showGrid, showBlockedCells, gridLineColor, blockedCellColor });
    }

    if (state == AppState::Simulation) {
        renderer->drawLidar(robot.get());
        // слід: де робот справді проїхав (під запланованим шляхом)
        if (showTrail) {
            renderer->renderEntity(trailEntity.get());
        }
        // шляхи всіх алгоритмів з останнього порівняння
        if (showComparedPaths && comparison.valid) {
            // виділений шлях товщий і малюється останнім
            const int marked = (comparedHover >= 0) ? comparedHover : comparedPinned;
            const bool hasMarked = marked >= 0 && marked < static_cast<int>(comparedPaths.size());
            for (int i = 0; i < static_cast<int>(comparedPaths.size()); ++i) {
                if (hasMarked && i == marked) continue;
                PathEntity* line = comparedPaths[static_cast<size_t>(i)].get();
                line->style.lineWidth = hasMarked ? std::max(1.0f, comparedPathWidth * 0.5f) : comparedPathWidth;
                if (line->waypoints.size() >= 2) renderer->renderEntity(line);
            }
            if (hasMarked) {
                PathEntity* line = comparedPaths[static_cast<size_t>(marked)].get();
                line->style.lineWidth = comparedPathWidth * 2.0f + 1.0f;
                if (line->waypoints.size() >= 2) renderer->renderEntity(line);
            }
        }
        if (showPlannedPath && autonomousMode && targetPoint->active) {
            renderer->renderEntity(pathEntity.get());
        }
    }

    // Маркери точок маршруту (номери малює GuiManager).
    // У редакторі видно завжди, точка в заблокованій клітинці червона
    if ((inEditor || showWaypoints) && !mission.empty()) {
        std::vector<bool> blocked;
        if (inEditor) {
            for (int i = 0; i < mission.size(); ++i) blocked.push_back(waypointBlocked(i));
        }
        missionOverlay.update(mission, waypointColor, waypointOrderColor, inEditor || showWaypointNumbers,
                              environment->entityPos, environment->width, environment->height,
                              !inEditor && !routeMode, inEditor ? &blocked : nullptr);
        missionOverlay.render(renderer);
    } else {
        missionOverlay.clear();
    }

    // Рендеринг інтерактивної цілі у будь-якому стані програми
    if (targetPoint->active && (inEditor || showTargetMarker)) {
        renderer->renderEntity(targetPoint.get());
    }

    // Маркер спавну, малюється під роботом
    if (inEditor || showSpawn) {
        const SpawnMarkerStyle markerStyle = spawnMarkerStyleFromIndex(spawnStyle);
        const bool highlighted = inEditor && spawnHighlighted;
        spawnOutline->waypoints = spawnMarkerSegments(robot->startPos, robot->startAngle, robot->getRadius(), markerStyle);
        spawnOutline->style.outlineColor = spawnColor;
        spawnOutline->style.lineWidth = highlighted ? 3.5f : 2.0f;
        renderer->renderEntity(spawnOutline.get());
        if (markerStyle == SpawnMarkerStyle::Dot) {
            spawnDot->waypoints.assign(1, robot->startPos);
            spawnDot->style.outlineColor = spawnColor;
            spawnDot->dotRadius = highlighted ? SPAWN_DOT_RADIUS + 2.0f : SPAWN_DOT_RADIUS;
            renderer->renderEntity(spawnDot.get());
        }
    }

    renderer->renderEntity(robot.get());

    // Шари Debug автопілота, геометрія перебудовується раз на кадр
    if (state == AppState::Simulation && debugLayers.enabled && autopilotDebug.valid) {
        debugOverlay.update(autopilotDebug, debugLayers, showLookAheadPoint, follower, robot->getRadius(),
                            environment->entityPos, environment->width, environment->height);
        debugOverlay.render(renderer);
    } else {
        debugOverlay.clear();
    }

    if (state == AppState::Simulation) {
        if (showVelocityVector) {
            renderer->renderEntity(velocityVector.get());
        }
        if (showCollisionPoint && collisionPoint) {
            renderer->renderEntity(collisionPoint.get());
        }
    }
}

void Scene::updateIdlePreview() {
    if (!robot || !environment || !targetPoint) return;

    pathEntity->elementSize = pathfindingCellSize;
    pathEntity->arenaPos = environment->entityPos;
    pathEntity->arenaWidth = environment->width;
    pathEntity->arenaHeight = environment->height;

    if (autonomousMode != lastAutoMode) {
        if (!autonomousMode) {
            pathEntity->waypoints.clear();
            follower.clear();
            targetPoint->isMovingTo = false;
            taskStatus = TaskStatus::Idle;
        } else {
            robot->stopCommand();
            taskStatus = TaskStatus::Idle;
            if (targetPoint->active) pathNeedsUpdate = true;
        }
        lastAutoMode = autonomousMode;
    }

    if (navGrid.cols == 0 || requestGridClear) {
        navGrid.cellSize = pathfindingCellSize;
        navGrid.safetyMargin = safetyMargin;
        navGrid.bake(*environment, robot->getRadius(), robot.get(), useLidarForPathfinding, requestGridClear);
        requestGridClear = false;
    }

    dropStaleComparison();

    if (pathNeedsUpdate) {
        if (autonomousMode && targetPoint->active) {
            planPath();
        }
        pathNeedsUpdate = false;
    }

    LidarProcessor::updateLidar(*robot, *environment);
}

// Порівняння алгоритмів на тій самій сітці. Пошук триває частки мс,
// тому кожен запускається COMPARE_REPEATS разів і береться медіана часу
bool Scene::compareAlgorithms() {
    if (!robot || !environment || !targetPoint->active) return false;
    ensureNavGrid();

    comparison = AlgorithmComparison();
    comparison.start = robot->entityPos;
    comparison.goal = targetPoint->entityPos;
    comparison.cellSize = navGrid.cellSize;
    comparison.safetyMargin = navGrid.safetyMargin;
    comparison.lidarMap = useLidarForPathfinding;
    comparison.repeats = COMPARE_REPEATS;

    comparedHover = comparedPinned = -1; // старе виділення знімається
    comparedPaths.clear();
    for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
        const PathAlgorithm algo = static_cast<PathAlgorithm>(a);
        PathStats row;
        std::vector<double> times;
        for (int rep = 0; rep < COMPARE_REPEATS; ++rep) {
            row = Pathfinder::findPath(navGrid, comparison.start, comparison.goal, environment->entityPos, algo);
            times.push_back(row.timeMs);
        }
        row.timeMs = medianOf(times);

        // лінія шляху: від робота через точки шляху
        auto line = std::make_unique<PathEntity>();
        line->arenaPos = environment->entityPos;
        line->arenaWidth = environment->width;
        line->arenaHeight = environment->height;
        line->style.outlineColor = pathAlgorithmColor(algo);
        if (row.found) {
            line->waypoints.push_back(comparison.start);
            line->waypoints.insert(line->waypoints.end(), row.path.begin(), row.path.end());
        }
        comparedPaths.push_back(std::move(line));
        comparison.rows.push_back(std::move(row));
    }
    comparison.valid = true;
    return true;
}

void Scene::clearComparison() {
    comparison = AlgorithmComparison();
    comparedHover = comparedPinned = -1;
    comparedPaths.clear();
}

// Сітка змінилась (клітинка, запас, джерело карти) -> порівняння прибираємо
void Scene::dropStaleComparison() {
    if (!comparison.valid) return;
    if (comparison.cellSize != navGrid.cellSize || comparison.safetyMargin != navGrid.safetyMargin
        || comparison.lidarMap != useLidarForPathfinding) {
        clearComparison();
    }
}

void Scene::updateEditor() {
    if (!robot || !environment) return;
    if (comparison.valid) clearComparison(); // у редакторі карта змінюється

    pathEntity->arenaPos = environment->entityPos;
    pathEntity->arenaWidth = environment->width;
    pathEntity->arenaHeight = environment->height;

    if (navGrid.cols == 0 || requestGridClear) {
        navGrid.cellSize = pathfindingCellSize;
        navGrid.safetyMargin = safetyMargin;
        navGrid.bake(*environment, robot->getRadius(), robot.get(), false, requestGridClear);
        requestGridClear = false;
    }
}

void Scene::placeTarget(const glm::vec2& pos) {
    targetPoint->entityPos = pos;
    targetPoint->active = true;
    targetPoint->isMovingTo = false;
    taskStatus = TaskStatus::Idle;
    pathNeedsUpdate = true;
    newRunPending = true; // нова ціль = новий заїзд
}

// Одна точка, послідовність очищається
void Scene::setTarget(const glm::vec2& pos) {
    mission.clear();
    placeTarget(pos);
}

// Точка в кінець послідовності, рух не переривається
void Scene::addWaypoint(const glm::vec2& pos) {
    // Нова точка вмикає режим Route
    // Звичайна ціль, що вже стоїть на карті, стає точкою 1
    if (!mission.empty() && !routeMode) setRouteMode(true);
    routeMode = true;
    if (mission.empty() && targetPoint->active) {
        mission.append(targetPoint->entityPos);
    }
    mission.append(pos);
    if (mission.size() == 1) {
        placeTarget(pos); // єдина точка одразу стає ціллю
    }
    if (mission.autoOrder) optimizeMissionOrder();
}

void Scene::removeWaypoint(int index) {
    if (index < 0 || index >= mission.size()) return;
    if (!routeMode) {
        // Single target: ціль і завдання не чіпаємо
        mission.removeAt(index);
        if (mission.autoOrder) optimizeMissionOrder();
        return;
    }
    const bool wasCurrent = (index == mission.currentIndex);
    // поточна точка - остання не відвідана
    const bool wasLastLeft = wasCurrent && mission.unvisitedCount() <= 1;
    mission.removeAt(index);
    if (mission.empty()) {
        clearMission();
        return;
    }
    if (wasCurrent) {
        waitTimer = 0.0f; // робот міг саме чекати в цій точці
        // Ціллю стає наступна не відвідана точка. Нема таких і без loop - стоп
        if (wasLastLeft && !mission.loop) stopTask();
        targetPoint->entityPos = mission.currentGoal();
        targetPoint->active = true;
        pathNeedsUpdate = true;
    }
    if (mission.autoOrder) optimizeMissionOrder();
}

// Рядок списку перетягнули на інше місце
void Scene::reorderWaypoint(int from, int to) {
    if (from < 0 || from >= mission.size() || to < 0 || to >= mission.size() || from == to) return;
    mission.movePoint(from, to);
    if (!routeMode) return; // Single target: ціль не залежить від порядку точок
    // Маршрут ще не починали: поточною стає перша за порядком точка,
    // інакше робот їде до тієї самої
    if (!targetPoint->isMovingTo && !mission.pinned && mission.visitedCount() == 0) {
        mission.currentIndex = mission.visitOrder.front();
    }
    targetPoint->entityPos = mission.currentGoal();
    pathNeedsUpdate = true;
}

// Обрана точка стає поточною ціллю, решта не відвіданих лишається в маршруті
void Scene::driveToWaypoint(int index) {
    if (index < 0 || index >= mission.size()) return;
    if (!routeMode) {
        // Single target: їдемо лише до цієї точки
        setSingleGoalToWaypoint(index);
        if (autonomousMode) startTask();
        return;
    }
    mission.setCurrent(index);
    waitTimer = 0.0f; // пауза в іншій точці скасовується
    if (mission.autoOrder) optimizeMissionOrder(); // решта порядку рахується від обраної точки
    targetPoint->entityPos = mission.currentGoal();
    targetPoint->active = true;
    pathNeedsUpdate = true;
    if (autonomousMode) startTask();
}

void Scene::setShortestRoute(bool enabled) {
    mission.autoOrder = enabled;
    if (enabled) {
        optimizeMissionOrder();
        return;
    }
    // порядок об'їзду знову як у списку
    mission.useListOrder();
    if (routeActive() && !targetPoint->isMovingTo && !mission.pinned && mission.visitedCount() == 0) {
        mission.currentIndex = mission.visitOrder.front();
        targetPoint->entityPos = mission.currentGoal();
        pathNeedsUpdate = true;
    }
}

// Рядки списку стають у порядку об'їзду
void Scene::applyRouteOrderToList() {
    mission.applyOrderToList();
}

// Довжина шляху між двома точками по поточній сітці
float Scene::plannedPathLength(const glm::vec2& from, const glm::vec2& to) const {
    // одна або сусідні клітинки: просто відрізок
    if (glm::distance(from, to) < pathfindingCellSize) return glm::distance(from, to);
    const std::vector<glm::vec2> path = Pathfinder::findPath(navGrid, from, to, environment->entityPos, algorithm()).path;
    if (path.empty()) return UNREACHABLE_COST;
    float length = glm::distance(from, path.front());
    for (size_t i = 0; i + 1 < path.size(); ++i) {
        length += glm::distance(path[i], path[i + 1]);
    }
    return length;
}

// Shortest route: найкоротший порядок об'їзду ще не відвіданих точок.
// Змінюється лише Mission::visitOrder, відстані - довжини шляхів по сітці
void Scene::optimizeMissionOrder() {
    if (!robot || !environment || mission.empty()) return;
    if (mission.finished) mission.restart();

    // Початок порядку фіксований: відвідані точки і та, до якої робот їде.
    // Якщо робот стоїть (або Single target) - рахуємо від місця робота
    const bool keepCurrent = routeMode && (targetPoint->isMovingTo || mission.pinned);
    std::vector<int> fixedPart;
    for (int index : mission.visitOrder) {
        if (mission.isVisited(index)) fixedPart.push_back(index);
    }
    if (keepCurrent && !mission.isVisited(mission.currentIndex)) fixedPart.push_back(mission.currentIndex);
    std::vector<int> freePart; // точки, порядок яких обираємо
    for (int i = 0; i < mission.size(); ++i) {
        if (!mission.isVisited(i) && !(keepCurrent && i == mission.currentIndex)) freePart.push_back(i);
    }
    const glm::vec2 startPos = keepCurrent ? mission.currentGoal() : robot->entityPos;

    if (freePart.size() >= 2) {
        ensureNavGrid();

        // Таблиця довжин: вузол 0 - старт, 1..n - точки. Вона симетрична,
        // рахуємо половину
        std::vector<glm::vec2> nodes;
        nodes.push_back(startPos);
        for (int index : freePart) nodes.push_back(mission.pointPos(index));
        RouteOrder::CostTable cost(nodes.size(), std::vector<float>(nodes.size(), 0.0f));
        for (size_t i = 0; i < nodes.size(); ++i) {
            for (size_t j = i + 1; j < nodes.size(); ++j) {
                cost[i][j] = cost[j][i] = plannedPathLength(nodes[i], nodes[j]);
            }
        }

        // з loop (і коли обираємо порядок усіх точок) рахуємо і повернення до першої
        const std::vector<int> order = RouteOrder::shortestOrder(cost, mission.loop && fixedPart.empty());
        std::vector<int> sorted;
        for (int k : order) sorted.push_back(freePart[static_cast<size_t>(k)]);
        freePart = sorted;
    }

    mission.visitOrder = fixedPart;
    mission.visitOrder.insert(mission.visitOrder.end(), freePart.begin(), freePart.end());

    if (!keepCurrent && !freePart.empty()) {
        mission.currentIndex = freePart.front(); // першою могла стати інша точка
        if (routeMode) {
            targetPoint->entityPos = mission.currentGoal();
            pathNeedsUpdate = true;
        }
    }
}

// Сітка могла ще не будуватися або чекає на очищення
void Scene::ensureNavGrid() {
    if (navGrid.cols == 0 || requestGridClear) {
        navGrid.cellSize = pathfindingCellSize;
        navGrid.safetyMargin = safetyMargin;
        navGrid.bake(*environment, robot->getRadius(), robot.get(), useLidarForPathfinding, requestGridClear);
        requestGridClear = false;
    }
}

// Переносить робота в pos. Клітинка заблокована -> центр найближчої вільної
// (як планувальник із ціллю в стіні). Курс лишається, швидкість нуль
bool Scene::moveRobotTo(const glm::vec2& pos, glm::vec2* placedPos) {
    if (!robot || !environment) return false;
    ensureNavGrid();

    int col = 0, row = 0;
    if (!navGrid.worldToCell(pos, environment->entityPos, col, row)) return false; // точка поза ареною
    glm::vec2 place = pos;
    if (navGrid.isBlocked(col, row)) {
        if (!Pathfinder::nearestFreeCell(navGrid, col, row, robot->entityPos, environment->entityPos, col, row)) return false;
        place = navGrid.cellToWorld(col, row, environment->entityPos);
    } else if (checkCollision(pos)) {
        place = navGrid.cellToWorld(col, row, environment->entityPos);
    }

    stopTask();
    robot->entityPos = place;
    robot->haltImmediately();
    follower.clear();
    pathEntity->waypoints.clear();
    backoffTimer = 0.0f;
    backoffCount = 0;
    autopilotDebug.valid = false;
    if (collisionPoint) collisionPoint->setAlpha(0.0f);
    taskStatus = TaskStatus::Idle;
    if (targetPoint && targetPoint->active) pathNeedsUpdate = true; // шлях до цілі з нового місця
    LidarProcessor::updateLidar(*robot, *environment);
    if (placedPos) *placedPos = place;
    return true;
}

bool Scene::moveRobotToWaypoint(int index, glm::vec2* placedPos) {
    if (index < 0 || index >= mission.size()) return false;
    return moveRobotTo(mission.pointPos(index), placedPos);
}

void Scene::moveWaypoint(int index, const glm::vec2& pos) {
    if (index < 0 || index >= mission.size()) return;
    mission.reopen();
    mission.points[static_cast<size_t>(index)].pos = pos;
    if (routeMode && index == mission.currentIndex) {
        targetPoint->entityPos = pos; // ціль стоїть у поточній точці послідовності
        waitTimer = 0.0f;             // точка переїхала: їдемо до неї знову
        pathNeedsUpdate = true;
    }
}

void Scene::clearMission() {
    mission.clear();
    routeMode = false; // без точок - звичайна одна ціль
    stopTask();
    follower.clear();
    pathEntity->waypoints.clear();
    targetPoint->active = false;
    taskStatus = TaskStatus::Idle;
    newRunPending = true;
}

bool Scene::startTask() {
    if (!autonomousMode || !targetPoint || !targetPoint->active) return false;
    bool wasMoving = targetPoint->isMovingTo;
    if (!wasMoving && routeActive()) {
        if (mission.finished) mission.restart();           // пройдену послідовність запускаємо з першої точки
        if (mission.autoOrder) optimizeMissionOrder();     // порядок від місця робота
    }
    targetPoint->isMovingTo = true;
    taskStatus = TaskStatus::Driving;
    pathNeedsUpdate = true;
    if (!wasMoving) {
        // новий старт -> лічильники з нуля
        replanCount = 0;
        backoffCount = 0;
        backoffTimer = 0.0f;
        waitTimer = 0.0f;
        // Новий заїзд: метрики з нуля. GO після STOP - той самий заїзд
        if (newRunPending) {
            resetRunMetrics();
            if (trailClearOnNewRun) clearTrail();
            newRunPending = false;
        }
    }
    return !wasMoving;
}

void Scene::stopTask() {
    if (targetPoint) {
        targetPoint->isMovingTo = false;
    }
    if (robot) {
        robot->stopCommand();
        robot->legMotionActive = false; // після STOP гальмуємо з параметрами профілю
    }
    follower.cruiseOverride = 0.0f;
    waitTimer = 0.0f;
    if (taskStatus == TaskStatus::Driving || taskStatus == TaskStatus::Waiting) {
        taskStatus = TaskStatus::Idle;
    }
}

bool Scene::toggleTask() {
    if (!autonomousMode || !targetPoint || !targetPoint->active) return false;
    if (targetPoint->isMovingTo) {
        stopTask();
        return false;
    }
    return startTask();
}

void Scene::resetRobotState(bool exitAutopilot) {
    if (!robot) return;
    robot->resetToStart();
    follower.clear();
    backoffTimer = 0.0f;
    backoffCount = 0;
    waitTimer = 0.0f;
    robot->legMotionActive = false;
    follower.cruiseOverride = 0.0f;
    autopilotDebug.valid = false;
    if (collisionPoint) collisionPoint->setAlpha(0.0f);
    // слід, графіки й метрики заново
    clearTrail();
    plotHistory.clear();
    resetRunMetrics();
    newRunPending = true;
    wasColliding = false;
    // Скидання повертає послідовність на першу точку (вихід з автопілота прибирає)
    if (!mission.empty() && targetPoint) {
        if (exitAutopilot) {
            mission.clear();
        } else {
            mission.restart();
            if (routeMode) {
                targetPoint->entityPos = mission.currentGoal();
                targetPoint->active = true;
            }
        }
    }
    if (targetPoint) {
        targetPoint->isMovingTo = false;
        if (exitAutopilot) {
            targetPoint->active = false;
        }
    }
    taskStatus = TaskStatus::Idle;
    if (exitAutopilot) {
        autonomousMode = false;
        if (pathEntity) pathEntity->waypoints.clear();
    } else if (targetPoint && targetPoint->active) {
        pathNeedsUpdate = true;
    }
    if (environment) {
        LidarProcessor::updateLidar(*robot, *environment);
    }
}

// ---------- Single target / Route і маршрут як дані ----------

void Scene::setRouteMode(bool on) {
    if (on == routeMode) return;
    stopTask();
    routeMode = on;
    if (mission.empty()) return; // без точок режими не відрізняються
    if (on) {
        // назад до маршруту: ціль у поточну точку
        placeTarget(mission.currentGoal());
    } else if (mission.validIndex(mission.selectedIndex)) {
        // одна ціль: вибрана точка маршруту
        placeTarget(mission.pointPos(mission.selectedIndex));
    } else if (targetPoint->active) {
        placeTarget(targetPoint->entityPos); // ціль лишається, де стояла
    }
}

void Scene::setFreeTarget(const glm::vec2& pos) {
    stopTask();
    routeMode = false;
    placeTarget(pos);
}

void Scene::setSingleGoalToWaypoint(int index) {
    if (!mission.validIndex(index)) return;
    stopTask();
    routeMode = false;
    mission.selectedIndex = index;
    placeTarget(mission.pointPos(index));
}

bool Scene::applyRoute(const RouteData& route, std::string* error) {
    if (!environment) return false;
    int bad = -1;
    if (!routeInsideArena(route, environment->entityPos, environment->width, environment->height, &bad)) {
        if (error) *error = "waypoint #" + std::to_string(bad + 1) + " lies outside the arena of this map";
        return false;
    }
    restoreRoute(route);
    return true;
}

void Scene::restoreRoute(const RouteData& route) {
    clearMission();
    applyRouteToMission(route, mission);
    if (!mission.empty()) {
        routeMode = true;
        placeTarget(mission.currentGoal());
        if (mission.autoOrder) optimizeMissionOrder();
    }
}

bool Scene::waypointBlocked(int index) const {
    if (!mission.validIndex(index) || !environment || navGrid.cols == 0) return false;
    int col = 0, row = 0;
    if (!navGrid.worldToCell(mission.pointPos(index), environment->entityPos, col, row)) return true;
    return navGrid.isBlocked(col, row);
}

void Scene::addWaypointInEditor(const glm::vec2& pos) {
    if (mission.empty()) targetPoint->active = false;
    addWaypoint(pos);
}

bool Scene::insideArena(const glm::vec2& pos) const {
    if (!environment) return false;
    return pos.x >= environment->entityPos.x && pos.x <= environment->entityPos.x + environment->width
        && pos.y >= environment->entityPos.y && pos.y <= environment->entityPos.y + environment->height;
}
