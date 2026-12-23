#pragma once

#include "../model/RobotProfile.h"
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

#include "../model/AutopilotParams.h"
#include "../model/WaypointSettings.h"

// Консольна симуляція (--simulate): без вікна і без OpenGL
struct ManualCmdSegment {
    float v = 0.0f;
    float omega = 0.0f;
    float seconds = 0.0f;
};

struct SimConfig {
    std::string mapPath = "config.json";
    std::string outCsv = "results/scratch/run.csv";
    std::vector<ManualCmdSegment> commands;  // якщо непорожній: скриптовані ручні команди
    std::vector<glm::vec2> goals;            // одна ціль або послідовність точок
    // goalSettings[i] належить goals[i], без запису ціль їде з параметрами профілю
    std::vector<WaypointSettings> goalSettings;
    bool loopMission = false;                // --loop: по колу до maxSeconds
    bool shortestRoute = false;              // --shortest: порядок точок обирає програма
    float maxSeconds = 60.0f;
    bool useLidar = false;
    bool hasCustomStart = false;
    glm::vec2 customStart = glm::vec2(0.0f);
    float customStartAngle = 0.0f;
    bool writeFiles = true;
    // якщо задано: усі параметри робота, ставляться одразу після завантаження карти
    // autopilot / algorithm / useLidar той, хто викликає, копіює з того ж профілю
    const RobotProfile* profile = nullptr;

    // Параметри автопілота для цього запуску
    AutopilotParams autopilot;
    float maxSpeed = -1.0f;   // > 0: замість значення з профілю, px/s
    float angularAccel = -1.0f; // > 0: кутове прискорення, рад/с^2
    float safetyMargin = -1.0f; // >= 0: запас безпеки планувальника, px
    float cellSize = -1.0f;     // > 0: розмір клітинки сітки, px
    int algorithm = 0;          // номер PathAlgorithm (0 = A* Euclidean), ключ --algo
    bool quiet = false;         // не друкувати підсумковий рядок
    float initialSpeed = 0.0f;  // швидкість у момент старту, px/s
    float metricsFromTime = 0.0f; // метрики слідування рахуються після цього часу, с
};

struct SimResult {
    bool arrived = false;
    float elapsedTime = 0.0f;
    float drivenDistance = 0.0f;
    float plannedLength = 0.0f;        // запланована довжина маршруту, px
    int collisionSteps = 0;
    int contacts = 0;                  // дотики до перешкод (один дотик = одна подія)
    int expandedTotal = 0;             // розкриті клітинки за всі планування
    double planMsTotal = 0.0;          // час усіх планувань, мс
    float minClearance = 0.0f;
    glm::vec2 finalPos = glm::vec2(0.0f);
    float finalAngle = 0.0f;
    float finalSpeed = 0.0f;
    int goalsReached = 0;
    std::vector<int> visitOrder;       // номери цілей у порядку, в якому їх досягнуто
    float maxArrivalError = 0.0f;      // найбільша відстань до точки в момент зарахування, px
    int completedLoops = 0;            // повні кола (--loop)
    float waitTime = 0.0f;             // час стояння в точках (Waiting), с
    bool blocked = false;              // шляху до цілі немає
    float maxWaypointSpinRad = 0.0f;   // найбільший сумарний поворот у межах SPIN_RADIUS, рад
    int backoffCount = 0;              // від'їзди від перешкоди після зіткнення
    float rmsCrossTrack = 0.0f;        // RMS відхилення від шляху, px
    float maxCrossTrack = 0.0f;        // px
    int omegaSignChanges = 0;          // зміни знака omega (ознака розгойдування)
    int replanCount = 0;
    int stepCount = 0;
    double avgStepMs = 0.0;
    double maxStepMs = 0.0;
};

// Заїзд, який можна виконувати частинами (для вікна Experiments)
class HeadlessRun {
public:
    HeadlessRun();
    ~HeadlessRun();

    bool begin(const SimConfig& cfg);  // false: карта не читається
    bool advance(int maxSteps);        // не більше maxSteps кроків фізики, true = заїзд закінчено
    bool finished() const;
    float simTime() const;             // скільки секунд симуляції вже пораховано
    SimResult finish();                // підсумкові числа (і файли, якщо cfg.writeFiles)

private:
    struct State;
    std::unique_ptr<State> state;
};

class HeadlessSim {
public:
    static SimResult run(const SimConfig& cfg);
    // готує завантажену сцену до заїзду і запускає завдання (спільне з Replay)
    // true, якщо заїзд їде як послідовність точок (Scene::mission)
    static bool configureScene(class Scene& scene, const SimConfig& cfg);

    // радіус для перевірки, що робот не кружляє на місці, px
    static constexpr float SPIN_RADIUS = 25.0f;

    // мінімальна відстань від робота до стін і перешкод (<= 0 = контакт)
    static float computeClearance(const class Robot& robot, const class Environment& env);
};
