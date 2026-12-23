#include "Cli.h"
#include "Benchmark.h"
#include "CliSession.h"
#include "CliWizard.h"
#include "ExperimentRunner.h"
#include "ConfigLoader.h"
#include "Console.h"
#include "../model/PathTypes.h"
#include "../model/RouteFile.h"
#include "../model/TextOrder.h"

#include <algorithm>
#include <filesystem>
#include <iostream>
#include <string>

namespace fs = std::filesystem;
using namespace CliArgs;
using ConsoleText::fixedNumber;
using ConsoleText::paint;
namespace Style = ConsoleText::Style;

namespace {

// для цієї помилки показується коротка довідка режиму
const char* const NOTHING_TO_DRIVE = "Nothing to drive: give a goal (--goal x,y), a route file (--route) or commands (--cmd).";

std::string programName = "RobotSimulation.exe"; // Cli::run ставить справжню назву з argv[0]
bool consoleApp = false; // це robotsim.exe: без аргументів сесія, а не вікно

// фарбуємо лише std::cout / std::cerr, текст у рядкових потоках лишається чистим
bool colorFor(const std::ostream& stream) {
    if (&stream == &std::cout) return Console::color();
    if (&stream == &std::cerr) return Console::errColor();
    return false;
}

void printError(std::ostream& err, const std::string& message) {
    err << paint("error:", Style::BoldRed, colorFor(err)) << " " << message << "\n";
}

std::vector<std::string> algorithmNames() {
    std::vector<std::string> names;
    for (int a = 0; a < PATH_ALGORITHM_COUNT; ++a) names.push_back(pathAlgorithmId(static_cast<PathAlgorithm>(a)));
    return names;
}

int algorithmIndex(const std::string& name) {
    const std::vector<std::string> names = algorithmNames();
    for (size_t i = 0; i < names.size(); ++i) {
        if (names[i] == name) return static_cast<int>(i);
    }
    return -1;
}

// опис режимів. Межі чисел широкі: лише відсікають помилки введення
std::vector<ModeSpec> buildModes() {
    std::vector<ModeSpec> list;
    const std::vector<std::string> algos = algorithmNames();

    {
        ModeSpec m;
        m.name = "simulate";
        m.summary = "one drive of the robot without the window; the trajectory goes to a CSV file";
        m.positionals = { "map" };
        m.examples = {
            "simulate open --goal 600,400",
            "simulate maze --route maze_tour --algo ThetaStar",
            "simulate open --goal 300,200 --wp-wait 2 --goal 800,600 --robot fast --out results/scratch/two.csv",
        };
        m.groups = {
            { "Files", {
                text("map", "file", "Map. A bare name is looked up in maps/ (open = maps/open.json). Default: config.json"),
                text("route", "file", "Route file from routes/: its waypoints, their own settings, Loop and Shortest route"),
                text("robot", "file", "Robot profile from robots/ (default: the built-in values). Options below override it"),
                text("out", "file", "CSV of the trajectory. Default: results/scratch/run.csv"),
            } },
            { "Task", {
                pair("goal", "x,y", "Goal of the autopilot. Several --goal = waypoints visited in this order"),
                flag("loop", "Drive the waypoints in a loop until the time limit"),
                flag("shortest", "The program chooses the order of the waypoints (shortest route)"),
                triple("cmd", "v,omega,sec", "Manual command instead of the autopilot: speed px/s, turn rad/s, duration s. May be repeated"),
                number("seconds", "s", 0.1, 36000.0, "Time limit of the run, simulation seconds (default 60)"),
            } },
            { "Own settings of a waypoint (written after its --goal)", {
                number("wp-speed", "px/s", 1.0, 5000.0, "Cruise speed on the way to this point"),
                number("wp-accel", "px/s^2", 1.0, 20000.0, "Acceleration on the way to this point"),
                number("wp-brake", "px/s^2", 1.0, 20000.0, "Braking on the way to this point"),
                number("wp-turn-rate", "rad/s", 0.01, 100.0, "Turn rate on the way to this point"),
                number("wp-turn-accel", "rad/s^2", 0.01, 1000.0, "Turn acceleration on the way to this point"),
                number("wp-wait", "s", 0.0, static_cast<double>(WAYPOINT_WAIT_MAX), "Wait at this point"),
            } },
            { "Start", {
                pair("start", "x,y", "Start position instead of the spawn point of the map"),
                number("heading", "deg", -3600.0, 3600.0, "Start heading, works together with --start (0 = right, positive = clockwise)"),
                number("v0", "px/s", -5000.0, 5000.0, "Speed of the robot at the start (it is already moving)"),
            } },
            { "Autopilot", {
                number("lookahead", "px", 1.0, 2000.0, "Look-ahead distance of pure pursuit"),
                number("cruise", "px/s", 1.0, 5000.0, "Cruise speed"),
                number("tolerance", "px", 0.1, 500.0, "Arrival tolerance"),
                flag("no-anti-osc", "Switch the anti-oscillation control off"),
                flag("lidar", "Plan on the Live Lidar map instead of the static one"),
            } },
            { "Robot", {
                number("max-speed", "px/s", 1.0, 5000.0, "Maximum linear speed"),
                number("turn-accel", "rad/s^2", 0.01, 1000.0, "Turn acceleration"),
            } },
            { "Planner", {
                number("cell", "px", 2.0, 200.0, "Cell size of the planning grid"),
                number("margin", "px", 0.0, 200.0, "Safety margin around obstacles"),
                choice("algo", "name", algos, "Path search algorithm (a number from 0 works too)"),
            } },
            { "Output", {
                number("metrics-from", "s", 0.0, 36000.0, "Count the cross-track error only after this time"),
                flag("plain", "Print the result as one line of name=value pairs (the form for scripts)"),
            } },
        };
        m.notes = { "The one-line form of the result is always saved next to the CSV as <out>_summary.txt." };
        list.push_back(m);
    }

    {
        ModeSpec m;
        m.name = "experiment";
        m.summary = "run an experiment file: every combination of its swept parameters on its routes";
        m.positionals = { "file", "out" };
        m.required = 1;
        m.examples = {
            "experiment maze_algorithms",
            "experiment open_lookahead out=results/scratch",
            "experiment experiments/cluttered_search.json",
        };
        m.groups = {
            { "Files", {
                text("file", "file", "Experiment file. A bare name is looked up in experiments/"),
                text("out", "folder", "Where the folder of this run is created. Default: results/experiments"),
            } },
        };
        m.notes = { "Every run gets its own folder with runs.csv, summary.csv, summary.txt and copies of the inputs." };
        list.push_back(m);
    }

    {
        ModeSpec m;
        m.name = "benchmark";
        m.summary = "path search only: every algorithm on the same random start / goal pairs";
        m.positionals = { "map", "out" };
        m.required = 1;
        m.examples = {
            "benchmark maze",
            "benchmark cluttered results/scratch/bench.csv pairs=500 cell=10",
            "benchmark open --seed 7 --repeats 9",
        };
        m.groups = {
            { "Files", {
                text("map", "file", "Map. A bare name is looked up in maps/"),
                text("out", "file", "CSV with one row per pair and algorithm. Default: results/scratch/bench_<map>.csv"),
            } },
            { "Pairs", {
                integer("pairs", "count", 1.0, 100000.0, "How many random pairs (default 200)"),
                integer("seed", "number", 0.0, 4294967295.0, "Seed of the random pairs: the same seed gives the same pairs (default 42)"),
                integer("repeats", "count", 1.0, 1000.0, "Every search is repeated, the time is the median (default 5)"),
            } },
            { "Planner", {
                number("cell", "px", 2.0, 200.0, "Cell size of the planning grid (default 20)"),
                number("margin", "px", 0.0, 200.0, "Safety margin around obstacles (default 4)"),
                integer("los-margin", "cells", 0.0, 1.0, "Line-of-sight margin of Theta* (default 1)"),
            } },
        };
        list.push_back(m);
    }

    {
        ModeSpec m;
        m.name = "drive-benchmark";
        m.summary = "the robot drives the same random pairs with physics and the autopilot, once per algorithm";
        m.positionals = { "map", "out" };
        m.required = 1;
        m.examples = {
            "drive-benchmark open",
            "drive-benchmark maze results/scratch/drive.csv pairs=50 lookahead=60",
            "drive-benchmark cluttered --algo AStarEuclid --algo ThetaStar",
        };
        std::vector<std::string> algosOrAll = algos;
        algosOrAll.push_back("all");
        m.groups = {
            { "Files", {
                text("map", "file", "Map. A bare name is looked up in maps/"),
                text("out", "file", "CSV with one row per pair and algorithm. Default: results/scratch/drive_<map>.csv"),
            } },
            { "Pairs", {
                integer("pairs", "count", 1.0, 100000.0, "How many random pairs (default 30)"),
                integer("seed", "number", 0.0, 4294967295.0, "Seed of the random pairs (default 42)"),
                number("seconds", "s", 0.1, 36000.0, "Time limit of one drive, simulation seconds (default 120)"),
            } },
            { "Planner and autopilot", {
                number("cell", "px", 2.0, 200.0, "Cell size of the planning grid (default 20)"),
                number("margin", "px", 0.0, 200.0, "Safety margin around obstacles (default 4)"),
                number("lookahead", "px", 1.0, 2000.0, "Look-ahead distance of the autopilot (default 40)"),
                integer("los-margin", "cells", 0.0, 1.0, "Line-of-sight margin of Theta* (default 1)"),
                choice("algo", "name", algosOrAll, "Algorithm to drive; may be repeated (default: all)"),
            } },
        };
        list.push_back(m);
    }

    return list;
}

bool fileExists(const std::string& relativeOrAbs) {
    std::error_code ec;
    return fs::is_regular_file(fs::u8path(ConfigLoader::resolveDataPath(relativeOrAbs)), ec);
}

// назви файлів .json у теці (без розширення), у природному порядку
std::vector<std::string> jsonStems(const std::string& folder) {
    std::vector<std::string> stems;
    std::error_code ec;
    const fs::path dir = ConfigLoader::getBaseDir() / fs::u8path(folder);
    if (!fs::is_directory(dir, ec)) return stems;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (lowerText(entry.path().extension().string()) == ".json") stems.push_back(entry.path().stem().u8string());
    }
    std::sort(stems.begin(), stems.end(), naturalTextLess);
    return stems;
}

