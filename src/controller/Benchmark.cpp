#include "Benchmark.h"
#include "ConfigLoader.h"
#include "HeadlessSim.h"
#include "Pathfinder.h"
#include "Scene.h"

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <random>
#include <sstream>

namespace {

double meanOf(const std::vector<double>& values) {
    if (values.empty()) return 0.0;
    double sum = 0.0;
    for (double v : values) sum += v;
    return sum / static_cast<double>(values.size());
}

// запас прямої видимості Theta* на час експерименту, потім повертає старий
struct LineOfSightMarginScope {
    int saved;
    explicit LineOfSightMarginScope(int margin) : saved(Pathfinder::lineOfSightMargin) {
        Pathfinder::lineOfSightMargin = std::clamp(margin, 0, 1);
    }
    ~LineOfSightMarginScope() { Pathfinder::lineOfSightMargin = saved; }
};

// карта + статична сітка з заданою клітинкою і запасом
std::unique_ptr<Scene> loadSceneWithGrid(const std::string& mapPath, float cellSize, float margin) {
    auto scene = ConfigLoader::loadScene(mapPath, 1280, 720);
    if (!scene || !scene->getRobot() || !scene->getEnvironmentPointer()) return nullptr;
    scene->pathfindingCellSize = cellSize;
    scene->safetyMargin = margin;
    scene->requestGridClear = true;
    scene->updateEditor(); // запікає статичну сітку
    return scene;
}

void openCsv(std::ofstream& csv, const std::string& path) {
    if (path.empty()) return;
    const std::filesystem::path p(path);
    if (p.has_parent_path()) std::filesystem::create_directories(p.parent_path());
    csv.open(path);
}

void writeSummaryFile(const std::string& csvPath, const std::string& text) {
    if (csvPath.empty()) return;
    const std::filesystem::path p(csvPath);
    std::ofstream out((p.parent_path() / (p.stem().string() + "_summary.txt")).string());
    if (out.is_open()) out << text;
}

} // namespace

// Випадкові пари старт - ціль на вільних клітинках
// rng() % n замість uniform_int_distribution: той залежить від бібліотеки
std::vector<Benchmark::Pair> Benchmark::randomPairs(const NavGrid& grid, const glm::vec2& arenaPos, int count, unsigned int seed) {
    std::vector<std::pair<int, int>> freeCells;
    for (int c = 0; c < grid.cols; ++c) {
        for (int r = 0; r < grid.rows; ++r) {
            if (!grid.isBlocked(c, r)) freeCells.emplace_back(c, r);
        }
    }

    std::vector<Pair> pairs;
    if (freeCells.size() < 2 || count <= 0) return pairs;

    std::mt19937 rng(seed);
    const int maxAttempts = count * 200; // на дуже малій карті далеких пар може не вистачити
    for (int attempt = 0; attempt < maxAttempts && static_cast<int>(pairs.size()) < count; ++attempt) {
        const auto [c1, r1] = freeCells[rng() % freeCells.size()];
        const auto [c2, r2] = freeCells[rng() % freeCells.size()];
        const float cells = std::hypot(static_cast<float>(c1 - c2), static_cast<float>(r1 - r2));
        if (cells < MIN_PAIR_DISTANCE_CELLS) continue;
        pairs.push_back({ grid.cellToWorld(c1, r1, arenaPos), grid.cellToWorld(c2, r2, arenaPos) });
    }
    return pairs;
}

