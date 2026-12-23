#pragma once

#include <iosfwd>
#include <string>
#include <vector>
#include "CliArgs.h"
#include "ConsoleText.h"
#include "HeadlessSim.h"
#include "../model/RobotProfile.h"

// Консольний режим програми: без вікна, без OpenGL / ImGui
// Коди виходу: 0 - виконано, 1 - запуск не вдався, 2 - неправильні аргументи
class Cli {
public:
    // Повертає код виходу процесу
    static int run(int argc, char** argv);
    // Для robotsim.exe: без аргументів у терміналі починає сесію
    static int runConsoleApp(int argc, char** argv);

    // tokens[0] - режим, далі його аргументи. Повідомлення йдуть у out / err
    static int runTokens(const std::vector<std::string>& tokens, std::ostream& out, std::ostream& err);

    static const std::vector<CliArgs::ModeSpec>& modes();
    static const CliArgs::ModeSpec* findMode(const std::string& name);

    // Аргументи simulate -> налаштування заїзду
    // cfg.profile вказує на profile: він має жити, доки триває заїзд
    static bool simulateConfig(const CliArgs::Parsed& parsed, SimConfig& cfg, RobotProfile& profile, std::string& error);

    // Шукає файл: як написано, з .json, у теці folder
    // false - у error список файлів теки
    static bool resolveFile(const std::string& what, const std::string& written, const std::string& folder,
                            std::string& outPath, std::string& error);

    // Підсумок заїзду рядками назва - значення, перший рядок Result
    static std::vector<ConsoleText::Row> simulateReport(const SimConfig& cfg, const SimResult& res);

    // Назва програми для довідки (як її запустили)
    static const std::string& exeName();
};
