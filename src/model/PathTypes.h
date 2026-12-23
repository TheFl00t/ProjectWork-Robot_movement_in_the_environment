#pragma once

#include <glm/glm.hpp>
#include <algorithm>
#include <cmath>
#include <vector>

// Алгоритми пошуку шляху на сітці.
// Номер лежить у профілі робота (navigation.algorithm)
enum class PathAlgorithm {
    AStarEuclid = 0,   // A*, евристика = пряма відстань
    AStarOctile,       // A*, октильна евристика
    Dijkstra,          // без евристики, шукає в усі боки
    GreedyBestFirst,   // лише евристика, шлях не обов'язково найкоротший
    ThetaStar,         // any-angle: відрізки під довільним кутом
    Count
};

inline constexpr int PATH_ALGORITHM_COUNT = static_cast<int>(PathAlgorithm::Count);

// Невідомий номер = базовий A*
inline PathAlgorithm pathAlgorithmFromIndex(int index) {
    if (index < 0 || index >= PATH_ALGORITHM_COUNT) return PathAlgorithm::AStarEuclid;
    return static_cast<PathAlgorithm>(index);
}

// Назва для інтерфейсу
inline const char* pathAlgorithmName(PathAlgorithm algo) {
    switch (algo) {
        case PathAlgorithm::AStarEuclid:     return "A* (Euclidean)";
        case PathAlgorithm::AStarOctile:     return "A* (Octile)";
        case PathAlgorithm::Dijkstra:        return "Dijkstra";
        case PathAlgorithm::GreedyBestFirst: return "Greedy Best-First";
        case PathAlgorithm::ThetaStar:       return "Theta* (Any-Angle)";
        default:                             return "Unknown";
    }
}

// Коротка назва без пробілів: для CSV і ключа --algo
inline const char* pathAlgorithmId(PathAlgorithm algo) {
    switch (algo) {
        case PathAlgorithm::AStarEuclid:     return "AStarEuclid";
        case PathAlgorithm::AStarOctile:     return "AStarOctile";
        case PathAlgorithm::Dijkstra:        return "Dijkstra";
        case PathAlgorithm::GreedyBestFirst: return "GreedyBestFirst";
        case PathAlgorithm::ThetaStar:       return "ThetaStar";
        default:                             return "Unknown";
    }
}

// Колір шляху алгоритму на карті і в таблиці порівняння
inline glm::vec4 pathAlgorithmColor(PathAlgorithm algo) {
    switch (algo) {
        case PathAlgorithm::AStarEuclid:     return glm::vec4(0.20f, 0.90f, 0.35f, 0.95f); // зелений
        case PathAlgorithm::AStarOctile:     return glm::vec4(0.25f, 0.65f, 1.00f, 0.95f); // блакитний
        case PathAlgorithm::Dijkstra:        return glm::vec4(1.00f, 0.80f, 0.20f, 0.95f); // жовтий
        case PathAlgorithm::GreedyBestFirst: return glm::vec4(1.00f, 0.40f, 0.35f, 0.95f); // червоний
        case PathAlgorithm::ThetaStar:       return glm::vec4(0.85f, 0.50f, 1.00f, 0.95f); // фіолетовий
        default:                             return glm::vec4(1.0f);
    }
}

// Результат одного пошуку: шлях і числа для порівняння
struct PathStats {
    PathAlgorithm algorithm = PathAlgorithm::AStarEuclid;
    bool found = false;
    double timeMs = 0.0;
    int expanded = 0;          // клітинок дістали з черги й обробили
    float lengthPx = 0.0f;     // довжина ламаної старт -> точки шляху, px
    int points = 0;            // точок шляху (без старту)
    float turnDeg = 0.0f;      // сума кутів повороту в зламах, град
    std::vector<glm::vec2> path; // центри клітинок у світових координатах
};

// Порівняння алгоритмів на одній задачі
struct AlgorithmComparison {
    bool valid = false;
    glm::vec2 start = glm::vec2(0.0f);  // місце робота
    glm::vec2 goal = glm::vec2(0.0f);
    float cellSize = 0.0f;              // px
    float safetyMargin = 0.0f;
    bool lidarMap = false;              // сітка з лідара чи статична карта
    int repeats = 0;                    // запусків кожного алгоритму (час - медіана)
    std::vector<PathStats> rows;        // рядок на алгоритм, у порядку PathAlgorithm

    // Найкоротший знайдений шлях, px (0 - жоден не знайшов)
    float bestLength() const {
        float best = 0.0f;
        for (const PathStats& r : rows) {
            if (r.found && (best <= 0.0f || r.lengthPx < best)) best = r.lengthPx;
        }
        return best;
    }
};

// Медіана (стійка до викидів у вимірах часу)
inline double medianOf(std::vector<double> values) {
    if (values.empty()) return 0.0;
    std::sort(values.begin(), values.end());
    const size_t n = values.size();
    return (n % 2 == 1) ? values[n / 2] : 0.5 * (values[n / 2 - 1] + values[n / 2]);
}

// Довжина ламаної start -> path[0] -> path[1] -> ..., px
inline float pathLengthFrom(const glm::vec2& start, const std::vector<glm::vec2>& path) {
    float length = 0.0f;
    glm::vec2 prev = start;
    for (const glm::vec2& p : path) {
        length += glm::distance(prev, p);
        prev = p;
    }
    return length;
}

// Сума кутів повороту ламаної, град: у кожній вершині acos(d1 . d2),
// пряма дає 0, розворот назад 180
inline float pathTurnDegrees(const glm::vec2& start, const std::vector<glm::vec2>& path) {
    std::vector<glm::vec2> pts;
    pts.reserve(path.size() + 1);
    pts.push_back(start);
    for (const glm::vec2& p : path) {
        if (glm::distance(pts.back(), p) > 1e-3f) pts.push_back(p);
    }
    float turn = 0.0f;
    for (size_t i = 1; i + 1 < pts.size(); ++i) {
        const glm::vec2 d1 = glm::normalize(pts[i] - pts[i - 1]);
        const glm::vec2 d2 = glm::normalize(pts[i + 1] - pts[i]);
        turn += glm::degrees(std::acos(std::clamp(glm::dot(d1, d2), -1.0f, 1.0f)));
    }
    return turn;
}
