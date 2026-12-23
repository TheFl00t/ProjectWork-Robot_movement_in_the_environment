#include "Pathfinder.h"
#include <vector>
#include <limits>
#include <algorithm>
#include <chrono>
#include <cmath>

// Евклідова евристика: пряма відстань у клітинках
float Pathfinder::heuristicEuclid(int c1, int r1, int c2, int r2) {
    return std::sqrt(static_cast<float>((c1 - c2) * (c1 - c2) + (r1 - r2) * (r1 - r2)));
}

// Октильна евристика: min(dc, dr) діагональних кроків по 1.414 і решта по 1,
// h = max + (1.414 - 1) * min
float Pathfinder::heuristicOctile(int c1, int r1, int c2, int r2) {
    const float dc = static_cast<float>(std::abs(c1 - c2));
    const float dr = static_cast<float>(std::abs(r1 - r2));
    return std::max(dc, dr) + 0.414f * std::min(dc, dr);
}

// Ring Search: найближча вільна клітинка до заблокованої (col, row).
// Шари радіуса 1, 2, 3..., у першому з вільними беремо ближчу до refPos
bool Pathfinder::nearestFreeCell(const NavGrid& grid, int col, int row, const glm::vec2& refPos,
                                 const glm::vec2& arenaPos, int& outCol, int& outRow) {
    const int maxRadius = std::max(grid.cols, grid.rows);
    for (int radius = 1; radius < maxRadius; ++radius) {
        bool found = false;
        float bestDist = std::numeric_limits<float>::infinity();
        for (int dc = -radius; dc <= radius; ++dc) {
            for (int dr = -radius; dr <= radius; ++dr) {
                // перевіряємо лише периметр поточного шару-квадрата
                if (std::abs(dc) != radius && std::abs(dr) != radius) continue;
                const int c = col + dc;
                const int r = row + dr;
                if (c < 0 || c >= grid.cols || r < 0 || r >= grid.rows || grid.isBlocked(c, r)) continue;
                const float dist = glm::distance(refPos, grid.cellToWorld(c, r, arenaPos));
                if (dist < bestDist) {
                    bestDist = dist;
                    outCol = c;
                    outRow = r;
                    found = true;
                }
            }
        }
        if (found) return true;
    }
    return false;
}

// Базовий A* з евклідовою евристикою
std::vector<glm::vec2> Pathfinder::findPath(const NavGrid& grid, const glm::vec2& startPos, const glm::vec2& targetPos, const glm::vec2& arenaPos) {
    return findPath(grid, startPos, targetPos, arenaPos, PathAlgorithm::AStarEuclid).path;
}

// Пряма видимість між центрами клітинок (Theta*): supercover-Брезенхем
// по всіх клітинках відрізка, через кут - обидві бічні мають бути вільні.
// lineOfSightMargin = 1: вільні ще й усі сусіди кожної клітинки
bool Pathfinder::hasLineOfSight(const NavGrid& grid, int c0, int r0, int c1, int r1) {
    const int margin = lineOfSightMargin;
    auto cellClear = [&grid, margin](int c, int r) {
        for (int dc = -margin; dc <= margin; ++dc) {
            for (int dr = -margin; dr <= margin; ++dr) {
                if (grid.isBlocked(c + dc, r + dr)) return false;
            }
        }
        return true;
    };

    int dx = std::abs(c1 - c0);
    int dy = std::abs(r1 - r0);
    const int stepX = (c1 >= c0) ? 1 : -1;
    const int stepY = (r1 >= r0) ? 1 : -1;
    int x = c0;
    int y = r0;
    int cellsLeft = 1 + dx + dy; // клітинок на відрізку (кут рахується як дві)
    int err = dx - dy;           // > 0: далі межа стовпців, < 0: рядків, 0: точно кут
    dx *= 2;
    dy *= 2;

    while (cellsLeft > 0) {
        if (!cellClear(x, y)) return false;
        if (err > 0) {
            x += stepX;
            err -= dy;
            --cellsLeft;
        } else if (err < 0) {
            y += stepY;
            err += dx;
            --cellsLeft;
        } else {
            // кут: клітинки по обидва боки мають бути вільні
            if (!cellClear(x + stepX, y) || !cellClear(x, y + stepY)) return false;
            x += stepX;
            y += stepY;
            err += dx - dy;
            cellsLeft -= 2;
        }
    }
    return true;
}