std::string fileStem(const std::string& path) {
    return fs::u8path(path).stem().u8string();
}

std::string overviewText() {
    const std::string exe = Cli::exeName();
    std::string out = exe + " - 2D mobile robot simulator, console modes\n\nModes:\n";
    size_t width = 0;
    for (const ModeSpec& m : Cli::modes()) width = std::max(width, m.name.size());
    for (const ModeSpec& m : Cli::modes()) {
        out += "  " + m.name + std::string(width - m.name.size() + 2, ' ') + m.summary + "\n";
    }
    out += "  help" + std::string(width - 4 + 2, ' ') + "this text; \"help <mode>\" shows the options of one mode\n";
    out += "\nExamples:\n";
    out += "  " + exe + " simulate open --goal 600,400\n";
    out += "  " + exe + " experiment maze_algorithms\n";
    out += "  " + exe + " help simulate\n";
    out += "\n";
    if (consoleApp) out += "Started in a terminal without arguments, " + exe + " stays open and waits for commands (type /).\n";
    out += "In a terminal a mode without arguments (\"" + exe + " simulate\") asks for them step by step.\n"
           "A mode may also be written with dashes (--simulate). An option may be written as\n"
           "--name value, --name=value or name=value.\n"
           "Exit code: 0 done, 1 the run failed, 2 wrong arguments.\n";
    return out;
}

