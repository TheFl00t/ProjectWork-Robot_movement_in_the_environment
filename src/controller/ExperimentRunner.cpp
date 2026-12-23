#include "ExperimentRunner.h"
#include "ConfigLoader.h"
#include "ExperimentFile.h"
#include "Console.h"
#include "ConsoleText.h"
#include "HeadlessSim.h"
#include "Pathfinder.h"
#include "Scene.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>

namespace fs = std::filesystem;

namespace {

// -1..1 із сирого виходу mt19937: uniform_real_distribution стандарт не фіксує
float randomSigned(std::mt19937& rng) {
    return static_cast<float>(static_cast<double>(rng()) / 4294967296.0 * 2.0 - 1.0);
}

double median(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const size_t mid = values.size() / 2;
    return (values.size() % 2 == 1) ? values[mid] : 0.5 * (values[mid - 1] + values[mid]);
}

// кома в назві зламала б стовпці CSV
std::string csvSafe(std::string text) {
    std::replace(text.begin(), text.end(), ',', '_');
    return text;
}

// Карта зі статичною сіткою для заданих параметрів робота
std::unique_ptr<Scene> loadSceneWithProfile(const std::string& mapFile, const RobotProfile& profile) {
    auto scene = ConfigLoader::loadScene(mapFile, 1280, 720);
    if (!scene || !scene->getRobot() || !scene->getEnvironmentPointer()) return nullptr;
    ConfigLoader::applyRobotProfile(*scene, profile);
    scene->selectedCostmapSource = 0;
    scene->useLidarForPathfinding = false;
    scene->requestGridClear = true;
    scene->updateEditor(); // запікає статичну сітку
    return scene;
}

bool cellBlocked(const NavGrid& grid, const glm::vec2& arenaPos, const glm::vec2& p) {
    int col = 0, row = 0;
    if (!grid.worldToCell(p, arenaPos, col, row)) return true; // поза ареною
    return grid.isBlocked(col, row);
}

std::string pointText(const glm::vec2& p) {
    std::ostringstream ss;
    ss << "(" << std::fixed << std::setprecision(0) << p.x << ", " << p.y << ")";
    return ss.str();
}

} // namespace

ExperimentRunner::ExperimentRunner() = default;
ExperimentRunner::~ExperimentRunner() {
    if (runActive) cancel(); // вікно закрили посеред заїзду
    finish();
}

int ExperimentRunner::totalRuns() const {
    return static_cast<int>(groupList.size() * caseList.size()) * experimentRepeats(exp);
}

