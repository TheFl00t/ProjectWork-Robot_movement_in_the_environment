#include "HeadlessSim.h"
#include "ConfigLoader.h"
#include "FixedStepper.h"
#include "RobotPhysics.h"
#include "LidarProcessor.h"
#include "../model/CircleObstacle.h"
#include "../model/RectObstacle.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>

float HeadlessSim::computeClearance(const Robot& robot, const Environment& env) {
    float r = robot.getRadius();
    glm::vec2 p = robot.entityPos;

    float dLeft   = (p.x - r) - env.entityPos.x;
    float dRight  = (env.entityPos.x + env.width) - (p.x + r);
    float dTop    = (p.y - r) - env.entityPos.y;
    float dBottom = (env.entityPos.y + env.height) - (p.y + r);
    float minClear = std::min({dLeft, dRight, dTop, dBottom});

    for (const auto& obs : env.getObstacles()) {
        if (auto* c = dynamic_cast<const CircleObstacle*>(obs.get())) {
            float d = glm::distance(p, c->entityPos) - (r + c->getRadius());
            minClear = std::min(minClear, d);
        } else if (auto* rect = dynamic_cast<const RectObstacle*>(obs.get())) {
            float hw = rect->getWidth() * 0.5f;
            float hh = rect->getHeight() * 0.5f;
            float cx = std::clamp(p.x, rect->entityPos.x - hw, rect->entityPos.x + hw);
            float cy = std::clamp(p.y, rect->entityPos.y - hh, rect->entityPos.y + hh);
            float d = glm::distance(p, glm::vec2(cx, cy)) - r;
            minClear = std::min(minClear, d);
        }
    }
    return minClear;
}

// Стан одного заїзду
struct HeadlessRun::State {
    SimConfig cfg;
    SimResult res;
    std::unique_ptr<Scene> scene;
    Robot* robot = nullptr;
    Environment* env = nullptr;
    bool manualSchedule = false;
    bool useMission = false;
    size_t goalIdx = 0;
    std::ofstream csv;
    const float dt = FixedStepper::FIXED_DT;
    int maxSteps = 0;
    int step = 0;
    bool ready = false; // begin() завантажив карту
    bool over = false;  // заїзд закінчено: прибуття, Blocked або вичерпано час

    glm::vec2 prevPos = glm::vec2(0.0f);
    float prevAngle = 0.0f;
    glm::vec2 spinAnchor = glm::vec2(0.0f); // точка, біля якої накопичуємо поворот
    float wpSpin = 0.0f;
    double cteSquares = 0.0;    // сума квадратів відхилень від шляху
    int cteSamples = 0;
    int lastOmegaSign = 0;
    int totalReplans = 0;
    double totalStepNs = 0.0;
    double maxStepNs = 0.0;
    int measuredSteps = 0;

    bool begin();
    bool advance(int count);
    SimResult finish();
};