// "results/x/run.csv" -> "results/x/run_summary.txt"
std::string summaryPathOf(const std::string& csvPath) {
    const fs::path p = fs::u8path(csvPath);
    return (p.parent_path() / fs::u8path(p.stem().u8string() + "_summary.txt")).generic_u8string();
}

int runSimulate(const Parsed& parsed, const ModeSpec& mode, std::ostream& out, std::ostream& err) {
    SimConfig cfg;
    RobotProfile profile;
    std::string error;
    if (!Cli::simulateConfig(parsed, cfg, profile, error)) {
        printError(err, error);
        err << "\n";
        if (error == NOTHING_TO_DRIVE) err << ConsoleText::paintHelp(modeHelp(mode, Cli::exeName(), false), colorFor(err));
        else err << "Help: " << Cli::exeName() << " help " << mode.name << "\n";
        return 2;
    }
    // --plain: один рядок name=value (його друкує HeadlessSim), інакше вирівняний блок
    const bool plain = parsed.has("plain");
    cfg.quiet = !plain;
    HeadlessRun run;
    if (!run.begin(cfg)) {
        printError(err, "the map '" + cfg.mapPath + "' cannot be loaded (see the message above)");
        return 1;
    }
    while (!run.advance(100000)) {}
    const SimResult res = run.finish(); // пише CSV і файл підсумку
    if (plain) return 0;

    const bool color = colorFor(out);
    std::vector<ConsoleText::Row> rows = Cli::simulateReport(cfg, res);
    if (!rows.empty()) {
        // перший рядок Result: зелений - доїхав, червоний - шляху немає, жовтий - не встиг
        const char* code = res.arrived ? Style::BoldGreen : (res.blocked ? Style::BoldRed : Style::Yellow);
        if (cfg.goals.empty()) code = Style::Bold;
        rows[0].second = paint(rows[0].second, code, color);
    }
    out << ConsoleText::alignedRows(rows, color);
    if (cfg.writeFiles && !cfg.outCsv.empty()) {
        out << paint("Saved:", Style::Bold, color) << " " << cfg.outCsv << ", " << summaryPathOf(cfg.outCsv) << "\n";
    }
    return 0;
}