bool ExperimentRunner::prepare(const Experiment& experimentIn) {
    exp = experimentIn;
    errors.clear();
    warnings.clear();
    groupList.clear();
    caseList.clear();
    startTable.clear();
    recordList.clear();
    nextRun = 0;
    finished = false;
    runFolder.clear();
    searchScene.reset();
    searchSceneGroup = -1;
    baseScene.reset();
    activeDrive.reset();
    runActive = false;
    cancelledFlag = false;

    // 1. Самі поля
    errors = checkExperimentFields(exp, &warnings);
    if (!errors.empty()) return false;

    // 2. Карта
    if (!fs::exists(fs::u8path(ConfigLoader::resolveDataPath(exp.mapFile)))) {
        errors.push_back("map file not found: " + exp.mapFile);
        return false;
    }
    baseScene = loadSceneWithProfile(exp.mapFile, exp.robot); // лишається для міні-карти вкладки Setup
    Scene* scene = baseScene.get();
    if (!scene) {
        errors.push_back("cannot load map " + exp.mapFile);
        return false;
    }
    const std::string checksum = ExperimentFile::mapChecksum(exp.mapFile);
    if (!exp.mapChecksum.empty() && checksum != exp.mapChecksum) {
        warnings.push_back("the map file " + exp.mapFile + " has changed since the experiment was saved");
    }
    const NavGrid& grid = scene->getNavGrid();
    const Environment* env = scene->getEnvironmentPointer();
    const glm::vec2 arenaPos = env->entityPos;
    const std::string mapName = fs::u8path(exp.mapFile).filename().u8string();

    // 3. Маршрути: файли або випадкові пари
    if (!exp.routes.random) {
        for (const std::string& file : exp.routes.files) {
            RouteData route;
            std::string err;
            if (!ConfigLoader::loadRoute(file, route, err)) {
                errors.push_back("route " + file + ": " + err);
                continue;
            }
            if (route.points.empty()) {
                errors.push_back("route " + file + " has no waypoints");
                continue;
            }
            int bad = -1;
            if (!routeInsideArena(route, arenaPos, env->width, env->height, &bad)) {
                errors.push_back("route " + file + ": waypoint #" + std::to_string(bad + 1) + " lies outside the arena");
                continue;
            }
            if (!route.mapFile.empty() && route.mapFile != mapName) {
                warnings.push_back("route " + file + " was made for map " + route.mapFile + ", the experiment uses " + mapName);
            }
            if (route.loop) warnings.push_back("route " + file + ": Loop is ignored in experiments (the route is driven once)");
            ExperimentCase c;
            c.name = fs::u8path(file).stem().u8string();
            c.shortestRoute = route.shortestRoute;
            for (const Waypoint& w : route.points) {
                c.goals.push_back(w.pos);
                c.settings.push_back(w.settings);
                // власне значення точки сильніше за параметр, що перебирається
                for (const SweepAxis& axis : exp.axes) {
                    const bool own = (axis.param == SweepParam::CruiseSpeed && w.settings.useSpeed)
                                  || (axis.param == SweepParam::Accel && w.settings.useAccel)
                                  || (axis.param == SweepParam::Brake && w.settings.useBrake)
                                  || (axis.param == SweepParam::TurnRateDeg && w.settings.useTurnRate)
                                  || (axis.param == SweepParam::TurnAccelDeg && w.settings.useTurnAccel);
                    if (own) {
                        warnings.push_back("route " + file + ": a waypoint has its own '" + sweepParamInfo(axis.param).key
                                           + "' - on the way to it the swept value is not used");
                    }
                }
            }
            caseList.push_back(c);
        }
        if (!errors.empty()) return false;
    } else {
        // випадкові пари центрів вільних клітинок, не ближче minDistance
        std::vector<std::pair<int, int>> freeCells;
        for (int c = 0; c < grid.cols; ++c) {
            for (int r = 0; r < grid.rows; ++r) {
                if (!grid.isBlocked(c, r)) freeCells.emplace_back(c, r);
            }
        }
        std::mt19937 rng(exp.routes.seed);
        const int maxAttempts = exp.routes.count * 200;
        for (int attempt = 0; attempt < maxAttempts && freeCells.size() >= 2
                              && static_cast<int>(caseList.size()) < exp.routes.count; ++attempt) {
            const auto [c1, r1] = freeCells[rng() % freeCells.size()];
            const auto [c2, r2] = freeCells[rng() % freeCells.size()];
            const glm::vec2 a = grid.cellToWorld(c1, r1, arenaPos);
            const glm::vec2 b = grid.cellToWorld(c2, r2, arenaPos);
            if (glm::distance(a, b) < exp.routes.minDistance || (c1 == c2 && r1 == r2)) continue;
            // пара без шляху між точками не годиться
            if (!Pathfinder::findPath(grid, a, b, arenaPos, pathAlgorithmFromIndex(exp.robot.algorithm)).found) continue;
            ExperimentCase c;
            c.name = "pair " + std::to_string(caseList.size() + 1);
            c.goals.push_back(b);
            c.hasOwnStart = true;
            c.ownStart = a;
            caseList.push_back(c);
        }
        if (caseList.empty()) {
            errors.push_back("random pairs: no pair of free cells at this distance on the map");
            return false;
        }
        if (static_cast<int>(caseList.size()) < exp.routes.count) {
            warnings.push_back("random pairs: only " + std::to_string(caseList.size()) + " of "
                               + std::to_string(exp.routes.count) + " pairs were found");
        }
    }

    // 4. Старт (для маршрутів із файлів): спавн карти або задані координати
    ExperimentStartPose baseStart;
    if (exp.start.useSpawn) {
        baseStart.position = scene->getRobot()->startPos;
        baseStart.headingDeg = glm::degrees(scene->getRobot()->startAngle);
    } else {
        baseStart.position = exp.start.position;
        baseStart.headingDeg = exp.start.headingDeg;
    }
    if (!exp.routes.random && cellBlocked(grid, arenaPos, baseStart.position)) {
        errors.push_back("the start " + pointText(baseStart.position) + " is inside an obstacle (or too close to one, or outside the arena)");
        return false;
    }

    // 5. Досяжність цілей з базовими параметрами
    for (ExperimentCase& c : caseList) {
        c.plannedPx = 0.0f;
        glm::vec2 from = c.hasOwnStart ? c.ownStart : baseStart.position;
        for (size_t g = 0; g < c.goals.size(); ++g) {
            const PathStats st = Pathfinder::findPath(grid, from, c.goals[g], arenaPos, pathAlgorithmFromIndex(exp.robot.algorithm));
            if (!st.found) {
                errors.push_back("route " + c.name + ": waypoint #" + std::to_string(g + 1) + " " + pointText(c.goals[g])
                                 + " cannot be reached from " + pointText(from));
            }
            c.plannedPx += st.lengthPx;
            from = c.goals[g];
        }
    }
    if (!errors.empty()) return false;

    // 6. Старти кожного повтору (однакові для всіх груп)
    const int repeats = experimentRepeats(exp);
    const bool jitter = exp.kind == ExperimentKind::Drive && (exp.jitter.positionPx > 0.0f || exp.jitter.headingDeg > 0.0f);
    std::mt19937 rng(exp.jitter.seed);
    for (const ExperimentCase& c : caseList) {
        ExperimentStartPose base = baseStart;
        if (c.hasOwnStart) {
            base.position = c.ownStart;
            base.headingDeg = 0.0f; // пари стартують однаково: робот дивиться праворуч
        }
        std::vector<ExperimentStartPose> row;
        for (int k = 0; k < repeats; ++k) {
            ExperimentStartPose pose = base;
            if (jitter) {
                // зсунутий старт не в перешкоді: до 30 спроб, інакше базовий
                for (int attempt = 0; attempt < 30; ++attempt) {
                    ExperimentStartPose candidate = base;
                    candidate.position.x += randomSigned(rng) * exp.jitter.positionPx;
                    candidate.position.y += randomSigned(rng) * exp.jitter.positionPx;
                    candidate.headingDeg += randomSigned(rng) * exp.jitter.headingDeg;
                    if (!cellBlocked(grid, arenaPos, candidate.position)) {
                        pose = candidate;
                        break;
                    }
                }
            }
            row.push_back(pose);
        }
        startTable.push_back(row);
    }

    // 7. Групи
    groupList = buildExperimentGroups(exp);
    if (groupList.empty()) {
        errors.push_back("the sweep gives no groups");
        return false;
    }
    return true;
}

