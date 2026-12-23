// Тести симулятора без вікна: фізика, сітка, пошук шляху, автопілот, маршрути, файли.
// Запускати з кореня проєкту (потрібні папки maps/ і routes/):
//   build\robot_tests.exe            усі тести
//   build\robot_tests.exe search     лише ті, у назві яких є "search"
#include "../src/controller/Benchmark.h"
#include "../src/controller/Cli.h"
#include "../src/controller/CliArgs.h"
#include "../src/controller/ConfigLoader.h"
#include "../src/controller/FixedStepper.h"
#include "../src/controller/HeadlessSim.h"
#include "../src/controller/Pathfinder.h"
#include "../src/controller/RobotPhysics.h"
#include "../src/controller/RouteOrder.h"
#include "../src/controller/Scene.h"
#include "../src/model/Experiment.h"
#include "../src/model/Mission.h"
#include "../src/model/RouteFile.h"
#include "../src/model/UndoHistory.h"

#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace {

// --- маленький каркас: TEST(...) { CHECK(...); } ---
struct TestCase {
    const char* name;
    void (*run)();
};

std::vector<TestCase>& allTests() {
    static std::vector<TestCase> list;
    return list;
}

struct Registrar {
    Registrar(const char* name, void (*run)()) { allTests().push_back({ name, run }); }
};

int failedChecks = 0;

void reportFail(const char* what, int line) {
    ++failedChecks;
    std::printf("      line %d: %s\n", line, what);
}

// рядок із числами під назвою тесту
void note(const char* format, ...) {
    va_list args;
    va_start(args, format);
    std::printf("      ");
    std::vprintf(format, args);
    std::printf("\n");
    va_end(args);
}

#define TEST(id, title) \
    void id(); \
    Registrar registrar_##id(title, id); \
    void id()