// рядок після таблиці бенчмарка: які файли записано і за який час
void printSaved(std::ostream& out, const std::string& csvPath, double seconds) {
    const bool color = colorFor(out);
    out << paint("Saved:", Style::Bold, color) << " " << csvPath << ", " << summaryPathOf(csvPath)
        << paint("  (done in " + ConsoleText::formatDuration(seconds) + ")", Style::Dim, color) << "\n";
}

int runBenchmark(const Parsed& parsed, std::ostream& out, std::ostream& err) {
    Benchmark::Config cfg;
    std::string error;
    if (!Cli::resolveFile("Map", parsed.text("map"), "maps", cfg.mapPath, error)) {
        printError(err, error);
        return 2;
    }
    cfg.outCsv = parsed.text("out", "results/scratch/bench_" + fileStem(cfg.mapPath) + ".csv");
    cfg.pairs = static_cast<int>(parsed.number("pairs", cfg.pairs));
    cfg.seed = static_cast<unsigned int>(parsed.number("seed", cfg.seed));
    cfg.repeats = static_cast<int>(parsed.number("repeats", cfg.repeats));
    cfg.cellSize = static_cast<float>(parsed.number("cell", cfg.cellSize));
    cfg.margin = static_cast<float>(parsed.number("margin", cfg.margin));
    cfg.losMargin = static_cast<int>(parsed.number("los-margin", cfg.losMargin));
    // скільки пар вийде насправді, відомо з першого виклику progress
    ProgressLine progress;
    bool started = false;
    cfg.progress = [&](int done, int total) {
        if (!started) { progress.begin("benchmark", total); started = true; }
        progress.update(done, "pairs");
    };
    cfg.quiet = true; // таблицю друкуємо самі, коли рядок прогресу прибрано
    const Benchmark::Result res = Benchmark::run(cfg);
    const double took = started ? progress.elapsedSeconds() : 0.0;
    progress.finish();
    if (!res.ok) {
        printError(err, res.error);
        return 1;
    }
    std::cout << res.summaryText;
    printSaved(out, cfg.outCsv, took);
    return 0;
}

int runDriveBenchmark(const Parsed& parsed, std::ostream& out, std::ostream& err) {
    Benchmark::DriveConfig cfg;
    std::string error;
    if (!Cli::resolveFile("Map", parsed.text("map"), "maps", cfg.mapPath, error)) {
        printError(err, error);
        return 2;
    }
    cfg.outCsv = parsed.text("out", "results/scratch/drive_" + fileStem(cfg.mapPath) + ".csv");
    cfg.pairs = static_cast<int>(parsed.number("pairs", cfg.pairs));
    cfg.seed = static_cast<unsigned int>(parsed.number("seed", cfg.seed));
    cfg.maxSeconds = static_cast<float>(parsed.number("seconds", cfg.maxSeconds));
    cfg.cellSize = static_cast<float>(parsed.number("cell", cfg.cellSize));
    cfg.margin = static_cast<float>(parsed.number("margin", cfg.margin));
    cfg.lookAhead = static_cast<float>(parsed.number("lookahead", cfg.lookAhead));
    cfg.losMargin = static_cast<int>(parsed.number("los-margin", cfg.losMargin));
    // ключ algo можна повторити, "all" або жодного - усі алгоритми
    for (const Arg& a : parsed.args) {
        if (a.name != "algo" || a.text == "all") continue;
        const int index = algorithmIndex(a.text);
        if (index >= 0) cfg.algorithms.push_back(index);
    }
    // усього проїздів = пари x алгоритми
    ProgressLine progress;
    bool started = false;
    cfg.progress = [&](int done, int total) {
        if (!started) { progress.begin("drive-benchmark", total); started = true; }
        progress.update(done, "drives");
    };
    cfg.quiet = true;
    const Benchmark::DriveResult res = Benchmark::runDrive(cfg);
    const double took = started ? progress.elapsedSeconds() : 0.0;
    progress.finish();
    if (!res.ok) {
        printError(err, res.error);
        return 1;
    }
    std::cout << res.summaryText;
    printSaved(out, cfg.outCsv, took);
    return 0;
}