bool ExperimentRunner::createFolder(const std::string& outputRoot) {
    char stamp[32] = "";
    const std::time_t now = std::time(nullptr);
    std::strftime(stamp, sizeof(stamp), "%Y%m%d_%H%M%S", std::localtime(&now));
    std::string name = ConfigLoader::sanitizeStemName(exp.name);
    if (name.empty()) name = "experiment";

    std::error_code ec;
    const fs::path root = fs::u8path(ConfigLoader::resolveDataPath(outputRoot));
    fs::path dir = root / fs::u8path(name + "_" + stamp);
    for (int n = 2; fs::exists(dir, ec); ++n) {
        dir = root / fs::u8path(name + "_" + stamp + "_" + std::to_string(n)); // два запуски за одну секунду
    }
    fs::create_directories(dir, ec);
    if (ec) {
        errors.push_back("cannot create the results folder " + dir.u8string());
        return false;
    }
    runFolder = dir.generic_u8string();

    // копії всього, з чого зроблено запуск (для повтору)
    fs::copy_file(fs::u8path(ConfigLoader::resolveDataPath(exp.mapFile)), dir / "map.json", fs::copy_options::overwrite_existing, ec);
    if (!exp.routes.random) {
        fs::create_directories(dir / "routes", ec);
        for (const std::string& file : exp.routes.files) {
            const fs::path src = fs::u8path(ConfigLoader::resolveDataPath(file));
            fs::copy_file(src, dir / "routes" / src.filename(), fs::copy_options::overwrite_existing, ec);
        }
    } else {
        std::ofstream pairs(dir / "pairs.csv");
        pairs << "pair,start_x,start_y,goal_x,goal_y\n" << std::fixed << std::setprecision(1);
        for (size_t i = 0; i < caseList.size(); ++i) {
            pairs << (i + 1) << "," << caseList[i].ownStart.x << "," << caseList[i].ownStart.y << ","
                  << caseList[i].goals[0].x << "," << caseList[i].goals[0].y << "\n";
        }
    }
    {
        std::ofstream startsCsv(dir / "starts.csv");
        startsCsv << "route,repeat,start_x,start_y,start_heading_deg\n" << std::fixed << std::setprecision(2);
        for (size_t c = 0; c < startTable.size(); ++c) {
            for (size_t k = 0; k < startTable[c].size(); ++k) {
                const ExperimentStartPose& s = startTable[c][k];
                startsCsv << csvSafe(caseList[c].name) << "," << k << "," << s.position.x << "," << s.position.y << "," << s.headingDeg << "\n";
            }
        }
    }
    Experiment copy = exp;
    copy.mapChecksum = ExperimentFile::mapChecksum(exp.mapFile); // сума тієї карти, на якій справді їхали
    std::string err;
    if (!ExperimentFile::save((dir / "experiment.json").u8string(), copy, &err)) {
        errors.push_back(err);
        return false;
    }

    runsCsv.open(dir / "runs.csv");
    if (!runsCsv.is_open()) {
        errors.push_back("cannot write runs.csv in " + runFolder);
        return false;
    }
    runsCsv << csvHeader() << "\n";
    return true;
}

