#pragma once

#include "../model/NavGrid.h"
#include "../model/PathTypes.h"
#include <queue>

struct GridNode {
    int col, row;
    float gScore; // Вартість від старту
    float fScore; // Пріоритет у черзі: g + h (A*, Theta*), g (Dijkstra), h (Greedy)

    bool operator>(const GridNode& other) const {
        return fScore > other.fScore;
    }
};

class Pathfinder {
public:
    // Запас прямої видимості Theta* у клітинках: 0 - лише клітинки відрізка,
    // 1 - ще й їхні сусіди (з 0 робот іноді зачіпає кути перешкод)
    static inline int lineOfSightMargin = 1;

private:
    static float heuristicEuclid(int c1, int r1, int c2, int r2);
    static float heuristicOctile(int c1, int r1, int c2, int r2);

public:
    // Пошук шляху обраним алгоритмом, повертає шлях і його числа
    static PathStats findPath(const NavGrid& grid, const glm::vec2& startPos, const glm::vec2& targetPos,
                              const glm::vec2& arenaPos, PathAlgorithm algo);
    // Базовий A* (евклідова евристика), лише точки шляху
    static std::vector<glm::vec2> findPath(const NavGrid& grid, const glm::vec2& startPos, const glm::vec2& targetPos, const glm::vec2& arenaPos);

    // Пряма видимість між центрами клітинок (Theta*)
    static bool hasLineOfSight(const NavGrid& grid, int c0, int r0, int c1, int r1);

    // Найближча вільна клітинка до (col, row), з рівних - ближча до refPos
    static bool nearestFreeCell(const NavGrid& grid, int col, int row, const glm::vec2& refPos,
                                const glm::vec2& arenaPos, int& outCol, int& outRow);
};