int runExperiment(const Parsed& parsed, std::ostream& err) {
    std::string file, error;
    if (!Cli::resolveFile("Experiment", parsed.text("file"), "experiments", file, error)) {
        printError(err, error);
        return 2;
    }
    return ExperimentRunner::runFile(file, parsed.text("out", "results/experiments"));
}

} // namespace

const std::vector<ModeSpec>& Cli::modes() {
    static const std::vector<ModeSpec> list = buildModes();
    return list;
}

const ModeSpec* Cli::findMode(const std::string& name) {
    const std::string wanted = normalizeName(name);
    for (const ModeSpec& m : modes()) {
        if (m.name == wanted) return &m;
    }
    return nullptr;
}

bool Cli::resolveFile(const std::string& what, const std::string& written, const std::string& folder,
                      std::string& outPath, std::string& error) {
    for (const std::string& candidate : fileCandidates(written, folder)) {
        if (fileExists(candidate)) {
            outPath = candidate;
            return true;
        }
    }
    error = missingFileMessage(what, written, folder, jsonStems(folder));
    return false;
}

bool Cli::simulateConfig(const Parsed& parsed, SimConfig& cfg, RobotProfile& profile, std::string& error) {
    cfg = SimConfig();
    if (!resolveFile("Map", parsed.text("map", cfg.mapPath), "maps", cfg.mapPath, error)) return false;

    // профіль робота застосовується першим, де б не стояв --robot
    if (parsed.has("robot")) {
        std::string file, readError;
        if (!resolveFile("Robot profile", parsed.text("robot"), "robots", file, error)) return false;
        if (!ConfigLoader::loadRobotProfile(file, profile, readError)) {
            error = "Cannot read the robot profile '" + file + "': " + readError;
            return false;
        }
        cfg.profile = &profile;
        cfg.autopilot = profile.autopilot;
        cfg.algorithm = profile.algorithm;
        cfg.useLidar = (profile.costmapSource == 1);
    }

    // решта ключів у порядку командного рядка: --wp-... належать до --goal перед ними
    // --route замінює цілі, задані до нього
    for (const Arg& a : parsed.args) {
        const std::string& n = a.name;
        double number = 0.0;
        parseNumber(a.text, number); // значення вже перевірене розбором, для не-чисел лишається 0
        const float value = static_cast<float>(number);
        std::vector<double> parts;

        if (n == "goal") {
            parseNumberList(a.text, 2, parts);
            cfg.goals.emplace_back(static_cast<float>(parts[0]), static_cast<float>(parts[1]));
            cfg.goalSettings.emplace_back(); // налаштування цієї цілі задають наступні --wp-...
        } else if (n.rfind("wp-", 0) == 0) {
            if (cfg.goalSettings.empty()) {
                error = "--" + n + " must follow a --goal: it is an own setting of that waypoint.";
                return false;
            }
            WaypointSettings& s = cfg.goalSettings.back();
            if (n == "wp-speed")           { s.useSpeed = true;     s.speed = value; }      // px/s
            else if (n == "wp-accel")      { s.useAccel = true;     s.accel = value; }      // px/s^2
            else if (n == "wp-brake")      { s.useBrake = true;     s.brake = value; }      // px/s^2
            else if (n == "wp-turn-rate")  { s.useTurnRate = true;  s.turnRate = value; }   // рад/с
            else if (n == "wp-turn-accel") { s.useTurnAccel = true; s.turnAccel = value; }  // рад/с^2
            else if (n == "wp-wait")       { s.waitSeconds = value; }                       // с
        } else if (n == "cmd") {
            parseNumberList(a.text, 3, parts);
            ManualCmdSegment seg;
            seg.v = static_cast<float>(parts[0]);
            seg.omega = static_cast<float>(parts[1]);
            seg.seconds = static_cast<float>(parts[2]);
            cfg.commands.push_back(seg);
        } else if (n == "route") {
            std::string file, readError;
            RouteData route;
            if (!resolveFile("Route", a.text, "routes", file, error)) return false;
            if (!ConfigLoader::loadRoute(file, route, readError)) {
                error = "Cannot read the route '" + file + "': " + readError;
                return false;
            }
            cfg.goals.clear();
            cfg.goalSettings.clear();
            for (const Waypoint& w : route.points) {
                cfg.goals.push_back(w.pos);
                cfg.goalSettings.push_back(w.settings);
            }
            cfg.loopMission = route.loop;
            cfg.shortestRoute = route.shortestRoute;
        } else if (n == "start") {
            parseNumberList(a.text, 2, parts);
            cfg.hasCustomStart = true;
            cfg.customStart = glm::vec2(static_cast<float>(parts[0]), static_cast<float>(parts[1]));
        }
        else if (n == "heading")      cfg.customStartAngle = glm::radians(value); // діє разом із --start
        else if (n == "v0")           cfg.initialSpeed = value;
        else if (n == "seconds")      cfg.maxSeconds = value;
        else if (n == "out")          cfg.outCsv = a.text;
        else if (n == "loop")         cfg.loopMission = true;   // по колу (потрібно дві або більше цілей)
        else if (n == "shortest")     cfg.shortestRoute = true; // порядок точок обирає програма
        else if (n == "lidar")        cfg.useLidar = true;
        else if (n == "lookahead")    cfg.autopilot.lookAheadDistance = value;
        else if (n == "cruise")       cfg.autopilot.cruiseSpeed = value;
        else if (n == "tolerance")    cfg.autopilot.arrivalTolerance = value;
        else if (n == "no-anti-osc")  cfg.autopilot.antiOscillation = false;
        else if (n == "max-speed")    cfg.maxSpeed = value;
        else if (n == "turn-accel")   cfg.angularAccel = value;
        else if (n == "margin")       cfg.safetyMargin = value;
        else if (n == "cell")         cfg.cellSize = value;
        else if (n == "algo")         cfg.algorithm = algorithmIndex(a.text);
        else if (n == "metrics-from") cfg.metricsFromTime = value;
        // "map" і "robot" оброблено вище
    }

    if (cfg.goals.empty() && cfg.commands.empty() && !parsed.has("v0")) {
        error = NOTHING_TO_DRIVE;
        return false;
    }
    return true;
}