bool ExperimentRunner::start(const Experiment& experimentIn, const std::string& outputRoot) {
    if (runsCsv.is_open()) runsCsv.close();
    if (!prepare(experimentIn)) return false;
    if (!outputRoot.empty() && !createFolder(outputRoot)) return false;
    startClock = std::chrono::steady_clock::now();
    return true;
}

SimConfig ExperimentRunner::driveConfig(const ExperimentRunRecord& r, const RobotProfile& profile, const ExperimentCase& c) const {
    SimConfig sim;
    sim.mapPath = exp.mapFile;
    sim.profile = &profile; // усі параметри робота цієї групи
    sim.autopilot = profile.autopilot;
    sim.algorithm = profile.algorithm;
    sim.useLidar = (profile.costmapSource == 1);
    sim.goals = c.goals;
    sim.goalSettings = c.settings;
    sim.shortestRoute = c.shortestRoute;
    sim.maxSeconds = exp.timeLimit;
    sim.hasCustomStart = true;
    sim.customStart = r.start.position;
    sim.customStartAngle = glm::radians(r.start.headingDeg);
    sim.writeFiles = false;
    sim.quiet = true;
    return sim;
}

void ExperimentRunner::beginDrive(const ExperimentRunRecord& r, const RobotProfile& profile, const ExperimentCase& c) {
    activeDrive = std::make_unique<HeadlessRun>();
    activeDrive->begin(driveConfig(r, profile, c)); // карта не читається = заїзд одразу закінчено, результат порожній
}

void ExperimentRunner::fillDriveRecord(ExperimentRunRecord& r, const SimResult& s, const ExperimentCase& c) const {
    r.ok = s.arrived;
    r.outcome = s.arrived ? "arrived" : (s.blocked ? "blocked" : "timeout");
    r.timeS = s.elapsedTime;
    r.drivenPx = s.drivenDistance;
    r.plannedPx = s.plannedLength;
    // середня швидкість руху, без часу стояння в точках
    const float moving = s.elapsedTime - s.waitTime;
    r.avgSpeed = (moving > 1e-3f) ? s.drivenDistance / moving : 0.0f;
    r.contacts = s.contacts;
    r.backoffs = s.backoffCount;
    r.minClearancePx = s.minClearance;
    r.cteRmsPx = s.rmsCrossTrack;
    r.cteMaxPx = s.maxCrossTrack;
    r.replans = s.replanCount;
    r.goalsReached = s.goalsReached;
    r.goalsTotal = static_cast<int>(c.goals.size());
    r.waitS = s.waitTime;
    r.expanded = s.expandedTotal;
    r.planMs = s.planMsTotal;
}

void ExperimentRunner::runSearch(ExperimentRunRecord& r, const RobotProfile& profile, const ExperimentCase& c) {
    if (searchSceneGroup != r.group || !searchScene) {
        searchScene = loadSceneWithProfile(exp.mapFile, profile); // сітка з розміром клітинки і запасом цієї групи
        searchSceneGroup = r.group;
    }
    r.outcome = "not_found";
    if (!searchScene) return;
    const NavGrid& grid = searchScene->getNavGrid();
    const glm::vec2 arenaPos = searchScene->getEnvironmentPointer()->entityPos;
    const PathAlgorithm algo = pathAlgorithmFromIndex(profile.algorithm);

    // маршрут із кількох точок = сума пошуків від точки до точки
    glm::vec2 from = r.start.position;
    bool found = true;
    for (const glm::vec2& goal : c.goals) {
        std::vector<double> times;
        PathStats st;
        for (int k = 0; k < std::max(1, exp.searchRepeats); ++k) {
            st = Pathfinder::findPath(grid, from, goal, arenaPos, algo);
            times.push_back(st.timeMs);
        }
        if (!st.found) {
            found = false;
            break;
        }
        r.planMs += median(times);
        r.expanded += st.expanded;
        r.lengthPx += st.lengthPx;
        r.points += static_cast<int>(st.points);
        r.turnDeg += st.turnDeg;
        from = goal;
    }
    r.ok = found;
    if (found) r.outcome = "found";
    r.goalsTotal = static_cast<int>(c.goals.size());
}

