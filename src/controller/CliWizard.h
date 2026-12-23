#pragma once

#include <map>
#include <string>
#include <vector>
#include "CliArgs.h"
#include "ConsoleInput.h"
#include "ConsoleWidgets.h"

// Майстер режиму: питає аргументи по кроках і складає командний рядок
// Сам нічого не запускає, відповіді перевіряє розбір CliArgs
namespace CliWizard {

enum class StepKind {
    Rows, // вибір зі списку
    Line  // рядок тексту (число, шлях, кілька значень)
};

// Як відповідь стає аргументами
enum class Emit {
    None,       // крок лише вирішує, які кроки далі
    Positional, // значення без назви ключа (карта, файл експерименту)
    Option,     // --option значення, порожня і типова відповідь ключа не дають
    Goals,      // "600,400 100,100" -> --goal 600,400 --goal 100,100
    Extra       // довільні ключі одним рядком, як є
};

struct Step {
    std::string id;     // назва відповіді
    std::string title;  // текст запитання
    StepKind kind = StepKind::Rows;
    Emit emit = Emit::None;
    std::string option;                    // для Emit::Option: назва ключа без дефісів
    std::vector<ConsoleWidgets::Row> rows; // для StepKind::Rows
    std::string defaultValue;              // Rows: з якого рядка почати, Line: початковий текст
    std::string hint;                      // підказка під рядком введення
    bool required = false;                 // Line: порожня відповідь не приймається
    // крок ставиться, якщо відповідь whenStep дорівнює whenValue (порожній - завжди)
    std::string whenStep;
    std::string whenValue;
};

// Файли, з яких складаються списки
struct RouteInfo {
    std::string stem;
    std::string map; // карта маршруту (назва файлу без .json)
};
struct Data {
    std::vector<std::string> maps;
    std::vector<std::string> robots;
    std::vector<std::string> experiments;
    std::vector<RouteInfo> routes;
};
Data loadData(); // читає теки maps/, robots/, experiments/, routes/

using Answers = std::map<std::string, std::string>;

bool available(const std::string& modeName); // чи має режим майстра

// Кроки режиму. Від відповідей залежить лише порядок маршрутів
std::vector<Step> steps(const std::string& modeName, const Data& data, const Answers& answers);
bool stepActive(const Step& step, const Answers& answers);

// Ділить рядок за пробілами, текст у лапках - один аргумент
std::vector<std::string> splitWords(const std::string& line);

// Аргументи з відповідей, перший - назва режиму
std::vector<std::string> tokens(const std::string& modeName, const std::vector<Step>& steps, const Answers& answers);

// Командний рядок для повтору того ж запуску без майстра
std::string commandLine(const std::string& exe, const std::vector<std::string>& tokens);

// Перевірка відповіді: порожній рядок - годиться, інакше пояснення
std::string checkAnswer(const CliArgs::ModeSpec& mode, const std::vector<Step>& steps, const Answers& answers,
                        const Step& step, const std::string& text);

enum class Result { Run, Cancelled };

// Run - outTokens готові для Cli::runTokens
Result run(const CliArgs::ModeSpec& mode, const Data& data, const std::string& exe,
           ConsoleInput::Terminal& terminal, std::vector<std::string>& outTokens);

} // namespace CliWizard
