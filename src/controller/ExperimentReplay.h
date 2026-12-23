#pragma once

#include "../model/Experiment.h"
#include "ExperimentRunner.h"

#include <memory>
#include <string>

class Scene;

// Повтор одного заїзду експерименту: рахується ще раз із копій у папці результатів
// симуляція детермінована, числа ті самі, що в runs.csv
struct ReplayRun {
    std::string folder;        // папка результатів запуску
    int runNumber = 0;         // номер заїзду з runs.csv (з одиниці)
    int group = 0;
    int repeat = 0;
    std::string groupLabel;    // "algorithm=ThetaStar, look_ahead=40" або "base"
    std::string mapFile;       // копія карти в папці результатів
    RobotProfile profile;      // параметри робота цієї групи
    ExperimentCase route;      // точки маршруту
    ExperimentStartPose start; // старт цього повтору, не округлений
    float timeLimit = 0.0f;    // с
};

namespace ExperimentReplay {

// false + error: папка неповна, експеримент не Drive або заїзду немає
bool load(const std::string& folder, int runNumber, ReplayRun& out, std::string& error);

// сцена як у запуску без вікна, завдання вже запущено. nullptr: карта не читається
std::unique_ptr<Scene> buildScene(const ReplayRun& run);

} // namespace ExperimentReplay
