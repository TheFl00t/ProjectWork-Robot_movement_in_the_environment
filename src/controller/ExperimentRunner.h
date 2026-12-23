#pragma once

#include "../model/Experiment.h"
#include "../model/WaypointSettings.h"

#include <chrono>
#include <fstream>
#include <memory>
#include <string>
#include <vector>

class Scene;
struct SimConfig;

// Виконавець експерименту, без вікна. Порядок заїздів: група -> маршрут -> повтор
// старти пари (маршрут, повтор) однакові в усіх групах, усе випадкове з seed файлу

// Один маршрут експерименту: файл маршруту або випадкова пара
struct ExperimentCase {
    std::string name;                       // назва файлу маршруту або "pair 7"
    std::vector<glm::vec2> goals;
    std::vector<WaypointSettings> settings; // для пар порожньо
    bool shortestRoute = false;
    bool hasOwnStart = false;               // випадкова пара має свій старт
    float plannedPx = 0.0f;                 // довжина шляху з базовими параметрами
    glm::vec2 ownStart = glm::vec2(0.0f);
};

struct ExperimentStartPose {
    glm::vec2 position = glm::vec2(0.0f);
    float headingDeg = 0.0f;
};

// Результат одного заїзду (рядок runs.csv)
struct ExperimentRunRecord {
    int run = 0;      // з одиниці
    int group = 0;    // з нуля
    int route = 0;
    int repeat = 0;
    ExperimentStartPose start;
    std::string outcome; // arrived / timeout / blocked або found / not_found
    bool ok = false;     // вдалий: входить у середні групи
    // Drive
    float timeS = 0.0f;
    float drivenPx = 0.0f;
    float plannedPx = 0.0f;
    float avgSpeed = 0.0f;
    int contacts = 0;
    int backoffs = 0;
    float minClearancePx = 0.0f;
    float cteRmsPx = 0.0f;
    float cteMaxPx = 0.0f;
    int replans = 0;
    int goalsReached = 0;
    int goalsTotal = 0;
    float waitS = 0.0f;
    // Drive і Search
    int expanded = 0;
    double planMs = 0.0; // залежить від комп'ютера
    // Search
    float lengthPx = 0.0f;
    int points = 0;
    float turnDeg = 0.0f;
};

// Зведення однієї групи: середні по вдалих заїздах
struct ExperimentGroupSummary {
    int runs = 0;
    int ok = 0;
    int failed = 0;
    int contacts = 0;           // усього дотиків у вдалих заїздах
    double minClearancePx = 0.0; // найменший зазор серед вдалих заїздів
    double meanTimeS = 0.0;
    double meanDrivenPx = 0.0;
    double meanSpeed = 0.0;
    double meanCteRmsPx = 0.0;
    double meanExpanded = 0.0;
    double meanPlanMs = 0.0;
    double meanLengthPx = 0.0;
    double meanPoints = 0.0;
    double meanTurnDeg = 0.0;
};

class ExperimentRunner {
public:
    ExperimentRunner();
    ~ExperimentRunner();

    // перевіряє експеримент і готує маршрути, старти, групи. false = є errors
    bool prepare(const Experiment& exp);

    // prepare + папка результатів outputRoot/<назва>_<дата_час>
    // порожній outputRoot: файли не пишуться
    bool start(const Experiment& exp, const std::string& outputRoot);

    bool done() const { return nextRun >= totalRuns(); }
    void step();   // один заїзд, після останнього сам викликає finish()
    void finish(); // пише зведення
    // для вікна: рахує приблизно budgetMs і повертається
    void advance(double budgetMs);
    void cancel(); // незавершений заїзд відкидається
    bool cancelled() const { return cancelledFlag; }
    bool isFinished() const { return finished; }
    float activeRunSimTime() const; // с симуляції в поточному заїзді
    // приблизний час запуску, с (викликати після prepare)
    double estimateSeconds();

    int totalRuns() const;
    // група, маршрут, повтор і старт заїзду runNumber (з одиниці)
    ExperimentRunRecord runPlan(int runNumber) const;
    // налаштування заїзду для HeadlessSim (і для Replay)
    // profile має жити, доки вони використовуються: у SimConfig вказівник на нього
    SimConfig driveConfig(const ExperimentRunRecord& r, const RobotProfile& profile, const ExperimentCase& c) const;
    int finishedRuns() const { return nextRun; }

    const Experiment& experiment() const { return exp; }
    const std::vector<ExperimentGroup>& groups() const { return groupList; }
    const std::vector<ExperimentCase>& cases() const { return caseList; }
    // starts[маршрут][повтор]
    const std::vector<std::vector<ExperimentStartPose>>& starts() const { return startTable; }
    const std::vector<ExperimentRunRecord>& records() const { return recordList; }
    std::vector<ExperimentGroupSummary> summaries() const;
    std::string summaryText() const;
    const std::string& folder() const { return runFolder; }
    // карта з сіткою базових параметрів, nullptr якщо не завантажилась
    Scene* mapScene() const { return baseScene.get(); }

    std::vector<std::string> errors;
    std::vector<std::string> warnings;

    // withTimes == false: без часу в мс (щоб порівнювати два запуски)
    std::string csvHeader(bool withTimes = true) const;
    std::string csvRow(const ExperimentRunRecord& r, bool withTimes = true) const;

    static int runFile(const std::string& file, const std::string& outRoot);

private:
    Experiment exp;
    std::vector<ExperimentGroup> groupList;
    std::vector<ExperimentCase> caseList;
    std::vector<std::vector<ExperimentStartPose>> startTable;
    std::vector<ExperimentRunRecord> recordList;
    int nextRun = 0;
    bool finished = false;
    std::string runFolder;
    std::ofstream runsCsv;
    std::chrono::steady_clock::time_point startClock; // початок запуску

    // Search: сцена із сіткою поточної групи
    std::unique_ptr<Scene> searchScene;
    std::unique_ptr<Scene> baseScene;
    int searchSceneGroup = -1;

    // поточний заїзд (Drive виконується частинами)
    std::unique_ptr<class HeadlessRun> activeDrive;
    ExperimentRunRecord activeRecord;
    bool runActive = false;
    bool cancelledFlag = false;

    void beginRun();
    void completeRun();
    void beginDrive(const ExperimentRunRecord& r, const RobotProfile& profile, const ExperimentCase& c);
    void fillDriveRecord(ExperimentRunRecord& r, const struct SimResult& s, const ExperimentCase& c) const;
    void runSearch(ExperimentRunRecord& r, const RobotProfile& profile, const ExperimentCase& c);
    bool createFolder(const std::string& outputRoot);
};