// Один цикл для п'яти алгоритмів, різниця в пріоритеті черги:
//   A*        f = g + h   (g - шлях від старту, h - оцінка до цілі)
//   Dijkstra  f = g
//   Greedy    f = h       (клітинка додається в чергу один раз)
//   Theta*    як A*, але сусід під'єднується до батька поточної клітинки,
//             якщо є пряма видимість (шлях під довільним кутом)
// Крок: 1 по прямій, 1.414 по діагоналі, кути перешкод не зрізаємо
PathStats Pathfinder::findPath(const NavGrid& grid, const glm::vec2& startPos, const glm::vec2& targetPos,
                               const glm::vec2& arenaPos, PathAlgorithm algo) {
    PathStats stats;
    stats.algorithm = algo;
    const auto timeStart = std::chrono::steady_clock::now();
    auto finish = [&stats, &timeStart]() {
        stats.timeMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - timeStart).count();
    };

    int startCol, startRow, targetCol, targetRow;
    if (!grid.worldToCell(startPos, arenaPos, startCol, startRow) ||
        !grid.worldToCell(targetPos, arenaPos, targetCol, targetRow)) {
        finish();
        return stats; // Точки поза межами сітки
    }

    // Якщо клітинка цілі заблокована, шукаємо найближчу вільну поруч
    if (grid.isBlocked(targetCol, targetRow)) {
        if (!nearestFreeCell(grid, targetCol, targetRow, startPos, arenaPos, targetCol, targetRow)) {
            finish();
            return stats;
        }
    }

    const bool greedy = (algo == PathAlgorithm::GreedyBestFirst);
    const bool anyAngle = (algo == PathAlgorithm::ThetaStar);
    auto heuristic = [&](int c, int r) -> float {
        if (algo == PathAlgorithm::Dijkstra) return 0.0f;
        if (algo == PathAlgorithm::AStarOctile) return heuristicOctile(c, r, targetCol, targetRow);
        return heuristicEuclid(c, r, targetCol, targetRow);
    };
    // пріоритет у черзі: менший - раніше
    auto priority = [&](float g, int c, int r) -> float {
        return greedy ? heuristic(c, r) : g + heuristic(c, r);
    };

    std::priority_queue<GridNode, std::vector<GridNode>, std::greater<GridNode>> openSet;

    int totalCells = grid.cols * grid.rows;
    std::vector<float> gScore(totalCells, std::numeric_limits<float>::infinity());
    std::vector<int> cameFrom(totalCells, -1);

    int startIdx = startCol + startRow * grid.cols;
    gScore[startIdx] = 0.0f;
    openSet.push({startCol, startRow, 0.0f, priority(0.0f, startCol, startRow)});

    int dCol[] = {0, 0, -1, 1, -1, 1, -1, 1};
    int dRow[] = {-1, 1, 0, 0, -1, -1, 1, 1};
    float edgeCosts[] = {1.0f, 1.0f, 1.0f, 1.0f, 1.414f, 1.414f, 1.414f, 1.414f};

    bool found = false;

    while (!openSet.empty()) {
        GridNode current = openSet.top();
        openSet.pop();

        int currIdx = current.col + current.row * grid.cols;
        // застарілий запис: для клітинки вже є коротший шлях
        if (current.gScore > gScore[currIdx] + 1e-4f)
            continue;

        ++stats.expanded;

        if (current.col == targetCol && current.row == targetRow) {
            found = true;
            break;
        }

        // батько поточної клітинки (для старту вона сама), лише для Theta*
        const int parentIdx = (cameFrom[currIdx] >= 0) ? cameFrom[currIdx] : currIdx;
        const int parentCol = parentIdx % grid.cols;
        const int parentRow = parentIdx / grid.cols;

        for (int i = 0; i < 8; ++i) {
            int neighborCol = current.col + dCol[i];
            int neighborRow = current.row + dRow[i];

            if (grid.isBlocked(neighborCol, neighborRow)) continue;

            // Заборона зрізання кутів при діагональному русі
            if (i >= 4) {
                if (grid.isBlocked(current.col + dCol[i], current.row) ||
                    grid.isBlocked(current.col, current.row + dRow[i])) {
                    continue;
                }
            }

            int neighborIdx = neighborCol + neighborRow * grid.cols;

            // Greedy: клітинка потрапляє в чергу один раз
            if (greedy && gScore[neighborIdx] < std::numeric_limits<float>::infinity()) continue;

            // звичайний крок: поточна клітинка -> сусід
            float tentativeGScore = gScore[currIdx] + edgeCosts[i];
            int viaIdx = currIdx;

            // Theta*: є пряма батько -> сусід, тоді йдемо від батька навпростець
            // (за нерівністю трикутника це не довше)
            if (anyAngle && parentIdx != currIdx && hasLineOfSight(grid, parentCol, parentRow, neighborCol, neighborRow)) {
                tentativeGScore = gScore[parentIdx] + heuristicEuclid(parentCol, parentRow, neighborCol, neighborRow);
                viaIdx = parentIdx;
            }

            if (tentativeGScore < gScore[neighborIdx]) {
                cameFrom[neighborIdx] = viaIdx;
                gScore[neighborIdx] = tentativeGScore;
                openSet.push({neighborCol, neighborRow, tentativeGScore, priority(tentativeGScore, neighborCol, neighborRow)});
            }
        }
    }

    if (found) {
        // Реконструкція шляху через індекси плоских векторів
        int currNode = targetCol + targetRow * grid.cols;
        int startNode = startCol + startRow * grid.cols;

        while (currNode != startNode) {
            int c = currNode % grid.cols;
            int r = currNode / grid.cols;
            stats.path.push_back(grid.cellToWorld(c, r, arenaPos));
            currNode = cameFrom[currNode];
        }
        std::reverse(stats.path.begin(), stats.path.end());

        // Робот уже в клітинці цілі: шлях з однієї точки, центра клітинки
        if (stats.path.empty()) {
            stats.path.push_back(grid.cellToWorld(targetCol, targetRow, arenaPos));
        }

        stats.found = true;
        stats.points = static_cast<int>(stats.path.size());
        stats.lengthPx = pathLengthFrom(startPos, stats.path);
        stats.turnDeg = pathTurnDegrees(startPos, stats.path);
    }

    finish();
    return stats;
}