// номер заїзду -> (група, маршрут, повтор): повтор змінюється найшвидше
ExperimentRunRecord ExperimentRunner::runPlan(int runNumber) const {
    ExperimentRunRecord r;
    const int repeats = experimentRepeats(exp);
    const int caseCount = static_cast<int>(caseList.size());
    if (runNumber < 1 || runNumber > totalRuns() || caseCount == 0 || repeats == 0) return r;
    const int index = runNumber - 1;
    r.run = runNumber;
    r.group = index / (caseCount * repeats);
    r.route = (index / repeats) % caseCount;
    r.repeat = index % repeats;
    r.start = startTable[static_cast<size_t>(r.route)][static_cast<size_t>(r.repeat)];
    return r;
}

void ExperimentRunner::beginRun() {
    ExperimentRunRecord r = runPlan(nextRun + 1);
    const RobotProfile profile = experimentGroupProfile(exp, groupList[static_cast<size_t>(r.group)]);
    const ExperimentCase& c = caseList[static_cast<size_t>(r.route)];
    if (exp.kind == ExperimentKind::Search) runSearch(r, profile, c); // пошук короткий: рахується одразу
    else beginDrive(r, profile, c);
    activeRecord = r;
    runActive = true;
}

// рядок у runs.csv, наступний номер
void ExperimentRunner::completeRun() {
    if (activeDrive) {
        const SimResult s = activeDrive->finish();
        fillDriveRecord(activeRecord, s, caseList[static_cast<size_t>(activeRecord.route)]);
        activeDrive.reset();
    }
    runActive = false;
    recordList.push_back(activeRecord);
    if (runsCsv.is_open()) {
        runsCsv << csvRow(activeRecord) << "\n";
        runsCsv.flush(); // після скасування чи збою вже пораховане лишається у файлі
    }
    ++nextRun;
    if (done()) finish();
}

void ExperimentRunner::step() {
    if (done() || finished) return;
    if (!runActive) beginRun();
    if (activeDrive) {
        while (!activeDrive->advance(100000)) {}
    }
    completeRun();
}

// рахує, поки не вийде бюджет часу, заїзд продовжується наступного виклику
// числа ті самі, що й у step()
void ExperimentRunner::advance(double budgetMs) {
    const auto t0 = std::chrono::steady_clock::now();
    auto spentMs = [&t0]() {
        return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    };
    while (!done() && !finished) {
        if (!runActive) beginRun();
        if (activeDrive) {
            // 60 кроків фізики = пів секунди симуляції між перевірками годинника
            while (!activeDrive->advance(60)) {
                if (spentMs() >= budgetMs) return;
            }
        }
        completeRun();
        if (spentMs() >= budgetMs) return;
    }
}

// незавершений заїзд відкидається, пораховані лишаються
void ExperimentRunner::cancel() {
    if (finished) return;
    activeDrive.reset();
    runActive = false;
    cancelledFlag = true;
    finish();
}