#define CHECK(condition) \
    do { if (!(condition)) reportFail(#condition, __LINE__); } while (false)

#define CHECK_NEAR(a, b, eps) \
    do { if (std::fabs((a) - (b)) > (eps)) reportFail(#a " ~ " #b, __LINE__); } while (false)

const float DT = FixedStepper::FIXED_DT;
const char* const MAPS[] = { "maps/open.json", "maps/cluttered.json", "maps/maze.json" };

int index(PathAlgorithm a) { return static_cast<int>(a); }

// карта із запеченою статичною сіткою
std::unique_ptr<Scene> loadMap(const char* file) {
    auto scene = ConfigLoader::loadScene(file, 1280, 720);
    if (scene) scene->updateEditor();
    return scene;
}

int freeCells(const NavGrid& grid) {
    int n = 0;
    for (int c = 0; c < grid.cols; ++c)
        for (int r = 0; r < grid.rows; ++r)
            if (!grid.isBlocked(c, r)) ++n;
    return n;
}

SimResult drive(const char* map, const std::vector<glm::vec2>& goals, float seconds = 60.0f) {
    SimConfig cfg;
    cfg.mapPath = map;
    cfg.goals = goals;
    cfg.maxSeconds = seconds;
    cfg.writeFiles = false;
    cfg.quiet = true;
    return HeadlessSim::run(cfg);
}

// ================= Фізика =================

// 5 с тих самих команд при 30 і при 144 кадрах за секунду
std::pair<glm::vec2, float> driveAtFps(int fps) {
    Environment env(glm::vec2(0.0f), 4000.0f, 4000.0f);
    Robot robot(glm::vec2(500.0f, 500.0f), 20.0f, 220.0f);
    FixedStepper stepper;
    float t = 0.0f;
    for (int frame = 0; frame < fps * 5; ++frame) {
        const int steps = stepper.beginFrame(1.0f / static_cast<float>(fps));
        for (int s = 0; s < steps; ++s) {
            if (t < 2.0f)      robot.command = { 180.0f, 0.9f };
            else if (t < 4.0f) robot.command = { 150.0f, -1.1f };
            else               robot.command = { 90.0f, 0.3f };
            RobotPhysics::step(robot, env, DT);
            t += DT;
        }
    }
    return { robot.entityPos, robot.getAngle() };
}

TEST(physicsFrameRate, "physics: the trajectory does not depend on the frame rate (30 vs 144 FPS)") {
    const auto slow = driveAtFps(30);
    const auto fast = driveAtFps(144);
    const float dPos = glm::distance(slow.first, fast.first);
    const float dAngle = std::fabs(RobotPhysics::wrapAngle(slow.second - fast.second));
    note("after 5 s: position differs by %.4f px, heading by %.5f rad", dPos, dAngle);
    CHECK(dPos < 0.5f);
    CHECK(dAngle < 0.01f);
}

TEST(physicsAcceleration, "physics: speed grows with the set acceleration and stops at the maximum") {
    Environment env(glm::vec2(0.0f), 4000.0f, 2000.0f);
    Robot robot(glm::vec2(100.0f, 500.0f), 20.0f, 200.0f);
    robot.command = { 999.0f, 0.0f }; // більше за максимум

    for (int i = 0; i < 30; ++i) RobotPhysics::step(robot, env, DT); // 0.25 с
    const float expected = robot.motionParams.linearAccel * 0.25f;
    note("v after 0.25 s = %.1f px/s (a * t = %.1f)", robot.motion.v, expected);
    CHECK_NEAR(robot.motion.v, expected, expected * 0.05f);

    float top = 0.0f;
    for (int i = 0; i < 240; ++i) {
        RobotPhysics::step(robot, env, DT);
        top = std::max(top, robot.motion.v);
    }
    CHECK_NEAR(top, 200.0f, 1e-3f);
}

TEST(physicsBraking, "physics: braking distance is v^2 / (2 * a)") {
    Environment env(glm::vec2(0.0f), 4000.0f, 2000.0f);
    Robot robot(glm::vec2(100.0f, 500.0f), 20.0f, 200.0f);
    robot.motion = { 200.0f, 0.0f };
    robot.stopCommand();

    const float x0 = robot.entityPos.x;
    float time = 0.0f;
    while (robot.motion.v > 0.0f && time < 5.0f) {
        RobotPhysics::step(robot, env, DT);
        time += DT;
    }
    const float path = robot.entityPos.x - x0;
    const float expected = 200.0f * 200.0f / (2.0f * robot.motionParams.brakeDecel);
    note("from 200 px/s: %.2f px in %.3f s (formula: %.2f px, %.3f s)", path, time, expected, 200.0f / robot.motionParams.brakeDecel);
    CHECK_NEAR(path, expected, 1.5f); // крок 1/120 с дає до v * dt / 2 похибки
    CHECK_NEAR(time, 200.0f / robot.motionParams.brakeDecel, 2.0f * DT);
}

TEST(physicsTurnRate, "physics: turn rate never exceeds the limit") {
    Environment env(glm::vec2(0.0f), 1000.0f, 1000.0f);
    Robot robot(glm::vec2(500.0f, 500.0f), 20.0f, 200.0f);
    const float limit = robot.motionParams.maxAngularSpeed;
    robot.command = { 0.0f, limit * 2.0f };

    const float quarterTurn = 3.14159265f * 0.5f;
    float fastest = 0.0f, time = 0.0f;
    while (robot.getAngle() < quarterTurn && time < 5.0f) {
        RobotPhysics::step(robot, env, DT);
        time += DT;
        fastest = std::max(fastest, std::fabs(robot.motion.omega));
    }
    note("90 deg turn takes %.3f s, at the limit alone it would be %.3f s", time, quarterTurn / limit);
    CHECK(fastest <= limit + 1e-4f);
    CHECK(time >= quarterTurn / limit); // ще й розгін обертання
}

TEST(physicsWall, "physics: the robot stops at the arena wall and stays inside") {
    Environment env(glm::vec2(0.0f), 500.0f, 500.0f);
    Robot robot(glm::vec2(420.0f, 250.0f), 25.0f, 300.0f);
    robot.command = { 300.0f, 0.0f };
    bool touched = false;
    for (int i = 0; i < 240; ++i) touched = RobotPhysics::step(robot, env, DT).collided || touched;

    CHECK(touched);
    CHECK(robot.entityPos.x + robot.getRadius() <= 500.0f + 1e-3f);
    CHECK(!env.checkCollisionResult(&robot).collided);
    CHECK_NEAR(robot.motion.v, 0.0f, 1e-4f);
}

// ================= Сітка =================

TEST(gridRobotFits, "grid: the robot fits at the centre of every free cell") {
    for (const char* map : MAPS) {
        auto scene = loadMap(map);
        CHECK(scene != nullptr);
        if (!scene) continue;
        const NavGrid& grid = scene->getNavGrid();
        Environment* env = scene->getEnvironmentPointer();
        Robot* robot = scene->getRobot();
        int bad = 0;
        for (int c = 0; c < grid.cols; ++c)
            for (int r = 0; r < grid.rows; ++r) {
                if (grid.isBlocked(c, r)) continue;
                robot->entityPos = grid.cellToWorld(c, r, env->entityPos);
                if (env->checkCollisionResult(robot).collided) ++bad;
            }
        note("%s: %d x %d cells, %d free", map, grid.cols, grid.rows, freeCells(grid));
        CHECK(bad == 0);
    }
}

TEST(gridMargin, "grid: a bigger safety margin blocks more cells") {
    auto scene = loadMap("maps/cluttered.json");
    CHECK(scene != nullptr);
    if (!scene) return;
    int previous = -1;
    for (float margin : { 25.0f, 10.0f, 4.0f, 0.0f }) {
        scene->safetyMargin = margin;
        scene->requestGridClear = true;
        scene->updateEditor();
        const int now = freeCells(scene->getNavGrid());
        note("margin %2.0f px: %d free cells", margin, now);
        CHECK(now >= previous);
        previous = now;
    }
}

// ================= Пошук шляху =================

// усі п'ять алгоритмів на однакових випадкових парах трьох карт
struct SearchTotals {
    int pairs = 0;
    bool sameAnswer = true;                 // шлях або знаходять усі, або ніхто
    double length[PATH_ALGORITHM_COUNT] = {};
    double expanded[PATH_ALGORITHM_COUNT] = {};
    double points[PATH_ALGORITHM_COUNT] = {};
    double worstOctile = 0.0;               // найбільша різниця довжини з Dijkstra, px
    double worstEuclid = 0.0;
    double greedyShorter = 0.0;             // на скільки Greedy хоч раз вийшов коротшим
    int cutCorners = 0;
    int thetaInWall = 0;
};

const SearchTotals& searchTotals() {
    static SearchTotals t;
    static bool done = false;
    if (done) return t;
    done = true;

    for (const char* map : MAPS) {
        auto scene = loadMap(map);
        if (!scene) { t.sameAnswer = false; continue; }
        const NavGrid& grid = scene->getNavGrid();
        const glm::vec2 arena = scene->getEnvironmentPointer()->entityPos;

        for (const Benchmark::Pair& pair : Benchmark::randomPairs(grid, arena, 150, 11)) {
            PathStats found[PATH_ALGORITHM_COUNT];
            for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
                found[a] = Pathfinder::findPath(grid, pair.start, pair.goal, arena, static_cast<PathAlgorithm>(a));
                if (found[a].found != found[0].found) t.sameAnswer = false;
            }
            if (!found[0].found) continue;
            ++t.pairs;
            for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
                t.length[a] += found[a].lengthPx;
                t.expanded[a] += found[a].expanded;
                t.points[a] += found[a].points;
            }
            const double best = found[index(PathAlgorithm::Dijkstra)].lengthPx;
            t.worstOctile = std::max(t.worstOctile, std::fabs(found[index(PathAlgorithm::AStarOctile)].lengthPx - best));
            t.worstEuclid = std::max(t.worstEuclid, std::fabs(found[index(PathAlgorithm::AStarEuclid)].lengthPx - best));
            t.greedyShorter = std::max(t.greedyShorter, best - found[index(PathAlgorithm::GreedyBestFirst)].lengthPx);

            // діагональний крок A*: обидві сусідні клітинки мають бути вільні
            int pc = 0, pr = 0;
            grid.worldToCell(pair.start, arena, pc, pr);
            for (const glm::vec2& p : found[index(PathAlgorithm::AStarEuclid)].path) {
                int c = 0, r = 0;
                grid.worldToCell(p, arena, c, r);
                if (c != pc && r != pr && (grid.isBlocked(pc, r) || grid.isBlocked(c, pr))) ++t.cutCorners;
                pc = c; pr = r;
            }

            // відрізки Theta*: точки через кожен 1 px лежать у вільних клітинках
            glm::vec2 from = pair.start;
            for (const glm::vec2& to : found[index(PathAlgorithm::ThetaStar)].path) {
                const float len = glm::distance(from, to);
                for (float s = 0.0f; s <= len; s += 1.0f) {
                    int c = 0, r = 0;
                    const glm::vec2 q = from + (to - from) * (len > 0.0f ? s / len : 0.0f);
                    if (!grid.worldToCell(q, arena, c, r) || grid.isBlocked(c, r)) { ++t.thetaInWall; break; }
                }
                from = to;
            }
        }
    }
    return t;
}

TEST(searchAllFind, "search: all five algorithms find a path for the same pairs") {
    const SearchTotals& t = searchTotals();
    note("%d random pairs on 3 maps", t.pairs);
    CHECK(t.pairs >= 400);
    CHECK(t.sameAnswer);
}

TEST(searchSameLength, "search: A* and Dijkstra give paths of the same length") {
    const SearchTotals& t = searchTotals();
    const double n = std::max(1, t.pairs);
    note("mean length, px: A* Euclid %.1f, A* Octile %.1f, Dijkstra %.1f",
         t.length[index(PathAlgorithm::AStarEuclid)] / n, t.length[index(PathAlgorithm::AStarOctile)] / n,
         t.length[index(PathAlgorithm::Dijkstra)] / n);
    note("largest difference from Dijkstra on one pair: Octile %.2f px, Euclid %.2f px", t.worstOctile, t.worstEuclid);
    CHECK(t.worstOctile < 0.5);
    // евклідова евристика трохи завищує діагональ (sqrt(2) проти 1.414), тому допуск більший
    CHECK(t.worstEuclid < 2.0);
}

TEST(searchExpanded, "search: the heuristic saves work - Greedy < A* < Dijkstra expanded cells") {
    const SearchTotals& t = searchTotals();
    const double n = std::max(1, t.pairs);
    const double greedy = t.expanded[index(PathAlgorithm::GreedyBestFirst)], octile = t.expanded[index(PathAlgorithm::AStarOctile)],
                 euclid = t.expanded[index(PathAlgorithm::AStarEuclid)], dijkstra = t.expanded[index(PathAlgorithm::Dijkstra)];
    note("mean expanded cells: Greedy %.0f, A* Octile %.0f, A* Euclid %.0f, Dijkstra %.0f", greedy / n, octile / n, euclid / n, dijkstra / n);
    CHECK(greedy < octile);
    CHECK(octile <= euclid);
    CHECK(euclid < dijkstra);
}

TEST(searchGreedyLonger, "search: Greedy is never shorter than the optimal path") {
    const SearchTotals& t = searchTotals();
    const double n = std::max(1, t.pairs);
    note("mean length, px: Greedy %.1f, Dijkstra %.1f", t.length[index(PathAlgorithm::GreedyBestFirst)] / n,
         t.length[index(PathAlgorithm::Dijkstra)] / n);
    CHECK(t.greedyShorter < 0.5);
}

TEST(searchTheta, "search: Theta* is shorter, has fewer points and stays in free cells") {
    const SearchTotals& t = searchTotals();
    const double n = std::max(1, t.pairs);
    const int theta = index(PathAlgorithm::ThetaStar), dijkstra = index(PathAlgorithm::Dijkstra);
    note("mean length %.1f px against %.1f, mean points %.1f against %.1f", t.length[theta] / n, t.length[dijkstra] / n,
         t.points[theta] / n, t.points[dijkstra] / n);
    CHECK(t.length[theta] < t.length[dijkstra]);
    CHECK(t.points[theta] < 0.6 * t.points[dijkstra]);
    CHECK(t.thetaInWall == 0);
}

TEST(searchNoCornerCut, "search: a diagonal step never cuts the corner of an obstacle") {
    CHECK(searchTotals().cutCorners == 0);
}

TEST(searchBlockedGoal, "search: a goal inside an obstacle is replaced by the nearest free cell") {
    auto scene = loadMap("maps/cluttered.json");
    CHECK(scene != nullptr);
    if (!scene) return;
    const NavGrid& grid = scene->getNavGrid();
    const glm::vec2 arena = scene->getEnvironmentPointer()->entityPos;

    // заблокована клітинка всередині арени, найближча до її середини
    int bc = -1, br = -1;
    float bestDist = 1e9f;
    for (int c = 2; c < grid.cols - 2; ++c)
        for (int r = 2; r < grid.rows - 2; ++r) {
            const float d = std::hypot(c - grid.cols * 0.5f, r - grid.rows * 0.5f);
            if (grid.isBlocked(c, r) && d < bestDist) { bestDist = d; bc = c; br = r; }
        }
    CHECK(bc >= 0);
    if (bc < 0) return;

    const glm::vec2 goal = grid.cellToWorld(bc, br, arena);
    const PathStats path = Pathfinder::findPath(grid, scene->getRobot()->entityPos, goal, arena, PathAlgorithm::AStarEuclid);
    CHECK(path.found);
    if (!path.found || path.path.empty()) return;
    int c = 0, r = 0;
    CHECK(grid.worldToCell(path.path.back(), arena, c, r));
    CHECK(!grid.isBlocked(c, r));
    note("goal (%.0f, %.0f) is blocked, the path ends %.1f px from it", goal.x, goal.y, glm::distance(path.path.back(), goal));
}

// ================= Автопілот =================

TEST(autopilotArrives, "autopilot: reaches the goal behind obstacles without a single contact") {
    struct Case { const char* map; glm::vec2 goal; };
    const Case cases[] = {
        { "maps/open.json",      glm::vec2(912.0f, 650.0f) },
        { "maps/cluttered.json", glm::vec2(932.0f, 650.0f) },
        { "maps/maze.json",      glm::vec2(912.0f, 650.0f) },
    };
    for (const Case& c : cases) {
        const SimResult r = drive(c.map, { c.goal }, 30.0f);
        note("%-20s %5.2f s, %4.0f px, contacts %d, closest to an obstacle %.2f px, off the path rms %.2f px",
             c.map, r.elapsedTime, r.drivenDistance, r.contacts, r.minClearance, r.rmsCrossTrack);
        CHECK(r.arrived);
        CHECK(r.collisionSteps == 0);
        CHECK(glm::distance(r.finalPos, c.goal) <= 10.0f); // допуск прибуття
        CHECK(std::fabs(r.finalSpeed) <= 3.0f);
    }
}

TEST(autopilotAlgorithms, "autopilot: the maze is driven with every search algorithm") {
    for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
        SimConfig cfg;
        cfg.mapPath = "maps/maze.json";
        cfg.goals = { glm::vec2(912.0f, 650.0f) };
        cfg.algorithm = a;
        cfg.maxSeconds = 40.0f;
        cfg.writeFiles = false;
        cfg.quiet = true;
        const SimResult r = HeadlessSim::run(cfg);
        note("%-20s %5.2f s, %4.0f px", pathAlgorithmName(static_cast<PathAlgorithm>(a)), r.elapsedTime, r.drivenDistance);
        CHECK(r.arrived);
        CHECK(r.collisionSteps == 0);
    }
}

TEST(autopilotLidar, "autopilot: with the map built by the lidar the goal is reached too") {
    SimConfig cfg;
    cfg.mapPath = "maps/cluttered.json";
    cfg.goals = { glm::vec2(932.0f, 650.0f) };
    cfg.useLidar = true;
    cfg.maxSeconds = 45.0f;
    cfg.writeFiles = false;
    cfg.quiet = true;
    const SimResult r = HeadlessSim::run(cfg);
    note("%.2f s, %d plans (%.1f per second)", r.elapsedTime, r.replanCount, r.replanCount / std::max(r.elapsedTime, 0.001f));
    CHECK(r.arrived);
    CHECK(r.collisionSteps == 0);
    CHECK(r.replanCount <= 6.0f * r.elapsedTime); // не на кожному кроці фізики
}

TEST(autopilotRepeats, "autopilot: the same run gives the same numbers twice") {
    const SimResult a = drive("maps/maze.json", { glm::vec2(892.0f, 90.0f) }, 30.0f);
    const SimResult b = drive("maps/maze.json", { glm::vec2(892.0f, 90.0f) }, 30.0f);
    CHECK(a.arrived && b.arrived);
    CHECK(a.stepCount == b.stepCount);
    CHECK(a.drivenDistance == b.drivenDistance);
    CHECK(a.finalPos == b.finalPos);
}

// ================= Маршрути =================

TEST(routeInOrder, "route: four waypoints are visited in the order of the list") {
    const SimResult r = drive("maps/maze.json",
        { glm::vec2(940.0f, 660.0f), glm::vec2(940.0f, 80.0f), glm::vec2(520.0f, 380.0f), glm::vec2(100.0f, 660.0f) }, 120.0f);
    note("%.2f s, %.0f px, the worst stop is %.1f px from its waypoint", r.elapsedTime, r.drivenDistance, r.maxArrivalError);
    CHECK(r.arrived);
    CHECK((r.visitOrder == std::vector<int>{ 0, 1, 2, 3 }));
    CHECK(r.collisionSteps == 0);
    // шлях закінчується в центрі клітинки точки (до 14.2 px від неї) + допуск прибуття 10 px
    CHECK(r.maxArrivalError < 24.2f);
}

TEST(routeLoop, "route: with Loop the robot starts the next round after the last waypoint") {
    SimConfig cfg;
    cfg.mapPath = "maps/cluttered.json";
    cfg.goals = { glm::vec2(870.0f, 610.0f), glm::vec2(900.0f, 100.0f), glm::vec2(200.0f, 600.0f) };
    cfg.loopMission = true;
    cfg.maxSeconds = 60.0f;
    cfg.writeFiles = false;
    cfg.quiet = true;
    const SimResult r = HeadlessSim::run(cfg);
    note("60 s: %d waypoints reached, %d full rounds", r.goalsReached, r.completedLoops);
    CHECK(r.completedLoops >= 1);
    for (size_t i = 0; i < r.visitOrder.size(); ++i) CHECK(r.visitOrder[i] == static_cast<int>(i % 3));
}

TEST(routeWait, "route: the robot waits at a waypoint for its own wait time") {
    SimConfig cfg;
    cfg.mapPath = "maps/open.json";
    cfg.goals = { glm::vec2(300.0f, 200.0f), glm::vec2(500.0f, 200.0f) };
    cfg.goalSettings.resize(2);
    cfg.goalSettings[0].waitSeconds = 2.0f;
    cfg.maxSeconds = 60.0f;
    cfg.writeFiles = false;
    cfg.quiet = true;
    const SimResult r = HeadlessSim::run(cfg);
    note("waited %.2f s of %.2f s", r.waitTime, r.elapsedTime);
    CHECK(r.arrived);
    CHECK_NEAR(r.waitTime, 2.0f, 0.05f);
}

TEST(routeShortestOrder, "route: the shortest order beats the order of the list") {
    // старт і три точки на одній прямій: 0 -- B(10) -- C(20) -- A(30), у списку вони A, B, C
    const float x[] = { 0.0f, 30.0f, 10.0f, 20.0f };
    RouteOrder::CostTable cost(4, std::vector<float>(4, 0.0f));
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j) cost[i][j] = std::fabs(x[i] - x[j]);

    const std::vector<int> order = RouteOrder::shortestOrder(cost, false);
    CHECK((order == std::vector<int>{ 1, 2, 0 }));
    CHECK_NEAR(RouteOrder::routeCost(cost, order, false), 30.0f, 1e-3f);
    CHECK_NEAR(RouteOrder::routeCost(cost, { 0, 1, 2 }, false), 60.0f, 1e-3f);
}