// --benchmark: усі алгоритми на однакових парах, лише пошук шляху
Benchmark::Result Benchmark::run(const Config& cfg) {
    Result res;
    res.mapName = std::filesystem::path(cfg.mapPath).filename().string();
    const LineOfSightMarginScope losScope(cfg.losMargin);

    auto scene = loadSceneWithGrid(cfg.mapPath, cfg.cellSize, cfg.margin);
    if (!scene) {
        res.error = "cannot load map " + cfg.mapPath;
        return res;
    }
    const NavGrid& grid = scene->getNavGrid();
    const glm::vec2 arenaPos = scene->getEnvironmentPointer()->entityPos;

    res.cols = grid.cols;
    res.rows = grid.rows;
    for (int c = 0; c < grid.cols; ++c)
        for (int r = 0; r < grid.rows; ++r)
            if (!grid.isBlocked(c, r)) ++res.freeCells;

    const std::vector<Pair> pairs = randomPairs(grid, arenaPos, cfg.pairs, cfg.seed);
    res.pairs = static_cast<int>(pairs.size());
    if (pairs.empty()) {
        res.error = "not enough free cells on " + cfg.mapPath;
        return res;
    }

    std::ofstream csv;
    openCsv(csv, cfg.outCsv);
    if (!cfg.outCsv.empty() && !csv.is_open()) {
        res.error = "cannot write " + cfg.outCsv;
        return res;
    }
    if (csv.is_open()) {
        csv << "map,cell,margin,pair,start_x,start_y,goal_x,goal_y,algorithm,found,time_ms,expanded,length_px,points,turn_deg\n";
        csv << std::fixed;
    }

    // значення кожного алгоритму (лише пари зі знайденим шляхом)
    struct Collected {
        int found = 0;
        std::vector<double> times, expanded, lengths, ratios, points, turns;
    };
    std::vector<Collected> collected(PATH_ALGORITHM_COUNT);
    const int repeats = std::max(1, cfg.repeats);

    for (size_t p = 0; p < pairs.size(); ++p) {
        if (cfg.progress) cfg.progress(static_cast<int>(p), static_cast<int>(pairs.size()));
        std::vector<PathStats> rows;
        for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
            const PathAlgorithm algo = static_cast<PathAlgorithm>(a);
            PathStats row;
            std::vector<double> times;
            for (int rep = 0; rep < repeats; ++rep) {
                row = Pathfinder::findPath(grid, pairs[p].start, pairs[p].goal, arenaPos, algo);
                times.push_back(row.timeMs);
            }
            row.timeMs = medianOf(times); // шлях у всіх повторах той самий, різниться лише час
            rows.push_back(std::move(row));
        }

        // найкоротший шлях пари серед усіх алгоритмів
        float best = 0.0f;
        for (const PathStats& row : rows) {
            if (row.found && (best <= 0.0f || row.lengthPx < best)) best = row.lengthPx;
        }

        for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
            const PathStats& row = rows[a];
            if (csv.is_open()) {
                csv << res.mapName << "," << std::setprecision(0) << cfg.cellSize << "," << std::setprecision(1) << cfg.margin << ","
                    << p << "," << std::setprecision(1)
                    << pairs[p].start.x << "," << pairs[p].start.y << "," << pairs[p].goal.x << "," << pairs[p].goal.y << ","
                    << pathAlgorithmId(row.algorithm) << "," << (row.found ? 1 : 0) << ","
                    << std::setprecision(4) << row.timeMs << "," << row.expanded << ","
                    << std::setprecision(2) << row.lengthPx << "," << row.points << "," << row.turnDeg << "\n";
            }
            if (!row.found) continue;
            Collected& col = collected[a];
            ++col.found;
            col.times.push_back(row.timeMs);
            col.expanded.push_back(row.expanded);
            col.lengths.push_back(row.lengthPx);
            col.ratios.push_back(best > 0.0f ? 100.0 * row.lengthPx / best : 100.0);
            col.points.push_back(row.points);
            col.turns.push_back(row.turnDeg);
        }
    }
    if (cfg.progress) cfg.progress(static_cast<int>(pairs.size()), static_cast<int>(pairs.size()));

    for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) {
        const Collected& col = collected[a];
        AlgoSummary s;
        s.algorithm = static_cast<PathAlgorithm>(a);
        s.found = col.found;
        s.meanMs = meanOf(col.times);
        s.medianMs = medianOf(col.times);
        s.meanExpanded = meanOf(col.expanded);
        s.meanLength = meanOf(col.lengths);
        s.lengthVsBest = meanOf(col.ratios);
        s.meanPoints = meanOf(col.points);
        s.meanTurn = meanOf(col.turns);
        res.algorithms.push_back(s);
    }

    std::ostringstream text;
    text << "=== Benchmark: " << res.mapName << " (cell " << cfg.cellSize << " px, margin " << cfg.margin << " px, grid "
         << res.cols << "x" << res.rows << ", free cells " << res.freeCells << ", pairs " << res.pairs
         << ", seed " << cfg.seed << ", repeats " << repeats << ", Theta* line-of-sight margin " << Pathfinder::lineOfSightMargin << " cell) ===\n";
    text << std::left << std::setw(17) << "algorithm" << std::right
         << std::setw(9) << "found" << std::setw(11) << "mean_ms" << std::setw(11) << "median_ms"
         << std::setw(10) << "expanded" << std::setw(11) << "length_px" << std::setw(10) << "vs_best%"
         << std::setw(8) << "points" << std::setw(10) << "turn_deg" << "\n";
    for (const AlgoSummary& s : res.algorithms) {
        text << std::left << std::setw(17) << pathAlgorithmId(s.algorithm) << std::right << std::fixed
             << std::setw(5) << s.found << "/" << std::setw(3) << res.pairs
             << std::setprecision(4) << std::setw(11) << s.meanMs << std::setw(11) << s.medianMs
             << std::setprecision(1) << std::setw(10) << s.meanExpanded << std::setw(11) << s.meanLength
             << std::setprecision(2) << std::setw(10) << s.lengthVsBest
             << std::setprecision(1) << std::setw(8) << s.meanPoints << std::setw(10) << s.meanTurn << "\n";
    }
    res.summaryText = text.str();
    res.ok = true;

    if (!cfg.quiet) std::cout << res.summaryText;
    writeSummaryFile(cfg.outCsv, res.summaryText);
    return res;
}