// Оцінка часу. Drive: проба 2 с симуляції дає ціну секунди на цьому комп'ютері,
// тривалість заїзду - за довжиною шляху: середня швидкість ~0.45 крейсерської,
// плюс паузи в точках і секунда на розгін / зупинку. Search: проба = один пошук
double ExperimentRunner::estimateSeconds() {
    if (caseList.empty() || groupList.empty() || startTable.empty() || runActive) return 0.0;
    const int repeats = experimentRepeats(exp);
    const RobotProfile profile = experimentGroupProfile(exp, groupList[0]);
    auto seconds = [](std::chrono::steady_clock::time_point from) {
        return std::chrono::duration<double>(std::chrono::steady_clock::now() - from).count();
    };
    if (exp.kind == ExperimentKind::Search) {
        ExperimentRunRecord probe;
        probe.group = 0;
        probe.start = startTable[0][0];
        runSearch(probe, profile, caseList[0]); // перший виклик ще й будує сітку
        ExperimentRunRecord timed = probe;
        const auto t0 = std::chrono::steady_clock::now();
        runSearch(timed, profile, caseList[0]);
        return seconds(t0) * static_cast<double>(totalRuns());
    }
    ExperimentRunRecord probe;
    probe.start = startTable[0][0];
    const auto t0 = std::chrono::steady_clock::now();
    beginDrive(probe, profile, caseList[0]);
    activeDrive->advance(240);
    const double simDone = std::max(0.05, static_cast<double>(activeDrive->simTime()));
    const double wallPerSimSecond = seconds(t0) / simDone;
    activeDrive.reset();

    const double speed = std::max(20.0, 0.45 * std::min(exp.robot.autopilot.cruiseSpeed, exp.robot.maxSpeed));
    double simSeconds = 0.0;
    for (const ExperimentCase& c : caseList) {
        double one = c.plannedPx / speed + 1.0 * static_cast<double>(c.goals.size());
        for (const WaypointSettings& w : c.settings) one += w.waitSeconds;
        simSeconds += std::min(one, static_cast<double>(exp.timeLimit));
    }
    return simSeconds * static_cast<double>(groupList.size()) * repeats * wallPerSimSecond;
}

float ExperimentRunner::activeRunSimTime() const {
    return activeDrive ? activeDrive->simTime() : 0.0f;
}

std::string ExperimentRunner::csvHeader(bool withTimes) const {
    std::string h = "run,group";
    for (const SweepAxis& axis : exp.axes) h += std::string(",") + sweepParamInfo(axis.param).key;
    h += ",route,repeat,start_x,start_y,start_heading_deg,outcome";
    if (exp.kind == ExperimentKind::Search) {
        h += ",expanded,length_px,points,turn_deg";
        if (withTimes) h += ",search_ms";
    } else {
        h += ",time_s,driven_px,planned_px,avg_speed,contacts,backoffs,min_clearance_px,cte_rms_px,cte_max_px,"
             "replans,expanded,goals_reached,goals_total,wait_s";
        if (withTimes) h += ",plan_ms";
    }
    return h;
}

std::string ExperimentRunner::csvRow(const ExperimentRunRecord& r, bool withTimes) const {
    std::ostringstream ss;
    ss << std::fixed;
    ss << r.run << "," << r.group;
    const ExperimentGroup& group = groupList[static_cast<size_t>(r.group)];
    for (size_t i = 0; i < exp.axes.size(); ++i) ss << "," << sweepValueText(exp.axes[i].param, group.values[i]);
    ss << "," << csvSafe(caseList[static_cast<size_t>(r.route)].name) << "," << r.repeat << ","
       << std::setprecision(2) << r.start.position.x << "," << r.start.position.y << "," << r.start.headingDeg << "," << r.outcome;
    if (exp.kind == ExperimentKind::Search) {
        ss << "," << r.expanded << "," << std::setprecision(1) << r.lengthPx << "," << r.points << "," << r.turnDeg;
        if (withTimes) ss << "," << std::setprecision(4) << r.planMs;
    } else {
        ss << "," << std::setprecision(2) << r.timeS << "," << std::setprecision(1) << r.drivenPx << "," << r.plannedPx << ","
           << r.avgSpeed << "," << r.contacts << "," << r.backoffs << "," << std::setprecision(2) << r.minClearancePx << ","
           << r.cteRmsPx << "," << r.cteMaxPx << "," << r.replans << "," << r.expanded << "," << r.goalsReached << ","
           << r.goalsTotal << "," << r.waitS;
        if (withTimes) ss << "," << std::setprecision(3) << r.planMs;
    }
    return ss.str();
}

std::vector<ExperimentGroupSummary> ExperimentRunner::summaries() const {
    std::vector<ExperimentGroupSummary> out(groupList.size());
    for (const ExperimentRunRecord& r : recordList) {
        ExperimentGroupSummary& s = out[static_cast<size_t>(r.group)];
        ++s.runs;
        if (!r.ok) {
            ++s.failed; // невдалі в середні не входять
            continue;
        }
        if (s.ok == 0 || r.minClearancePx < s.minClearancePx) s.minClearancePx = r.minClearancePx;
        ++s.ok;
        s.contacts += r.contacts;
        s.meanTimeS += r.timeS;
        s.meanDrivenPx += r.drivenPx;
        s.meanSpeed += r.avgSpeed;
        s.meanCteRmsPx += r.cteRmsPx;
        s.meanExpanded += r.expanded;
        s.meanPlanMs += r.planMs;
        s.meanLengthPx += r.lengthPx;
        s.meanPoints += r.points;
        s.meanTurnDeg += r.turnDeg;
    }
    for (ExperimentGroupSummary& s : out) {
        if (s.ok == 0) continue;
        const double n = static_cast<double>(s.ok);
        s.meanTimeS /= n; s.meanDrivenPx /= n; s.meanSpeed /= n; s.meanCteRmsPx /= n; s.meanExpanded /= n;
        s.meanPlanMs /= n; s.meanLengthPx /= n; s.meanPoints /= n; s.meanTurnDeg /= n;
    }
    return out;
}