// ================= Файли =================

TEST(fileRoute, "files: a route is read back exactly as it was saved") {
    std::filesystem::create_directories("results/scratch");
    const std::string file = "results/scratch/test_route.json";

    Mission mission;
    mission.append(glm::vec2(250.0f, 90.0f));
    mission.append(glm::vec2(250.0f, 170.0f));
    mission.append(glm::vec2(400.0f, 90.0f));
    mission.points[1].settings.useSpeed = true;
    mission.points[1].settings.speed = 120.0f;
    mission.points[1].settings.waitSeconds = 2.5f;
    mission.points[0].visited = true; // стан заїзду у файл не йде
    mission.loop = true;

    const RouteData saved = routeFromMission(mission, "test", "open.json");
    std::string error;
    CHECK(ConfigLoader::saveRoute(file, saved, &error));
    RouteData loaded;
    CHECK(ConfigLoader::loadRoute(file, loaded, error));
    CHECK(sameRouteContent(saved, loaded));
    CHECK(loaded.loop && loaded.points.size() == 3 && !loaded.points[0].visited);
    CHECK_NEAR(loaded.points[1].settings.waitSeconds, 2.5f, 1e-4f);

    RouteData notRoute;
    CHECK(!ConfigLoader::loadRoute("maps/open.json", notRoute, error)); // карта - не маршрут
}

