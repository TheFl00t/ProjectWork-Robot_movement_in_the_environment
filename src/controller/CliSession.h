#pragma once

#include <iosfwd>
#include <string>
#include <vector>
#include "CliWizard.h"
#include "ConsoleInput.h"
#include "ConsoleText.h"

// Сесія консольної програми: чекає на команди одну за одною
// Команди починаються з "/", звичайний рядок режиму теж приймається
namespace CliSession {

struct Command {
    std::string name;    // без "/"
    std::string summary;
};
// Команди сесії: режими з майстром, списки файлів, help, quit
const std::vector<Command>& commands();

enum class ActionKind {
    Empty,   // порожній рядок
    Quit,
    Help,    // name - режим (порожньо - довідка сесії)
    List,    // name - що показати: maps, routes, robots, experiments, results
    Wizard,  // name - режим, аргументи запитає майстер
    Run,     // tokens - готові аргументи для Cli::runTokens
    Unknown  // message - що не так
};

struct Action {
    ActionKind kind = ActionKind::Empty;
    std::string name;
    std::vector<std::string> tokens;
    std::string message;
};

// Розбір рядка сесії. Назва програми на початку відкидається
Action interpret(const std::string& line);

std::string helpText();

// Рядки для /maps, /routes, /robots, /experiments, /results
// results - папки результатів, найновіші перші
std::vector<ConsoleText::Row> listRows(const std::string& what, const CliWizard::Data& data, const std::vector<std::string>& results);

// Цикл сесії, повертає код завершення програми
// fixedData: готові списки файлів, без нього теки читаються заново
int run(ConsoleInput::Terminal& terminal, const std::string& exe, std::ostream& out, std::ostream& err,
        const CliWizard::Data* fixedData = nullptr);

} // namespace CliSession