std::string ExperimentRunner::summaryText() const {
    const std::vector<ExperimentGroupSummary> sums = summaries();
    int failed = 0;
    for (const ExperimentGroupSummary& s : sums) failed += s.failed;
    size_t labelWidth = 5;
    for (const ExperimentGroup& g : groupList) labelWidth = std::max(labelWidth, g.label.size());
    const int w = static_cast<int>(labelWidth) + 2;

    std::ostringstream ss;
    ss << "Experiment: " << exp.name << " (" << (exp.kind == ExperimentKind::Search ? "search" : "drive") << "), map " << exp.mapFile << "\n";
    ss << groupList.size() << " groups x " << caseList.size() << " routes x " << experimentRepeats(exp) << " repeats = "
       << totalRuns() << " runs; done " << recordList.size() << ", failed " << failed << "\n";
    ss << "Means are taken over the successful runs of a group.\n\n";
    ss << std::fixed << std::left << std::setw(w) << "group" << std::right;
    if (exp.kind == ExperimentKind::Search) {
        ss << std::setw(6) << "runs" << std::setw(7) << "found" << std::setw(11) << "expanded" << std::setw(11) << "length_px"
           << std::setw(8) << "points" << std::setw(10) << "turn_deg" << std::setw(11) << "search_ms" << "\n";
        for (size_t g = 0; g < sums.size(); ++g) {
            const ExperimentGroupSummary& s = sums[g];
            ss << std::left << std::setw(w) << groupList[g].label << std::right << std::setw(6) << s.runs << std::setw(7) << s.ok
               << std::setprecision(1) << std::setw(11) << s.meanExpanded << std::setw(11) << s.meanLengthPx
               << std::setw(8) << s.meanPoints << std::setw(10) << s.meanTurnDeg << std::setprecision(4) << std::setw(11) << s.meanPlanMs << "\n";
        }
    } else {
        ss << std::setw(6) << "runs" << std::setw(6) << "ok" << std::setw(8) << "failed" << std::setw(9) << "time_s"
           << std::setw(11) << "driven_px" << std::setw(11) << "avg_speed" << std::setw(10) << "cte_rms" << std::setw(10) << "contacts"
           << std::setw(11) << "min_clear" << std::setw(10) << "expanded" << "\n";
        for (size_t g = 0; g < sums.size(); ++g) {
            const ExperimentGroupSummary& s = sums[g];
            ss << std::left << std::setw(w) << groupList[g].label << std::right << std::setw(6) << s.runs << std::setw(6) << s.ok
               << std::setw(8) << s.failed << std::setprecision(2) << std::setw(9) << s.meanTimeS << std::setprecision(1)
               << std::setw(11) << s.meanDrivenPx << std::setw(11) << s.meanSpeed << std::setprecision(2) << std::setw(10) << s.meanCteRmsPx
               << std::setw(10) << s.contacts << std::setw(11) << s.minClearancePx << std::setprecision(0) << std::setw(10) << s.meanExpanded << "\n";
        }
    }
    return ss.str();
}

