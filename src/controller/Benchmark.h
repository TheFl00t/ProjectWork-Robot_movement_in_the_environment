#pragma once

#include <glm/glm.hpp>
#include <functional>
#include <string>
#include <vector>

#include "../model/NavGrid.h"
#include "../model/PathTypes.h"

// Консольні експерименти: --benchmark (пошук шляху) і --drive-benchmark (проїзд)
// пари з фіксованим seed: числа повторюються, крім часу в мс
class Benchmark {
public:
    struct Pair {
        glm::vec2 start = glm::vec2(0.0f);
        glm::vec2 goal = glm::vec2(0.0f);
    };

    // найменша відстань старт - ціль, у клітинках
    static constexpr float MIN_PAIR_DISTANCE_CELLS = 5.0f;

    // пари центрів вільних клітинок, std::mt19937(seed)
    static std::vector<Pair> randomPairs(const NavGrid& grid, const glm::vec2& arenaPos, int count, unsigned int seed);

    // ---------- --benchmark: порівняння алгоритмів пошуку ----------
    struct Config {
        std::string mapPath = "config.json";
        std::string outCsv = "results/bench.csv"; // порожній = файли не писати
        int pairs = 200;
        unsigned int seed = 42;
        float cellSize = 20.0f;
        float margin = 4.0f;   // запас безпеки, px
        int repeats = 5;       // повторів пошуку, береться медіана часу
        int losMargin = 1;     // запас прямої видимості Theta*, клітинок
        bool quiet = false;    // не друкувати зведення в консоль
        std::function<void(int done, int total)> progress; // після кожної пари
    };

    // середні по парах, де шлях знайдено
    struct AlgoSummary {
        PathAlgorithm algorithm = PathAlgorithm::AStarEuclid;
        int found = 0;             // пар зі знайденим шляхом
        double meanMs = 0.0;
        double medianMs = 0.0;
        double meanExpanded = 0.0;
        double meanLength = 0.0;   // довжина шляху, px
        double lengthVsBest = 0.0; // відносно найкоротшого шляху пари, %
        double meanPoints = 0.0;
        double meanTurn = 0.0;     // сума кутів повороту, град
    };

    struct Result {
        bool ok = false;
        std::string error;
        std::string mapName;
        int cols = 0;
        int rows = 0;
        int freeCells = 0;
        int pairs = 0;         // скільки пар справді згенеровано
        std::vector<AlgoSummary> algorithms;
        std::string summaryText; // зведення текстом (консоль і *_summary.txt)
    };

    static Result run(const Config& cfg);

    // ---------- --drive-benchmark: проїзд тих самих пар роботом ----------
    struct DriveConfig {
        std::string mapPath = "config.json";
        std::string outCsv = "results/drive.csv";
        int pairs = 30;
        unsigned int seed = 42;
        float cellSize = 20.0f;
        float margin = 4.0f;
        float lookAhead = 40.0f;   // look-ahead автопілота, px
        float maxSeconds = 120.0f; // ліміт часу проїзду, с симуляції
        int losMargin = 1;
        std::vector<int> algorithms; // порожній список = усі
        bool quiet = false;
        std::function<void(int done, int total)> progress; // після кожного проїзду
    };

    struct DriveSummary {
        PathAlgorithm algorithm = PathAlgorithm::AStarEuclid;
        int runs = 0;
        int arrived = 0;
        int runsWithContact = 0;     // проїзди з хоча б одним дотиком
        int contacts = 0;            // усього дотиків
        // далі середні по проїздах, що дійшли до цілі
        double meanTime = 0.0;       // с
        double meanDriven = 0.0;     // px
        double meanPlanned = 0.0;    // px
        double meanSpeed = 0.0;      // px/s
        double meanCrossTrack = 0.0; // RMS відхилення від шляху, px
        double maxCrossTrack = 0.0;  // найбільше серед усіх проїздів, px
        double minClearance = 0.0;   // найменший зазор до перешкод, px
    };

    struct DriveResult {
        bool ok = false;
        std::string error;
        int pairs = 0;
        std::vector<DriveSummary> algorithms;
        std::string summaryText;
    };

    static DriveResult runDrive(const DriveConfig& cfg);
};