TEST(fileMap, "files: a map is read back exactly as it was saved") {
    std::filesystem::create_directories("results/scratch");
    for (const char* map : MAPS) {
        auto original = ConfigLoader::loadScene(map, 1280, 720);
        CHECK(original != nullptr);
        if (!original) continue;
        const std::string copy = "results/scratch/test_map.json";
        std::string error;
        CHECK(ConfigLoader::saveScene(copy, original.get(), &error));
        auto again = ConfigLoader::loadScene(copy, 1280, 720);
        CHECK(again != nullptr);
        if (!again) continue;
        CHECK(ConfigLoader::mapToJson(original.get()) == ConfigLoader::mapToJson(again.get()));
    }
}

TEST(fileOldProfile, "files: a robot profile without the newer fields gets the defaults") {
    std::filesystem::create_directories("results/scratch");
    const std::string file = "results/scratch/test_old_profile.json";
    {
        std::ofstream f(file);
        f << R"({ "name": "old", "navigation": { "cell_size": 20.0 } })";
    }
    RobotProfile profile;
    std::string error;
    CHECK(ConfigLoader::loadRobotProfile(file, profile, error));
    CHECK_NEAR(profile.safetyMargin, 4.0f, 1e-3f);
    CHECK_NEAR(profile.autopilot.lookAheadDistance, 40.0f, 1e-3f);
    CHECK_NEAR(profile.autopilot.cruiseSpeed, 220.0f, 1e-3f);
}