// --drive-benchmark: робот проїжджає ті самі пари, окремо для кожного алгоритму
Benchmark::DriveResult Benchmark::runDrive(const DriveConfig& cfg) {
    DriveResult res;
    const std::string mapName = std::filesystem::path(cfg.mapPath).filename().string();
    const LineOfSightMarginScope losScope(cfg.losMargin);

    // сітка лише для вибору пар, HeadlessSim будує свою сцену
    auto scene = loadSceneWithGrid(cfg.mapPath, cfg.cellSize, cfg.margin);
    if (!scene) {
        res.error = "cannot load map " + cfg.mapPath;
        return res;
    }
    const std::vector<Pair> pairs = randomPairs(scene->getNavGrid(), scene->getEnvironmentPointer()->entityPos, cfg.pairs, cfg.seed);
    res.pairs = static_cast<int>(pairs.size());
    if (pairs.empty()) {
        res.error = "not enough free cells on " + cfg.mapPath;
        return res;
    }

    std::vector<int> algorithms = cfg.algorithms;
    if (algorithms.empty()) {
        for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) algorithms.push_back(a);
    }

    std::ofstream csv;
    openCsv(csv, cfg.outCsv);
    if (!cfg.outCsv.empty() && !csv.is_open()) {
        res.error = "cannot write " + cfg.outCsv;
        return res;
    }
    if (csv.is_open()) {
        csv << "map,cell,margin,lookahead,pair,algorithm,arrived,blocked,time_s,driven_px,planned_px,avg_speed,"
               "contacts,backoffs,min_clearance_px,cte_rms_px,cte_max_px,replans,expanded_total,plan_ms_total\n";
        csv << std::fixed;
    }

    // results[номер алгоритму у списку][номер пари]
    std::vector<std::vector<SimResult>> results(algorithms.size());

    for (size_t p = 0; p < pairs.size(); ++p) {
        for (size_t k = 0; k < algorithms.size(); ++k) {
            SimConfig sim;
            sim.mapPath = cfg.mapPath;
            sim.goals = { pairs[p].goal };
            sim.hasCustomStart = true;
            sim.customStart = pairs[p].start;
            sim.customStartAngle = 0.0f;   // робот дивиться праворуч
            sim.maxSeconds = cfg.maxSeconds;
            sim.autopilot.lookAheadDistance = cfg.lookAhead;
            sim.safetyMargin = cfg.margin;
            sim.cellSize = cfg.cellSize;
            sim.algorithm = algorithms[k];
            sim.writeFiles = false;
            sim.quiet = true;
            if (cfg.progress) cfg.progress(static_cast<int>(p * algorithms.size() + k), static_cast<int>(pairs.size() * algorithms.size()));
            const SimResult r = HeadlessSim::run(sim);
            results[k].push_back(r);

            if (csv.is_open()) {
                const float speed = (r.elapsedTime > 1e-3f) ? r.drivenDistance / r.elapsedTime : 0.0f;
                csv << mapName << "," << std::setprecision(0) << cfg.cellSize << "," << std::setprecision(1) << cfg.margin << ","
                    << cfg.lookAhead << "," << p << "," << pathAlgorithmId(static_cast<PathAlgorithm>(algorithms[k])) << ","
                    << (r.arrived ? 1 : 0) << "," << (r.blocked ? 1 : 0) << ","
                    << std::setprecision(3) << r.elapsedTime << "," << std::setprecision(2) << r.drivenDistance << ","
                    << r.plannedLength << "," << speed << "," << r.contacts << "," << r.backoffCount << ","
                    << r.minClearance << "," << r.rmsCrossTrack << "," << r.maxCrossTrack << "," << r.replanCount << ","
                    << r.expandedTotal << "," << std::setprecision(4) << r.planMsTotal << "\n";
            }
        }
    }
    if (cfg.progress) cfg.progress(static_cast<int>(pairs.size() * algorithms.size()), static_cast<int>(pairs.size() * algorithms.size()));

    // середні лише по парах, які доїхали всі алгоритми
    std::vector<bool> allArrived(pairs.size(), true);
    for (size_t p = 0; p < pairs.size(); ++p) {
        for (size_t k = 0; k < algorithms.size(); ++k) {
            if (!results[k][p].arrived) allArrived[p] = false;
        }
    }
    int commonPairs = 0;
    for (bool ok : allArrived) commonPairs += ok ? 1 : 0;

    for (size_t k = 0; k < algorithms.size(); ++k) {
        DriveSummary s;
        s.algorithm = static_cast<PathAlgorithm>(algorithms[k]);
        s.minClearance = 1.0e9;
        std::vector<double> times, driven, planned, speeds, crossTrack;
        for (size_t p = 0; p < pairs.size(); ++p) {
            const SimResult& r = results[k][p];
            ++s.runs;
            if (r.arrived) ++s.arrived;
            if (r.contacts > 0) ++s.runsWithContact;
            s.contacts += r.contacts;
            s.maxCrossTrack = std::max(s.maxCrossTrack, static_cast<double>(r.maxCrossTrack));
            s.minClearance = std::min(s.minClearance, static_cast<double>(r.minClearance));
            if (!allArrived[p]) continue;
            times.push_back(r.elapsedTime);
            driven.push_back(r.drivenDistance);
            planned.push_back(r.plannedLength);
            speeds.push_back(r.elapsedTime > 1e-3f ? r.drivenDistance / r.elapsedTime : 0.0);
            crossTrack.push_back(r.rmsCrossTrack);
        }
        s.meanTime = meanOf(times);
        s.meanDriven = meanOf(driven);
        s.meanPlanned = meanOf(planned);
        s.meanSpeed = meanOf(speeds);
        s.meanCrossTrack = meanOf(crossTrack);
        res.algorithms.push_back(s);
    }

    std::ostringstream text;
    text << "=== Drive benchmark: " << mapName << " (cell " << cfg.cellSize << " px, margin " << cfg.margin
         << " px, look-ahead " << cfg.lookAhead << " px, Theta* line-of-sight margin " << Pathfinder::lineOfSightMargin
         << " cell, pairs " << res.pairs << ", seed " << cfg.seed
         << "; means over the " << commonPairs << " pairs where every algorithm arrived) ===\n";
    text << std::left << std::setw(17) << "algorithm" << std::right
         << std::setw(9) << "arrived" << std::setw(9) << "contacts" << std::setw(11) << "runs_w_c"
         << std::setw(9) << "time_s" << std::setw(11) << "driven_px" << std::setw(12) << "planned_px"
         << std::setw(11) << "speed_px/s" << std::setw(9) << "cte_rms" << std::setw(9) << "cte_max"
         << std::setw(11) << "min_clear" << "\n";
    for (const DriveSummary& s : res.algorithms) {
        text << std::left << std::setw(17) << pathAlgorithmId(s.algorithm) << std::right << std::fixed
             << std::setw(5) << s.arrived << "/" << std::setw(3) << s.runs
             << std::setw(9) << s.contacts << std::setw(11) << s.runsWithContact
             << std::setprecision(2) << std::setw(9) << s.meanTime
             << std::setprecision(1) << std::setw(11) << s.meanDriven << std::setw(12) << s.meanPlanned
             << std::setw(11) << s.meanSpeed
             << std::setprecision(2) << std::setw(9) << s.meanCrossTrack << std::setw(9) << s.maxCrossTrack
             << std::setw(11) << s.minClearance << "\n";
    }
    res.summaryText = text.str();
    res.ok = true;

    if (!cfg.quiet) std::cout << res.summaryText;
    writeSummaryFile(cfg.outCsv, res.summaryText);
    return res;
}