const std::string& Cli::exeName() {
    return programName;
}

std::vector<ConsoleText::Row> Cli::simulateReport(const SimConfig& cfg, const SimResult& res) {
    std::vector<ConsoleText::Row> rows;
    const bool autopilot = !cfg.goals.empty(); // без цілей заїзд - це ручні команди (--cmd)

    std::string result;
    if (!autopilot) result = "commands done";
    else if (res.arrived) result = "arrived";
    else if (res.blocked) result = "blocked (no path to the goal)";
    else result = cfg.loopMission ? "stopped at the time limit (loop)" : "not arrived (time limit)";
    rows.push_back({ "Result", result });
    rows.push_back({ "Map", cfg.mapPath });

    if (autopilot) {
        rows.push_back({ "Algorithm", pathAlgorithmId(pathAlgorithmFromIndex(cfg.algorithm)) });
        std::string goals = std::to_string(res.goalsReached) + " of " + std::to_string(cfg.goals.size());
        if (cfg.loopMission) goals = std::to_string(res.goalsReached) + ", full loops " + std::to_string(res.completedLoops);
        rows.push_back({ "Goals reached", goals });
    }

    std::string time = fixedNumber(res.elapsedTime, 2) + " s";
    if (res.waitTime > 0.0f) time += " (of them " + fixedNumber(res.waitTime, 2) + " s waiting at waypoints)";
    rows.push_back({ "Time", time });

    std::string driven = fixedNumber(res.drivenDistance, 2) + " px";
    if (autopilot) driven += " (planned " + fixedNumber(res.plannedLength, 2) + " px)";
    rows.push_back({ "Driven", driven });

    // середня швидкість за час руху, без стояння в точках
    const float moving = res.elapsedTime - res.waitTime;
    rows.push_back({ "Average speed", fixedNumber(moving > 1e-3f ? res.drivenDistance / moving : 0.0f, 2) + " px/s" });

    if (autopilot) {
        rows.push_back({ "Cross-track", fixedNumber(res.rmsCrossTrack, 2) + " px RMS, " + fixedNumber(res.maxCrossTrack, 2) + " px max" });
    }
    std::string contacts = std::to_string(res.contacts);
    if (res.backoffCount > 0) contacts += ", back-offs " + std::to_string(res.backoffCount);
    rows.push_back({ "Contacts", contacts });
    rows.push_back({ "Min clearance", fixedNumber(res.minClearance, 2) + " px" });
    if (autopilot) rows.push_back({ "Re-plans", std::to_string(res.replanCount) });
    rows.push_back({ "Final position", "(" + fixedNumber(res.finalPos.x, 2) + ", " + fixedNumber(res.finalPos.y, 2) + "), speed "
                                       + fixedNumber(res.finalSpeed, 2) + " px/s" });
    return rows;
}