// ================= Експерименти, консоль, редактор =================

TEST(experimentGroups, "experiment: groups of the swept parameters") {
    Experiment e;
    e.mapFile = "maps/open.json";
    SweepAxis algorithm;
    algorithm.param = SweepParam::Algorithm;
    algorithm.values = { 0.0f, 4.0f };
    SweepAxis lookAhead;
    lookAhead.param = SweepParam::LookAhead;
    lookAhead.values = { 20.0f, 40.0f, 60.0f };
    e.axes = { algorithm, lookAhead };

    const auto all = buildExperimentGroups(e); // 2 x 3
    CHECK(all.size() == 6);
    CHECK(all.front().label == "algorithm=AStarEuclid, look_ahead=20");
    CHECK(all.back().label == "algorithm=ThetaStar, look_ahead=60");

    e.sweepMode = SweepMode::OneAtATime; // базова група + по одній зміні
    CHECK(buildExperimentGroups(e).size() == 4);

    SweepAxis range;
    range.param = SweepParam::CruiseSpeed;
    range.isRange = true;
    range.from = 30.0f; range.to = 100.0f; range.step = 5.0f;
    CHECK(range.expanded().size() == 15);
}

TEST(consoleArguments, "console: three spellings of an option mean the same, a typo gets a hint") {
    const CliArgs::ModeSpec* simulate = Cli::findMode("simulate");
    CHECK(simulate != nullptr);
    if (!simulate) return;

    const CliArgs::Parsed a = CliArgs::parse(*simulate, { "maps/open.json", "--goal", "600,400", "--cell", "20" });
    const CliArgs::Parsed b = CliArgs::parse(*simulate, { "--map=maps/open.json", "--goal=600,400", "--cell=20" });
    const CliArgs::Parsed c = CliArgs::parse(*simulate, { "map=maps/open.json", "goal=600,400", "cell=20" });
    CHECK(a.ok() && b.ok() && c.ok());
    CHECK(a.text("goal") == b.text("goal") && b.text("goal") == c.text("goal"));
    CHECK(a.text("cell") == "20" && b.text("cell") == "20" && c.text("cell") == "20");

    const CliArgs::Parsed typo = CliArgs::parse(*simulate, { "maps/open.json", "--goal", "1,2", "--lookahed", "40" });
    CHECK(!typo.ok());
    CHECK(typo.error.find("lookahead") != std::string::npos);

    const CliArgs::Parsed notNumber = CliArgs::parse(*simulate, { "maps/open.json", "--goal", "1,2", "--cell", "abc" });
    CHECK(!notNumber.ok());
}