bool HeadlessSim::configureScene(Scene& scene, const SimConfig& cfg) {
    Robot* robot = scene.getRobot();
    Environment* env = scene.getEnvironmentPointer();
    if (cfg.profile) {
        ConfigLoader::applyRobotProfile(scene, *cfg.profile);
    }
    if (cfg.hasCustomStart) {
        robot->entityPos = cfg.customStart;
        robot->startPos = cfg.customStart;
        robot->setAngle(cfg.customStartAngle);
        robot->startAngle = cfg.customStartAngle;
    }

    scene.useLidarForPathfinding = cfg.useLidar;
    scene.selectedCostmapSource = cfg.useLidar ? 1 : 0;
    scene.follower.params = cfg.autopilot;
    if (cfg.maxSpeed > 0.0f) {
        robot->setVelocity(cfg.maxSpeed);
    }
    if (cfg.angularAccel > 0.0f) {
        robot->motionParams.angularAccel = cfg.angularAccel;
    }
    if (cfg.safetyMargin >= 0.0f) {
        scene.safetyMargin = cfg.safetyMargin;
    }
    if (cfg.cellSize > 0.0f) {
        scene.pathfindingCellSize = cfg.cellSize;
    }
    scene.selectedAlgorithm = cfg.algorithm;
    robot->motion.v = cfg.initialSpeed;
    LidarProcessor::updateLidar(*robot, *env);

    const bool manualSchedule = !cfg.commands.empty();

    // кілька цілей (або одна з власними налаштуваннями) = Scene::mission
    bool ownSettings = false;
    for (const WaypointSettings& s : cfg.goalSettings) ownSettings = ownSettings || s.hasOwn();
    const bool useMission = !manualSchedule && (cfg.goals.size() >= 2 || (cfg.goals.size() == 1 && ownSettings));

    if (useMission) {
        scene.autonomousMode = true;
        for (const glm::vec2& goal : cfg.goals) scene.addWaypoint(goal);
        for (size_t g = 0; g < cfg.goalSettings.size() && g < scene.mission.points.size(); ++g) {
            scene.mission.points[g].settings = cfg.goalSettings[g];
        }
        scene.mission.loop = cfg.loopMission;
        scene.mission.autoOrder = cfg.shortestRoute; // порядок об'їзду обирається під час startTask
        scene.startTask();
    } else if (!manualSchedule && !cfg.goals.empty()) {
        scene.autonomousMode = true;
        scene.setTarget(cfg.goals[0]);
        scene.targetPoint->isMovingTo = true;
    } else {
        scene.autonomousMode = false;
    }
    return useMission;
}

bool HeadlessRun::State::begin() {
    scene = ConfigLoader::loadScene(cfg.mapPath, 1280, 720);
    if (!scene || !scene->getRobot() || !scene->getEnvironmentPointer()) return false;

    robot = scene->getRobot();
    env = scene->getEnvironmentPointer();

    manualSchedule = !cfg.commands.empty();
    useMission = HeadlessSim::configureScene(*scene, cfg);

    float totalTime = cfg.maxSeconds;
    if (manualSchedule) {
        float sum = 0.0f;
        for (const auto& seg : cfg.commands) sum += seg.seconds;
        totalTime = sum;
    }

    if (cfg.writeFiles && !cfg.outCsv.empty()) {
        std::filesystem::path outPath(cfg.outCsv);
        if (outPath.has_parent_path()) {
            std::filesystem::create_directories(outPath.parent_path());
        }
        csv.open(cfg.outCsv);
        if (csv.is_open()) {
            csv << "t,x,y,theta,v,omega,v_cmd,omega_cmd,collided,goal_index,cte\n";
            csv << std::fixed << std::setprecision(4);
        }
    }

    maxSteps = static_cast<int>(std::ceil(totalTime / dt));
    res.minClearance = HeadlessSim::computeClearance(*robot, *env);

    prevPos = robot->entityPos;
    prevAngle = robot->getAngle();
    spinAnchor = robot->entityPos;
    ready = true;
    over = (maxSteps <= 0);
    return true;
}