int Cli::runTokens(const std::vector<std::string>& tokens, std::ostream& out, std::ostream& err) {
    auto showHelp = [&](const std::string& text) { out << ConsoleText::paintHelp(text, colorFor(out)); };
    if (tokens.empty()) {
        showHelp(overviewText());
        return 0;
    }

    // help, --help, -h, "help simulate" - довідка одного режиму
    if (isHelpWord(tokens[0])) {
        if (tokens.size() > 1) {
            if (const ModeSpec* mode = findMode(tokens[1])) {
                showHelp(modeHelp(*mode, exeName()));
                return 0;
            }
        }
        showHelp(overviewText());
        return 0;
    }

    const ModeSpec* mode = findMode(tokens[0]);
    if (!mode) {
        std::vector<std::string> names;
        for (const ModeSpec& m : modes()) names.push_back(m.name);
        names.push_back("help");
        std::string message = "Unknown mode '" + tokens[0] + "'.";
        const std::string near = closestName(normalizeName(tokens[0]), names);
        if (!near.empty()) message += " Did you mean " + near + "?";
        printError(err, message);
        err << "Modes: " << joinNames(names) << ".\nHelp: " << exeName() << " help\n";
        return 2;
    }

    const Parsed parsed = parse(*mode, std::vector<std::string>(tokens.begin() + 1, tokens.end()));
    if (parsed.helpAsked) {
        showHelp(modeHelp(*mode, exeName()));
        return 0;
    }
    if (!parsed.ok()) {
        printError(err, parsed.error);
        err << "\n";
        if (parsed.missingRequired) err << ConsoleText::paintHelp(modeHelp(*mode, exeName(), false), colorFor(err)); // приклади й Usage
        else err << "Help: " << exeName() << " help " << mode->name << "\n";
        return 2;
    }

    if (mode->name == "simulate") return runSimulate(parsed, *mode, out, err);
    if (mode->name == "experiment") return runExperiment(parsed, err);
    if (mode->name == "benchmark") return runBenchmark(parsed, out, err);
    if (mode->name == "drive-benchmark") return runDriveBenchmark(parsed, out, err);
    return 2;
}

int Cli::runConsoleApp(int argc, char** argv) {
    consoleApp = true;
    return run(argc, argv);
}

int Cli::run(int argc, char** argv) {
    Console::init();
    // назва програми в довідці - та, якою її запустили (без теки)
    if (argc > 0 && argv[0] && argv[0][0] != '\0') {
        const std::string name = fs::u8path(argv[0]).filename().u8string();
        if (!name.empty()) programName = name;
    }
    std::vector<std::string> tokens;
    for (int i = 1; i < argc; ++i) tokens.push_back(argv[i]);

    // robotsim.exe без аргументів у терміналі: сесія
    // не в терміналі - список режимів
    if (tokens.empty() && consoleApp && Console::interactive()) {
        ConsoleTerminal terminal;
        return CliSession::run(terminal, exeName(), std::cout, std::cerr);
    }

    // режим без аргументів у терміналі: аргументи запитує майстер
    // не в терміналі запитань немає: помилка й довідка (код 2)
    if (tokens.size() == 1 && Console::interactive()) {
        const ModeSpec* mode = findMode(tokens[0]);
        if (mode && CliWizard::available(mode->name)) {
            ConsoleTerminal terminal;
            std::vector<std::string> built;
            if (CliWizard::run(*mode, CliWizard::loadData(), exeName(), terminal, built) != CliWizard::Result::Run) return 0;
            tokens = built;
        }
    }
    return runTokens(tokens, std::cout, std::cerr);
}