void ExperimentRunner::finish() {
    if (finished) return;
    finished = true;
    if (runsCsv.is_open()) runsCsv.close();
    if (runFolder.empty()) return;
    const fs::path dir = fs::u8path(runFolder);
    {
        // run_info.json: довідка про запуск для вкладки Results
        int failed = 0;
        for (const ExperimentRunRecord& r : recordList) if (!r.ok) ++failed;
        nlohmann::ordered_json info;
        info["experiment"] = exp.name;
        info["type"] = (exp.kind == ExperimentKind::Search) ? "search" : "drive";
        info["map"] = exp.mapFile;
        info["planned_runs"] = totalRuns();
        info["done_runs"] = recordList.size();
        info["failed_runs"] = failed;
        info["cancelled"] = cancelledFlag;
        // час за годинником комп'ютера, не час симуляції
        info["duration_s"] = std::chrono::duration<double>(std::chrono::steady_clock::now() - startClock).count();
        info["warnings"] = warnings;
        std::ofstream infoFile(dir / "run_info.json");
        infoFile << info.dump(2) << "\n";
    }
    {
        std::ofstream txt(dir / "summary.txt");
        txt << summaryText();
        if (!warnings.empty()) {
            txt << "\nWarnings:\n";
            for (const std::string& wtext : warnings) txt << "- " << wtext << "\n";
        }
    }
    // те саме зведення таблицею
    std::ofstream csv(dir / "summary.csv");
    const std::vector<ExperimentGroupSummary> sums = summaries();
    csv << "group";
    for (const SweepAxis& axis : exp.axes) csv << "," << sweepParamInfo(axis.param).key;
    if (exp.kind == ExperimentKind::Search) csv << ",runs,found,mean_expanded,mean_length_px,mean_points,mean_turn_deg,mean_search_ms\n";
    else csv << ",runs,ok,failed,mean_time_s,mean_driven_px,mean_avg_speed,mean_cte_rms_px,contacts,min_clearance_px,mean_expanded,mean_plan_ms\n";
    csv << std::fixed;
    for (size_t g = 0; g < sums.size(); ++g) {
        const ExperimentGroupSummary& s = sums[g];
        csv << g;
        for (size_t i = 0; i < exp.axes.size(); ++i) csv << "," << sweepValueText(exp.axes[i].param, groupList[g].values[i]);
        if (exp.kind == ExperimentKind::Search) {
            csv << "," << s.runs << "," << s.ok << std::setprecision(1) << "," << s.meanExpanded << "," << s.meanLengthPx << ","
                << s.meanPoints << "," << s.meanTurnDeg << std::setprecision(4) << "," << s.meanPlanMs << "\n";
        } else {
            csv << "," << s.runs << "," << s.ok << "," << s.failed << std::setprecision(2) << "," << s.meanTimeS << std::setprecision(1)
                << "," << s.meanDrivenPx << "," << s.meanSpeed << std::setprecision(2) << "," << s.meanCteRmsPx << "," << s.contacts
                << "," << s.minClearancePx << std::setprecision(1) << "," << s.meanExpanded << std::setprecision(3) << "," << s.meanPlanMs << "\n";
        }
    }
}

// Консольний режим experiment: аргументи вже розібрав Cli
int ExperimentRunner::runFile(const std::string& file, const std::string& outRoot) {
    Experiment exp;
    std::string err;
    if (!ExperimentFile::load(file, exp, err)) {
        std::cerr << "[experiment] cannot read " << file << ": " << err << "\n";
        return 2;
    }
    ExperimentRunner runner;
    const bool started = runner.start(exp, outRoot);
    for (const std::string& w : runner.warnings) std::cout << "[experiment] warning: " << w << "\n";
    if (!started) {
        for (const std::string& e : runner.errors) std::cerr << "[experiment] error: " << e << "\n";
        return 2;
    }
    std::cout << "[experiment] " << exp.name << ": " << runner.groups().size() << " groups x " << runner.cases().size()
              << " routes x " << experimentRepeats(exp) << " repeats = " << runner.totalRuns() << " runs" << std::endl;
    // у терміналі один рядок прогресу, у файл чи конвеєр - рядок на кожен прогін
    const bool live = Console::outIsTerminal();
    ProgressLine progress;
    progress.begin("experiment", runner.totalRuns());
    if (live) progress.update(0);
    while (!runner.done()) {
        runner.step();
        const ExperimentRunRecord& r = runner.records().back();
        const std::string& group = runner.groups()[static_cast<size_t>(r.group)].label;
        const std::string& route = runner.cases()[static_cast<size_t>(r.route)].name;
        if (live) {
            progress.update(r.run, group + ", " + route);
            continue;
        }
        std::cout << "[experiment] " << r.run << "/" << runner.totalRuns() << "  " << group
                  << "  " << route << "  repeat " << r.repeat << "  -> " << r.outcome;
        if (exp.kind == ExperimentKind::Drive) std::cout << " " << std::fixed << std::setprecision(2) << r.timeS << " s";
        std::cout << std::endl;
    }
    const double took = progress.elapsedSeconds();
    progress.finish();
    std::cout << "\n" << runner.summaryText() << "\nResults folder: " << runner.folder() << "\n"
              << "Done in " << ConsoleText::formatDuration(took) << ". To look at the tables and charts: open the program, tab EXPERIMENTS, Results." << std::endl;
    return 0;
}