TEST(editorUndo, "editor: undo and redo walk the saved states") {
    UndoHistory<int> history(3);
    history.reset(1);
    CHECK(!history.observe(1)); // той самий стан - не крок
    CHECK(history.observe(2));
    CHECK(history.observe(3));

    const int* back = history.undo();
    CHECK(back && *back == 2);
    const int* forward = history.redo();
    CHECK(forward && *forward == 3);

    history.undo();
    CHECK(history.observe(7)); // новий крок після Undo: повертати вперед більше нічого
    CHECK(!history.canRedo());

    history.observe(8); // стани 2, 7, 8: найстаріший забуто
    CHECK(history.undoCount() == 2);
}

} // namespace

int main(int argc, char** argv) {
    const std::string filter = argc > 1 ? argv[1] : "";
    int ran = 0, failedTests = 0;
    for (const TestCase& test : allTests()) {
        if (!filter.empty() && std::string(test.name).find(filter) == std::string::npos) continue;
        std::printf("%s\n", test.name);
        std::fflush(stdout);
        const int before = failedChecks;
        test.run();
        ++ran;
        if (failedChecks != before) {
            ++failedTests;
            std::printf("  FAILED\n");
        } else {
            std::printf("  ok\n");
        }
    }
    std::printf("\n%d tests, %d failed\n", ran, failedTests);
    return failedTests == 0 ? 0 : 1;
}
