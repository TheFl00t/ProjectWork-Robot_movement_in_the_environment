#include "CliWizard.h"
#include "Benchmark.h"
#include "ConfigLoader.h"
#include "ConsoleText.h"
#include "ExperimentFile.h"
#include "HeadlessSim.h"
#include "../model/PathTypes.h"
#include "../model/TextOrder.h"

#include <algorithm>
#include <filesystem>

namespace fs = std::filesystem;
using namespace ConsoleInput;
using ConsoleWidgets::Outcome;
using ConsoleWidgets::Row;
using ConsoleText::paint;
namespace Style = ConsoleText::Style;

namespace CliWizard {

namespace {

// файли .json теки без розширення, у природному порядку
std::vector<std::string> jsonStems(const std::string& folder) {
    std::vector<std::string> stems;
    std::error_code ec;
    const fs::path dir = ConfigLoader::getBaseDir() / fs::u8path(folder);
    if (!fs::is_directory(dir, ec)) return stems;
    for (const auto& entry : fs::directory_iterator(dir, ec)) {
        if (!entry.is_regular_file(ec)) continue;
        if (lowerAscii(entry.path().extension().string()) == ".json") stems.push_back(entry.path().stem().u8string());
    }
    std::sort(stems.begin(), stems.end(), naturalTextLess);
    return stems;
}

Step rowsStep(const std::string& id, const std::string& title, Emit emit, const std::string& option = "") {
    Step s;
    s.id = id;
    s.title = title;
    s.kind = StepKind::Rows;
    s.emit = emit;
    s.option = option;
    return s;
}

Step lineStep(const std::string& id, const std::string& title, Emit emit, const std::string& option,
              const std::string& defaultValue, const std::string& hint) {
    Step s;
    s.id = id;
    s.title = title;
    s.kind = StepKind::Line;
    s.emit = emit;
    s.option = option;
    s.defaultValue = defaultValue;
    s.hint = hint;
    return s;
}

Step mapStep(const Data& data) {
    Step s = rowsStep("map", "Map", Emit::Positional);
    for (const std::string& m : data.maps) s.rows.push_back({ m, "", m });
    return s;
}

// список алгоритмів, перший рядок - не задавати ключ
Step algorithmStep(const std::string& firstLabel, const std::string& firstNote) {
    Step s = rowsStep("algo", "Algorithm", Emit::Option, "algo");
    s.rows.push_back({ firstLabel, firstNote, "" });
    for (int i = 0; i < PATH_ALGORITHM_COUNT; ++i) {
        const PathAlgorithm algo = static_cast<PathAlgorithm>(i);
        s.rows.push_back({ pathAlgorithmName(algo), "", pathAlgorithmId(algo) });
    }
    return s;
}

Step extraStep(const std::string& modeName) {
    return lineStep("extra", "Other options", Emit::Extra, "", "",
                    "Any other options of the mode, for example: --cell 10. Empty = none. The full list: help " + modeName);
}

// текст відповіді для згорнутого рядка
std::string answerText(const Step& step, const std::string& answer) {
    if (step.kind == StepKind::Rows) {
        for (const Row& r : step.rows) {
            if (r.value == answer) return r.label;
        }
        return answer;
    }
    return answer.empty() ? "(none)" : answer;
}

} // namespace

Data loadData() {
    Data data;
    data.maps = jsonStems("maps");
    data.robots = jsonStems("robots");
    data.experiments = ExperimentFile::list();
    for (const ConfigLoader::RouteFileInfo& r : ConfigLoader::listRoutes()) {
        data.routes.push_back({ r.stem, fs::u8path(r.mapFile).stem().u8string() });
    }
    return data;
}

bool available(const std::string& modeName) {
    return modeName == "simulate" || modeName == "experiment" || modeName == "benchmark" || modeName == "drive-benchmark";
}

std::vector<Step> steps(const std::string& modeName, const Data& data, const Answers& answers) {
    std::vector<Step> list;

    if (modeName == "simulate") {
        const SimConfig defaults;
        list.push_back(mapStep(data));

        Step task = rowsStep("task", "Drive to", Emit::None);
        task.rows.push_back({ "Goal points", "typed as x,y", "goals" });
        if (!data.routes.empty()) task.rows.push_back({ "A route file", "a saved route from routes/", "route" });
        list.push_back(task);

        Step goals = lineStep("goals", "Goal points", Emit::Goals, "", "",
                              "A point is x,y in world pixels. Several points are driven in order: 600,400 100,100");
        goals.required = true;
        goals.whenStep = "task";
        goals.whenValue = "goals";
        list.push_back(goals);

        // маршрути вибраної карти першими (з іншої карти теж можна взяти)
        Step route = rowsStep("route", "Route", Emit::Option, "route");
        const auto mapIt = answers.find("map");
        const std::string map = (mapIt != answers.end()) ? mapIt->second : std::string();
        for (int pass = 0; pass < 2; ++pass) {
            for (const RouteInfo& r : data.routes) {
                const bool same = (r.map == map);
                if (same != (pass == 0)) continue;
                route.rows.push_back({ r.stem, r.map.empty() ? "" : (same ? "made for this map" : "made for the map " + r.map), r.stem });
            }
        }
        route.whenStep = "task";
        route.whenValue = "route";
        list.push_back(route);

        Step robot = rowsStep("robot", "Robot", Emit::Option, "robot");
        robot.rows.push_back({ "Default robot", "the built-in values", "" });
        for (const std::string& r : data.robots) robot.rows.push_back({ r, "profile from robots/", r });
        list.push_back(robot);

        list.push_back(algorithmStep("Default", "the algorithm of the robot profile; A* (Euclidean) without a profile"));
        list.push_back(lineStep("seconds", "Time limit, s", Emit::Option, "seconds", CliArgs::numberText(defaults.maxSeconds),
                                "Simulation seconds after which the drive is stopped"));
        list.push_back(lineStep("out", "Trajectory file", Emit::Option, "out", defaults.outCsv,
                                "CSV with one row per physics step"));
        list.push_back(extraStep(modeName));
    } else if (modeName == "experiment") {
        Step file = rowsStep("file", "Experiment", Emit::Positional);
        for (const std::string& e : data.experiments) file.rows.push_back({ e, "", e });
        list.push_back(file);
        list.push_back(lineStep("out", "Results folder", Emit::Option, "out", "results/experiments",
                                "The run gets its own folder inside this one"));
    } else if (modeName == "benchmark") {
        const Benchmark::Config defaults;
        list.push_back(mapStep(data));
        list.push_back(lineStep("pairs", "Random pairs", Emit::Option, "pairs", std::to_string(defaults.pairs),
                                "How many start / goal pairs every algorithm searches"));
        list.push_back(lineStep("seed", "Seed", Emit::Option, "seed", std::to_string(defaults.seed),
                                "The same seed gives the same pairs"));
        list.push_back(lineStep("cell", "Cell size, px", Emit::Option, "cell", CliArgs::numberText(defaults.cellSize),
                                "Cell of the planning grid"));
        list.push_back(lineStep("repeats", "Repeats", Emit::Option, "repeats", std::to_string(defaults.repeats),
                                "Every search is repeated, the time is the median"));
        list.push_back(extraStep(modeName));
    } else if (modeName == "drive-benchmark") {
        const Benchmark::DriveConfig defaults;
        list.push_back(mapStep(data));
        list.push_back(algorithmStep("All algorithms", "every pair is driven once per algorithm"));
        list.push_back(lineStep("pairs", "Random pairs", Emit::Option, "pairs", std::to_string(defaults.pairs),
                                "How many start / goal pairs the robot drives"));
        list.push_back(lineStep("seconds", "Time limit of a drive, s", Emit::Option, "seconds", CliArgs::numberText(defaults.maxSeconds),
                                "Simulation seconds after which one drive is stopped"));
        list.push_back(lineStep("seed", "Seed", Emit::Option, "seed", std::to_string(defaults.seed),
                                "The same seed gives the same pairs"));
        list.push_back(extraStep(modeName));
    }
    return list;
}

bool stepActive(const Step& step, const Answers& answers) {
    if (step.whenStep.empty()) return true;
    const auto it = answers.find(step.whenStep);
    return it != answers.end() && it->second == step.whenValue;
}

std::vector<std::string> splitWords(const std::string& line) {
    std::vector<std::string> words;
    std::string word;
    bool inQuotes = false, started = false;
    for (char c : line) {
        if (c == '"') {
            inQuotes = !inQuotes;
            started = true; // "" - порожній, але аргумент
        } else if (c == ' ' && !inQuotes) {
            if (started) words.push_back(word);
            word.clear();
            started = false;
        } else {
            word += c;
            started = true;
        }
    }
    if (started) words.push_back(word);
    return words;
}

std::vector<std::string> tokens(const std::string& modeName, const std::vector<Step>& stepList, const Answers& answers) {
    std::vector<std::string> out = { modeName };
    for (const Step& step : stepList) {
        if (!stepActive(step, answers)) continue;
        const auto it = answers.find(step.id);
        if (it == answers.end()) continue;
        const std::string& answer = it->second;
        switch (step.emit) {
            case Emit::None: break;
            case Emit::Positional:
                if (!answer.empty()) out.push_back(answer);
                break;
            case Emit::Option:
                // типове значення ключа не потребує
                if (answer.empty() || (step.kind == StepKind::Line && answer == step.defaultValue)) break;
                out.push_back("--" + step.option);
                out.push_back(answer);
                break;
            case Emit::Goals:
                for (const std::string& point : splitWords(answer)) {
                    out.push_back("--goal");
                    out.push_back(point);
                }
                break;
            case Emit::Extra:
                for (const std::string& word : splitWords(answer)) out.push_back(word);
                break;
        }
    }
    return out;
}

std::string commandLine(const std::string& exe, const std::vector<std::string>& tokenList) {
    std::string line = exe;
    for (const std::string& t : tokenList) {
        const bool quote = t.empty() || t.find(' ') != std::string::npos;
        line += " " + (quote ? "\"" + t + "\"" : t);
    }
    return line;
}

std::string checkAnswer(const CliArgs::ModeSpec& mode, const std::vector<Step>& stepList, const Answers& answers,
                        const Step& step, const std::string& text) {
    if (step.required && splitWords(text).empty()) return "A value is needed here.";
    Answers tried = answers;
    tried[step.id] = text;
    const std::vector<std::string> all = tokens(mode.name, stepList, tried);
    const CliArgs::Parsed parsed = CliArgs::parse(mode, std::vector<std::string>(all.begin() + 1, all.end()));
    return parsed.ok() ? std::string() : parsed.error;
}

Result run(const CliArgs::ModeSpec& mode, const Data& data, const std::string& exe,
           Terminal& terminal, std::vector<std::string>& outTokens) {
    const bool color = terminal.color();
    ConsoleWidgets::Frame frame(terminal);
    Answers answers;                // дані відповіді
    Answers previous;               // попередня відповідь на крок: з неї починаємо, коли питаємо знову
    std::vector<std::string> order; // порядок відповідей (Esc повертає до останньої)

    const std::string intro = paint(mode.name, Style::Bold, color) + paint(" - " + mode.summary, Style::Dim, color);

    // рядки над запитанням: назва режиму і вже дані відповіді
    auto buildHead = [&](const std::vector<Step>& stepList) {
        std::vector<std::string> head = { intro };
        size_t width = 0;
        for (const Step& s : stepList) {
            if (stepActive(s, answers) && answers.count(s.id)) width = std::max(width, ConsoleText::displayWidth(s.title));
        }
        for (const Step& s : stepList) {
            if (!stepActive(s, answers) || !answers.count(s.id)) continue;
            head.push_back("  " + paint(s.title, Style::Dim, color) + std::string(width - ConsoleText::displayWidth(s.title) + 2, ' ')
                           + answerText(s, answers[s.id]));
        }
        return head;
    };

    auto cancel = [&](const std::vector<Step>& stepList, const std::string& why) {
        frame.head = buildHead(stepList);
        frame.close();
        terminal.write(paint(why, Style::Yellow, color) + "\n");
        return Result::Cancelled;
    };

    // Esc: забрати останню відповідь. false - відповідей немає
    auto stepBack = [&](const std::vector<Step>& stepList) {
        while (!order.empty()) {
            const std::string id = order.back();
            order.pop_back();
            const auto it = answers.find(id);
            if (it == answers.end()) continue;
            previous[id] = it->second;
            const bool wasActive = std::any_of(stepList.begin(), stepList.end(),
                                               [&](const Step& s) { return s.id == id && stepActive(s, answers); });
            answers.erase(it);
            if (wasActive) return true; // відповідь на неактивний крок не показувалась: шукаємо далі
        }
        return false;
    };

    for (;;) {
        const std::vector<Step> stepList = steps(mode.name, data, answers);
        const Step* next = nullptr;
        for (const Step& s : stepList) {
            if (stepActive(s, answers) && !answers.count(s.id)) { next = &s; break; }
        }
        frame.head = buildHead(stepList);

        if (next) {
            const Step& step = *next;
            const std::string start = previous.count(step.id) ? previous[step.id] : step.defaultValue;
            Outcome outcome = Outcome::Done;
            std::string answer;

            if (step.kind == StepKind::Rows) {
                if (step.rows.empty()) return cancel(stepList, "Nothing to choose for '" + step.title + "': the folder has no files.");
                int selected = 0;
                for (size_t i = 0; i < step.rows.size(); ++i) {
                    if (step.rows[i].value == start) selected = static_cast<int>(i);
                }
                outcome = ConsoleWidgets::chooseRow(frame, step.title, step.rows, selected);
                if (outcome == Outcome::Done) answer = step.rows[static_cast<size_t>(selected)].value;
            } else {
                answer = start;
                outcome = ConsoleWidgets::askLine(frame, step.title, answer,
                    [&](const std::string& text) { return checkAnswer(mode, stepList, answers, step, text); }, step.hint);
            }

            if (outcome == Outcome::Closed) return cancel(stepList, "Cancelled: the input was closed.");
            if (outcome == Outcome::Back) {
                if (!stepBack(stepList)) return cancel(stepList, "Cancelled.");
                continue;
            }
            answers[step.id] = answer;
            order.push_back(step.id);
            continue;
        }

        // усі відповіді є: показати командний рядок і спитати, що далі
        const std::vector<std::string> built = tokens(mode.name, stepList, answers);
        const std::string command = commandLine(exe, built);
        frame.head.push_back(paint("Command: ", Style::Bold, color) + command);

        const std::vector<Row> finalRows = {
            { "Run", "start it now", "run" },
            { "Edit an answer", "", "edit" },
            { "Cancel", "", "cancel" },
        };
        int choice = 0;
        const Outcome outcome = ConsoleWidgets::chooseRow(frame, "Ready", finalRows, choice);
        if (outcome == Outcome::Closed) return cancel(stepList, "Cancelled: the input was closed.");
        if (outcome == Outcome::Back) {
            if (!stepBack(stepList)) return cancel(stepList, "Cancelled.");
            continue;
        }
        const std::string& what = finalRows[static_cast<size_t>(choice)].value;
        if (what == "cancel") return cancel(stepList, "Cancelled.");
        if (what == "run") {
            frame.head = buildHead(stepList);
            frame.close();
            // повний командний рядок без обрізання: його можна скопіювати
            terminal.write(paint("Command: ", Style::Bold, color) + command + "\n\n");
            outTokens = built;
            return Result::Run;
        }

        // Edit an answer: вибрана відповідь забирається, і її крок ставиться знову
        std::vector<Row> editRows;
        for (const Step& s : stepList) {
            if (stepActive(s, answers) && answers.count(s.id)) editRows.push_back({ s.title, answerText(s, answers[s.id]), s.id });
        }
        frame.head = buildHead(stepList);
        int which = 0;
        const Outcome editOutcome = ConsoleWidgets::chooseRow(frame, "Which answer to change", editRows, which);
        if (editOutcome == Outcome::Closed) return cancel(stepList, "Cancelled: the input was closed.");
        if (editOutcome == Outcome::Done) {
            const std::string id = editRows[static_cast<size_t>(which)].value;
            previous[id] = answers[id];
            answers.erase(id);
            order.erase(std::remove(order.begin(), order.end(), id), order.end());
        }
        // Esc у цьому списку - назад до Ready
    }
}

} // namespace CliWizard