bool HeadlessRun::State::advance(int count) {
    if (!ready) return true;
    for (int n = 0; n < count && !over; ++n, ++step) {
        float t = step * dt;

        if (manualSchedule) {
            float acc = 0.0f;
            MotionCommand cmd{};
            for (const auto& seg : cfg.commands) {
                if (t < acc + seg.seconds) {
                    cmd.v = seg.v;
                    cmd.omega = seg.omega;
                    break;
                }
                acc += seg.seconds;
            }
            robot->command = cmd;
        }

        glm::vec2 posBefore = robot->entityPos;
        const glm::vec2 missionGoalBefore = scene->mission.currentGoal();
        const int missionReachedBefore = scene->mission.reachedCount;
        auto t0 = std::chrono::steady_clock::now();
        scene->update(dt);
        auto t1 = std::chrono::steady_clock::now();
        double stepNs = static_cast<double>(std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
        totalStepNs += stepNs;
        maxStepNs = std::max(maxStepNs, stepNs);
        ++measuredSteps;

        // зараховано точку: запам'ятовуємо її номер і відстань до робота
        if (useMission && scene->mission.reachedCount > missionReachedBefore) {
            // номер цілі шукаємо за координатами точки
            int goalNumber = -1;
            for (size_t g = 0; g < cfg.goals.size(); ++g) {
                if (glm::distance(cfg.goals[g], missionGoalBefore) < 1e-3f) { goalNumber = static_cast<int>(g); break; }
            }
            res.visitOrder.push_back(goalNumber);
            res.maxArrivalError = std::max(res.maxArrivalError, glm::distance(robot->entityPos, missionGoalBefore));
        }

        if (scene->taskStatus == TaskStatus::Waiting) res.waitTime += dt; // робот стоїть у точці з паузою

        float clearance = HeadlessSim::computeClearance(*robot, *env);
        res.minClearance = std::min(res.minClearance, clearance);
        bool collided = (scene->getDebugPoint() && scene->getDebugPoint()->style.outlineColor.a > 0.5f)
                        || (clearance <= 1e-3f && glm::distance(posBefore, robot->entityPos) < std::abs(robot->command.v) * dt * 0.1f && std::abs(robot->command.v) > 1.0f);
        if (collided) ++res.collisionSteps;

        res.drivenDistance += glm::distance(prevPos, robot->entityPos);
        float dTheta = std::abs(RobotPhysics::wrapAngle(robot->getAngle() - prevAngle));
        prevPos = robot->entityPos;
        prevAngle = robot->getAngle();

        // сумарний поворот, поки робот у межах SPIN_RADIUS від точки відліку
        if (glm::distance(robot->entityPos, spinAnchor) > HeadlessSim::SPIN_RADIUS) {
            spinAnchor = robot->entityPos;
            wpSpin = 0.0f;
        }
        wpSpin += dTheta;
        res.maxWaypointSpinRad = std::max(res.maxWaypointSpinRad, wpSpin);

        // метрики рахуємо після metricsFromTime (без початкового перехідного процесу)
        const bool countMetrics = (t + dt) >= cfg.metricsFromTime;

        float cte = 0.0f;
        if (scene->follower.hasPath()) {
            // відхилення від запланованого шляху
            cte = PathFollower::distanceToPolyline(robot->entityPos, scene->follower.getPolyline());
            if (countMetrics) {
                cteSquares += static_cast<double>(cte) * cte;
                ++cteSamples;
                res.maxCrossTrack = std::max(res.maxCrossTrack, cte);
            }
        }

        // зміни знака кутової швидкості (малі значення біля нуля не рахуємо)
        if (countMetrics && std::abs(robot->motion.omega) > 0.05f) {
            const int sign = (robot->motion.omega > 0.0f) ? 1 : -1;
            if (lastOmegaSign != 0 && sign != lastOmegaSign) ++res.omegaSignChanges;
            lastOmegaSign = sign;
        }
        totalReplans = std::max(totalReplans, scene->replanCount);

        if (csv.is_open()) {
            csv << (t + dt) << ","
                << robot->entityPos.x << "," << robot->entityPos.y << ","
                << robot->getAngle() << ","
                << robot->motion.v << "," << robot->motion.omega << ","
                << robot->command.v << "," << robot->command.omega << ","
                << (collided ? 1 : 0) << ","
                // номер точки, до якої їде робот (після кінця - остання точка маршруту)
                << (useMission ? (scene->mission.finished ? scene->mission.visitOrder.back() : scene->mission.currentIndex)
                               : static_cast<int>(goalIdx)) << ","
                << cte << "\n";
        }

        res.elapsedTime = t + dt;

        if (useMission) {
            res.goalsReached = scene->mission.reachedCount;
            res.completedLoops = scene->mission.completedLoops;
            if (scene->taskStatus == TaskStatus::Arrived) {
                res.arrived = true; // остання точка послідовності (без loop)
                over = true;
            }
            if (scene->taskStatus == TaskStatus::Blocked && std::abs(robot->motion.v) < 0.5f) {
                res.blocked = true;
                over = true;
            }
        } else if (!manualSchedule && !cfg.goals.empty()) {
            if (!scene->targetPoint->active) {
                ++res.goalsReached;
                ++goalIdx;
                if (goalIdx < cfg.goals.size()) {
                    scene->setTarget(cfg.goals[goalIdx]);
                    scene->targetPoint->isMovingTo = true;
                } else {
                    res.arrived = true;
                    over = true;
                }
            } else if (scene->taskStatus == TaskStatus::Blocked && std::abs(robot->motion.v) < 0.5f) {
                // шляху немає і робот уже зупинився: далі нічого не зміниться
                res.blocked = true;
                over = true;
            }
        }
            if (step + 1 >= maxSteps) over = true; // вичерпано час заїзду
    }
    return over;
}

SimResult HeadlessRun::State::finish() {
    if (!ready) return res;
    res.finalPos = robot->entityPos;
    res.finalAngle = robot->getAngle();
    res.finalSpeed = robot->motion.v;
    res.stepCount = measuredSteps;
    res.rmsCrossTrack = (cteSamples > 0) ? static_cast<float>(std::sqrt(cteSquares / cteSamples)) : 0.0f;
    res.replanCount = totalReplans;
    res.backoffCount = scene->backoffCount;
    res.plannedLength = scene->runMetrics.plannedLength;
    res.contacts = scene->runMetrics.collisions;
    res.expandedTotal = static_cast<int>(scene->runMetrics.expandedTotal);
    res.planMsTotal = scene->runMetrics.planMsTotal;
    res.avgStepMs = (measuredSteps > 0) ? (totalStepNs / static_cast<double>(measuredSteps) / 1e6) : 0.0;
    res.maxStepMs = maxStepNs / 1e6;

    if (cfg.writeFiles && !cfg.outCsv.empty()) {
        std::filesystem::path p(cfg.outCsv);
        std::string sumPath = (p.parent_path() / (p.stem().string() + "_summary.txt")).string();
        std::ofstream sumOut(sumPath);
        std::ostringstream line;
        line << std::fixed << std::setprecision(2)
             << "algo=" << pathAlgorithmId(scene->algorithm()) << " "
             << "arrived=" << (res.arrived ? "yes" : (res.blocked ? "blocked" : "no"))
             << " goals=" << res.goalsReached << "/" << cfg.goals.size()
             << " loops=" << res.completedLoops
             << " wait=" << res.waitTime << "s"
             << " time=" << res.elapsedTime << "s"
             << " dist=" << res.drivenDistance << "px"
             << " planned=" << res.plannedLength << "px"
             << " collisions=" << res.collisionSteps
             << " min_clearance=" << res.minClearance << "px"
             << " final=(" << res.finalPos.x << "," << res.finalPos.y << ")"
             << " v_end=" << res.finalSpeed << "px/s"
             << " cte_rms=" << res.rmsCrossTrack << "px"
             << " cte_max=" << res.maxCrossTrack << "px"
             << " omega_flips=" << res.omegaSignChanges
             << " max_spin=" << glm::degrees(res.maxWaypointSpinRad) << "deg"
             << " replans=" << res.replanCount
             << " backoffs=" << res.backoffCount
             << " steps=" << res.stepCount
             << std::setprecision(4)
             << " avg_step_ms=" << res.avgStepMs
             << " max_step_ms=" << res.maxStepMs;
        if (sumOut.is_open()) sumOut << line.str() << "\n";
        if (!cfg.quiet) std::cout << "[simulate] " << line.str() << std::endl;
    }

    return res;
}

HeadlessRun::HeadlessRun() = default;
HeadlessRun::~HeadlessRun() = default;

bool HeadlessRun::begin(const SimConfig& cfg) {
    state = std::make_unique<State>();
    state->cfg = cfg;
    const bool ok = state->begin();
    state->cfg.profile = nullptr; // профіль потрібен лише на початку, вказівник не зберігаємо
    return ok;
}

bool HeadlessRun::advance(int maxSteps) {
    return state ? state->advance(maxSteps) : true;
}

bool HeadlessRun::finished() const {
    return !state || !state->ready || state->over;
}

float HeadlessRun::simTime() const {
    return state ? state->res.elapsedTime : 0.0f;
}

SimResult HeadlessRun::finish() {
    return state ? state->finish() : SimResult();
}

// цілий заїзд за один виклик: begin + advance до кінця + finish
SimResult HeadlessSim::run(const SimConfig& cfg) {
    HeadlessRun run;
    run.begin(cfg);
    while (!run.advance(100000)) {}
    return run.finish();
}
