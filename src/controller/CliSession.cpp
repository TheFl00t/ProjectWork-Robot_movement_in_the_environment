#include "CliSession.h"
#include "Cli.h"
#include "ConsoleWidgets.h"
#include "ExperimentResultsFile.h"

#include <algorithm>
#include <ostream>

using namespace ConsoleInput;
using ConsoleWidgets::Outcome;
using ConsoleText::paint;
using ConsoleText::Row;
namespace Style = ConsoleText::Style;

namespace CliSession {

namespace {

const char* const RESULTS_ROOT = "results/experiments";
const size_t RESULTS_SHOWN = 15; // найновіших папок у списку /results

bool isListName(const std::string& name) {
    return name == "maps" || name == "routes" || name == "robots" || name == "experiments" || name == "results";
}

std::vector<std::string> commandNames() {
    std::vector<std::string> names;
    for (const Command& c : commands()) names.push_back(c.name);
    return names;
}

} // namespace

const std::vector<Command>& commands() {
    static const std::vector<Command> list = [] {
        std::vector<Command> all;
        // режими, для яких є майстер
        for (const CliArgs::ModeSpec& mode : Cli::modes()) {
            if (CliWizard::available(mode.name)) all.push_back({ mode.name, mode.summary });
        }
        all.push_back({ "maps", "the maps in maps/" });
        all.push_back({ "routes", "the routes in routes/ and their maps" });
        all.push_back({ "robots", "the robot profiles in robots/" });
        all.push_back({ "experiments", "the experiment files in experiments/" });
        all.push_back({ "results", "the latest result folders of experiments" });
        all.push_back({ "help", "this list; \"/help simulate\" shows the options of a mode" });
        all.push_back({ "quit", "leave the program" });
        return all;
    }();
    return list;
}

Action interpret(const std::string& line) {
    Action action;
    std::vector<std::string> words = CliWizard::splitWords(line);
    // "robotsim.exe simulate ...": назва програми на початку зайва
    if (!words.empty()) {
        const std::string first = lowerAscii(words[0]);
        if (first.size() > 4 && first.compare(first.size() - 4, 4, ".exe") == 0) words.erase(words.begin());
    }
    if (words.empty()) return action; // Empty

    std::string name = words[0];
    if (!name.empty() && name[0] == '/') name.erase(0, 1);
    name = CliArgs::normalizeName(name); // "--simulate", "Simulate", "drive_benchmark" - як у командному рядку
    const std::vector<std::string> rest(words.begin() + 1, words.end());

    if (name == "quit" || name == "exit" || name == "q") {
        action.kind = ActionKind::Quit;
        return action;
    }
    if (CliArgs::isHelpWord(name)) {
        action.kind = ActionKind::Help;
        if (!rest.empty()) {
            action.name = rest[0];
            if (!action.name.empty() && action.name[0] == '/') action.name.erase(0, 1);
            action.name = CliArgs::normalizeName(action.name);
        }
        return action;
    }
    if (isListName(name)) {
        action.kind = ActionKind::List;
        action.name = name;
        return action;
    }
    if (Cli::findMode(name)) {
        action.name = name;
        if (rest.empty() && CliWizard::available(name)) {
            action.kind = ActionKind::Wizard;
        } else {
            action.kind = ActionKind::Run;
            action.tokens = { name };
            action.tokens.insert(action.tokens.end(), rest.begin(), rest.end());
        }
        return action;
    }

    action.kind = ActionKind::Unknown;
    action.message = "Unknown command '" + words[0] + "'.";
    const std::string near = CliArgs::closestName(name, commandNames());
    if (!near.empty()) action.message += " Did you mean /" + near + "?";
    return action;
}

std::string helpText() {
    std::string text = "Commands:\n";
    size_t width = 0;
    for (const Command& c : commands()) width = std::max(width, c.name.size());
    for (const Command& c : commands()) {
        text += "  /" + c.name + std::string(width - c.name.size() + 2, ' ') + c.summary + "\n";
    }
    text += "\nA mode without options asks for them step by step: /simulate\n"
            "With options it starts at once: /simulate open --goal 600,400\n"
            "The \"/\" may be left out, and a whole command line may be pasted as it is.\n";
    return text;
}

std::vector<Row> listRows(const std::string& what, const CliWizard::Data& data, const std::vector<std::string>& results) {
    std::vector<Row> rows;
    if (what == "maps") {
        for (const std::string& m : data.maps) rows.push_back({ m, "" });
    } else if (what == "robots") {
        for (const std::string& r : data.robots) rows.push_back({ r, "" });
    } else if (what == "experiments") {
        for (const std::string& e : data.experiments) rows.push_back({ e, "" });
    } else if (what == "routes") {
        for (const CliWizard::RouteInfo& r : data.routes) rows.push_back({ r.stem, r.map.empty() ? "" : "map " + r.map });
    } else if (what == "results") {
        for (size_t i = 0; i < results.size() && i < RESULTS_SHOWN; ++i) rows.push_back({ results[i], "" });
        if (results.size() > RESULTS_SHOWN) {
            rows.push_back({ "... and " + std::to_string(results.size() - RESULTS_SHOWN) + " older", "" });
        }
    }
    return rows;
}

int run(Terminal& terminal, const std::string& exe, std::ostream& out, std::ostream& err, const CliWizard::Data* fixedData) {
    const bool color = terminal.color();
    terminal.write(paint(exe, Style::Bold, color) + " - 2D mobile robot simulator, console\n"
                   + paint("Type / to see the commands. /help explains them, /quit leaves.", Style::Dim, color) + "\n\n");

    std::vector<ConsoleWidgets::Row> commandRows;
    for (const Command& c : commands()) commandRows.push_back({ c.name, c.summary, c.name });

    std::vector<std::string> history;
    for (;;) {
        ConsoleWidgets::Frame frame(terminal);
        std::string line;
        const Outcome outcome = ConsoleWidgets::promptLine(frame, commandRows, history, line);
        const Action action = (outcome == Outcome::Done) ? interpret(line) : Action();

        // введений рядок лишається на екрані, порожній зникає
        if (action.kind != ActionKind::Empty) frame.head = { paint("> ", Style::Cyan, color) + line };
        frame.close();
        if (outcome == Outcome::Closed) return 0;
        if (action.kind == ActionKind::Empty) continue;
        if (history.empty() || history.back() != line) history.push_back(line);

        switch (action.kind) {
            case ActionKind::Quit:
                return 0;
            case ActionKind::Help:
                if (action.name.empty()) terminal.write(ConsoleText::paintHelp(helpText(), color));
                else Cli::runTokens({ "help", action.name }, out, err);
                break;
            case ActionKind::List: {
                const CliWizard::Data data = fixedData ? *fixedData : CliWizard::loadData();
                std::vector<std::string> results;
                if (action.name == "results" && !fixedData) {
                    for (const ExperimentResultsFile::FolderInfo& f : ExperimentResultsFile::list(RESULTS_ROOT)) results.push_back(f.name);
                }
                const std::vector<Row> rows = listRows(action.name, data, results);
                const std::string folder = (action.name == "results") ? std::string(RESULTS_ROOT) : action.name;
                // для /results рахуємо всі папки, а не лише показані
                const size_t total = (action.name == "results") ? results.size() : rows.size();
                if (rows.empty()) terminal.write(paint("  nothing in " + folder + "/", Style::Dim, color) + "\n");
                else terminal.write(paint(std::to_string(total) + " in " + folder + "/:", Style::Dim, color) + "\n"
                                    + ConsoleText::alignedRows(rows));
                break;
            }
            case ActionKind::Wizard: {
                const CliArgs::ModeSpec* mode = Cli::findMode(action.name);
                const CliWizard::Data data = fixedData ? *fixedData : CliWizard::loadData();
                std::vector<std::string> built;
                if (mode && CliWizard::run(*mode, data, exe, terminal, built) == CliWizard::Result::Run) {
                    Cli::runTokens(built, out, err);
                    // зібраний рядок іде в історію
                    history.push_back(CliWizard::commandLine("", built).substr(1));
                }
                break;
            }
            case ActionKind::Run:
                Cli::runTokens(action.tokens, out, err);
                break;
            case ActionKind::Unknown:
                terminal.write(paint("error:", Style::BoldRed, color) + " " + action.message + "\n");
                break;
            case ActionKind::Empty:
                break;
        }
        terminal.write("\n");
    }
}

} // namespace CliSession
